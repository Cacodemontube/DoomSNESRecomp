"""Loopback-only two-seat WebSocket fixture, never a public lobby service.

Exercises the real recomp-net client with two seats, room chat and peer
signaling. This fixture has no accounts, OAuth, relay deployment or game
transport. Logs omit chat text, SDP and secrets.
"""
import argparse
import asyncio
import base64
import hashlib
import json
import struct
from pathlib import Path


class Fixture:
    def __init__(self, evidence, turn_port=0):
        self.evidence = evidence
        self.clients = {}
        self.room = None
        self.counter = 0
        self.turn_port = turn_port

    def log(self, **event):
        with (self.evidence / "server-events.jsonl").open("a", encoding="utf-8") as stream:
            stream.write(json.dumps(event) + "\n")

    async def send(self, client, message):
        body = json.dumps(message, separators=(",", ":")).encode()
        prefix = bytes([0x81, len(body)]) if len(body) < 126 else b"\x81\x7e" + struct.pack("!H", len(body))
        client["writer"].write(prefix + body)
        await client["writer"].drain()

    def state(self, op):
        room = self.room
        seats = [{"slot": i, "player_id": player, "display_name": self.clients[player]["name"],
                  "ready": self.clients[player].get("ready", False),
                  "mod_offer": self.clients[player].get("mod_offer", {"pkgs": []})} for i, player in enumerate(room["players"])]
        return dict(op=op, ok=True, lobby_id="loopback-xband", session_id=12345,
                    host_endpoint="127.0.0.1:7777", guest_endpoint="127.0.0.1:7778",
                    host_player_id=room["players"][0], player_count=len(seats), max_slots=2,
                    slots=seats, spectators=[], spectator_count=0, host_spectates=False,
                    allow_spectators=False, all_ready=len(seats) == 2 and all(row["ready"] for row in seats),
                    match_caps=room["caps"])

    async def update(self):
        for player in self.room["players"]:
            await self.send(self.clients[player], self.state("lobby_update"))

    async def dispatch(self, player, message):
        client = self.clients[player]
        op = message.get("op", "")
        if "mod_offer" in message:
            client["mod_offer"] = message["mod_offer"]
        # Record only the public rule ID, never credentials or a mod payload.
        caps = message.get("match_caps", message.get("caps"))
        if op in ("create", "set_match_caps", "match_caps", "start") and isinstance(caps, dict):
            self.log(player=player, op=op, variant=caps.get("session_variant", 0))
        else:
            self.log(player=player, op=op)
        if op == "hello":
            if message.get("session"):
                raise ValueError("Fixture refuses account credentials; use fresh isolated profiles")
            client["name"] = message.get("display_name", player)
        elif op == "create":
            if self.room:
                raise ValueError("Only one fixture room is supported")
            self.room = dict(players=[player], name=message["name"], game_name=message["game_name"],
                             game_version=message["game_version"], caps=message.get("match_caps", {}))
            await self.send(client, dict(self.state("created"), local_slot=0))
        elif op == "list":
            rooms = [] if not self.room else [dict(lobby_id="loopback-xband", name=self.room["name"],
                     game_name=self.room["game_name"], game_version=self.room["game_version"],
                     player_count=len(self.room["players"]), max_slots=2, has_password=False)]
            await self.send(client, dict(op="lobby_list", lobbies=rooms))
        elif op == "join":
            if not self.room or len(self.room["players"]) != 1:
                raise ValueError("No free fixture seat")
            self.room["players"].append(player)
            await self.send(client, dict(self.state("joined"), local_slot=1))
            await self.update()
        elif op == "set_ready" and self.room:
            client["ready"] = bool(message.get("ready"))
            await self.update()
        elif op in ("set_match_caps", "match_caps") and self.room:
            if player != self.room["players"][0]:
                raise ValueError("Only the host can change room rules")
            self.room["caps"] = message.get("match_caps", message.get("caps", self.room["caps"]))
            await self.update()
        elif op == "start" and self.room:
            if player != self.room["players"][0] or len(self.room["players"]) != 2:
                raise ValueError("Invalid fixture start")
            if "match_caps" in message:
                self.room["caps"] = message["match_caps"]
            if self.turn_port:
                self.room["caps"]["force_turn"] = True
            for target in self.room["players"]:
                await self.send(self.clients[target], self.state("launch"))
            self.log(stage="launch")
        elif op == "chat" and self.room:
            # Mirror the room's existing chat echo on loopback. Keep the
            # message contents out of the evidence log.
            if player not in self.room["players"]:
                raise ValueError("No seat for chat")
            text = message.get("text", "")
            if not isinstance(text, str) or not text or len(text.encode("utf-8")) > 512:
                raise ValueError("Invalid fixture message")
            for target in self.room["players"]:
                await self.send(self.clients[target], dict(op="chat", text=text,
                    from_player_id=player, **{"from": client["name"]}))
        elif op == "signal":
            target = message.get("to_player_id")
            # The SDK's room-latency probes (100+) broadcast. Title ICE
            # negotiation (1..6) must still address the one intended peer.
            if not target and message.get("type", 0) >= 100 and self.room:
                target = next((member for member in self.room["players"] if member != player), None)
            if not self.room or player not in self.room["players"] or target == player or target not in self.room["players"]:
                raise ValueError("Fixture signals require the other seated player")
            await self.send(self.clients[target], dict(op="signal", type=message["type"], flag=message.get("flag", 0),
                                                      text=message.get("text", ""), from_player_id=player))
            self.log(stage="signal", type=message["type"])
        elif op == "get_turn_credentials":
            if self.turn_port:
                await self.send(client, dict(op="turn_credentials", ok=True, turn_host="127.0.0.1", turn_port=self.turn_port,
                                stun_host="127.0.0.1", stun_port=self.turn_port, username="xband-loopback",
                                password="local-test-only", ttl_secs=180))
            else:
                await self.send(client, dict(op="turn_credentials", ok=False))
        elif op == "leave":
            await self.send(client, dict(op="left"))

    async def connection(self, reader, writer):
        player = ""
        try:
            headers = await reader.readuntil(b"\r\n\r\n")
            fields = dict(line.decode().split(":", 1) for line in headers.split(b"\r\n")[1:] if b":" in line)
            key = fields["Sec-WebSocket-Key"].strip()
            accept = base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest())
            writer.write(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + b"\r\n\r\n")
            await writer.drain()
            self.counter += 1
            player = f"p{self.counter}"
            self.clients[player] = dict(writer=writer, name=player)
            await self.send(self.clients[player], dict(op="welcome", player_id=player))
            while True:
                first, second = await reader.readexactly(2)
                length = second & 127
                if length == 126:
                    length = struct.unpack("!H", await reader.readexactly(2))[0]
                elif length == 127:
                    length = struct.unpack("!Q", await reader.readexactly(8))[0]
                if length > 65536 or not first & 128 or not second & 128:
                    raise ValueError("Invalid fixture frame")
                mask = await reader.readexactly(4)
                payload = await reader.readexactly(length)
                payload = bytes(value ^ mask[i % 4] for i, value in enumerate(payload))
                if first & 15 == 8:
                    break
                if first & 15 == 9:
                    writer.write(bytes([0x8A, len(payload)]) + payload)
                    await writer.drain()
                elif first & 15 == 1:
                    await self.dispatch(player, json.loads(payload))
        except (asyncio.IncompleteReadError, ConnectionError):
            pass
        except Exception as error:
            self.log(stage="error", player=player, error=str(error))
        finally:
            writer.close()
            await writer.wait_closed()


async def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--evidence", type=Path, required=True)
    parser.add_argument("--turn-port", type=int, default=0)
    args = parser.parse_args()
    args.evidence.mkdir(parents=True, exist_ok=True)
    fixture = Fixture(args.evidence, args.turn_port)
    server = await asyncio.start_server(fixture.connection, "127.0.0.1", 0)
    (args.evidence / "server-port.txt").write_text(str(server.sockets[0].getsockname()[1]), encoding="ascii")
    async with server:
        await asyncio.sleep(180)


if __name__ == "__main__":
    asyncio.run(main())
