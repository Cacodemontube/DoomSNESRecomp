# Discord login review of the current experimental client

Recommendation: use guest mode for this experiment. LAN and loopback testing
do not require Discord. No sign-in, authorization, credential-file inspection
or external account operation was performed for this review.

Inspected snesrecomp/lib/recomp-net/src/auth/rnet_auth.c:

- http_post uses a TCP socket and sends HTTP/1.1 directly; there is no TLS in
  that path. The Discord start/poll and netplay session operations use it.
- The poll response can contain session and netplay_secret values. Those are
  lobby credentials, not evidence that the client receives a Discord password.
- secret_store writes player_id and the reusable netplay secret as plain text.
  POSIX applies owner-only permissions; the Windows path does not use DPAPI.
  Plain text does not by itself establish which other Windows users can read it;
  the directory's ACL still matters. No actual stored secrets were opened.
- The browser authorization URL comes from the lobby server. The actual
  requested Discord scopes and server-side token handling were not verified.

Discord OAuth is permission based, but that does not audit this integration or
its operator. The official OAuth documentation is
https://github.com/discord/discord-api-docs/blob/main/developers/topics/oauth2.mdx.
An encrypted transport, secure reusable-credential storage, authorization-URL
checks and verification of the server's requested scopes/storage are needed
before describing this implementation as reliably safe for casual sign-in.
No claim is made that credentials were stolen or that a server is malicious.
The current executable's login feature has not been patched by this review.
