/* XBAND setup, local play and multiplayer lobbies. */
/* Public C interfaces must be included at global scope by the parent file;
 * including their struct definitions here gives them anonymous-namespace
 * identity and breaks cross-language type agreement under LTO. */
static struct DoomXbandVoteUi {
    DoomXbandVote vote={};bool active=false,launched=false;
    uint64_t last_send=0,ready_at=0,began=0;
} doom_vote_ui;
static bool DoomXbandUseLauncherVote() {
    const char *legacy=std::getenv("DOOM_XBAND_LEGACY_LAUNCHER_VOTE");
    return legacy && !std::strcmp(legacy,"1");
}
static bool DoomXbandVoteCanLaunch(){return doom_vote_ui.active && DoomXbandVoteReady(&doom_vote_ui.vote);}
static bool DoomXbandVoteLaunchMatches(const RecompLauncherCNetplayLaunch *launch) {
    if(!DoomXbandUseLauncherVote())return std::strlen(launch->lan_launch_data)==84 &&
        (!std::memcmp(launch->lan_launch_data,"DXL3",4) || !std::memcmp(launch->lan_launch_data,"DXC1",4));
    return doom_vote_ui.active && doom_vote_ui.vote.local_done && std::strlen(launch->lan_launch_data)==87 &&
        std::strtoul(launch->lan_launch_data+85,nullptr,16)==doom_vote_ui.vote.lottery.selected;
}
static void DoomXbandBeginVote(LauncherModel *m,const RecompLauncherCNetplayCallbacks *np) {
    if(!np || !np->is_host || !np->is_host(np->ctx) || !np->all_ready || !np->all_ready(np->ctx)) {
        std::snprintf(m->netplay_status,sizeof(m->netplay_status),"Both players must join the LAN room before level voting.");return;
    }
    if(doom_vote_ui.active)return;
    doom_vote_ui={};DoomXbandVoteReset(&doom_vote_ui.vote,0);
    if(!DoomXbandLobbyBeginVote(&doom_vote_ui.vote)) {
        std::snprintf(m->netplay_status,sizeof(m->netplay_status),"Could not start level voting. Try again.");return;
    }
    doom_vote_ui.active=true;doom_vote_ui.began=SDL_GetTicks();
}
static void DoomXbandVoteProcess(LauncherModel *m) {
    if(!DoomXbandUseLauncherVote()){doom_vote_ui={};return;}
    const auto *np=np_cb(m);
    if(!np || !recomp_netplay_host_in_lan() || !np->in_lobby || !np->in_lobby(np->ctx)) {doom_vote_ui={};return;}
    if(np->pump)np->pump(np->ctx);
    unsigned role=np->is_host && np->is_host(np->ctx)?0:1;
    if(!doom_vote_ui.active)DoomXbandVoteReset(&doom_vote_ui.vote,role);
    char packet[128];uint64_t now=SDL_GetTicks();
    for(unsigned n=0;n<16 && recomp_netplay_host_lan_take_title(packet,sizeof(packet));n++) {
        if(DoomXbandVoteReceive(&doom_vote_ui.vote,packet) && !doom_vote_ui.active) {
            doom_vote_ui.active=true;doom_vote_ui.began=now;
        }
    }
    if(!doom_vote_ui.active)return;
    if(const char *automatic=std::getenv("DOOM_XBAND_TEST_VOTE_LEVEL");automatic && *automatic && !doom_vote_ui.vote.local_locked) {
        char *end;unsigned long choice=std::strtoul(automatic,&end,10);
        if(!*end && choice<22)DoomXbandVoteChoose(&doom_vote_ui.vote,(unsigned)choice,1);
    }
    DoomXbandVoteAdvance(&doom_vote_ui.vote,now);
    if(now-doom_vote_ui.last_send>=100 && DoomXbandVotePacket(&doom_vote_ui.vote,packet,sizeof(packet))) {
        (void)recomp_netplay_host_lan_send_title(packet);doom_vote_ui.last_send=now;
    }
    if(doom_vote_ui.vote.local_done && !doom_vote_ui.ready_at)doom_vote_ui.ready_at=now;
    /* Only transitions, with no session identifiers or credentials. Useful
     * when a remote tester gets stuck before the gameplay report exists. */
    static unsigned reported=~0u;
    unsigned progress=doom_vote_ui.vote.locked | (doom_vote_ui.vote.local_locked<<2) |
        (doom_vote_ui.vote.animating<<3) | (doom_vote_ui.vote.local_done<<4) |
        (doom_vote_ui.vote.remote_done<<5);
    if(progress!=reported) {
        reported=progress;
        if(FILE *f=std::fopen("xband-vote.log","a")) {
            std::fprintf(f,"role=%u confirmed=%u local_confirmed=%u animating=%u local_done=%u remote_done=%u selected=%u\n",
                role,doom_vote_ui.vote.locked,doom_vote_ui.vote.local_locked,doom_vote_ui.vote.animating,
                doom_vote_ui.vote.local_done,doom_vote_ui.vote.remote_done,doom_vote_ui.vote.lottery.selected);std::fclose(f);
        }
    }
    if(DoomXbandVoteCanLaunch() && now-doom_vote_ui.ready_at>=1000 && !doom_vote_ui.launched) {
        if(DoomXbandLobbySetLevel(doom_vote_ui.vote.lottery.selected)) {
            doom_vote_ui.launched=true;np_lobby_start(m,np);
        }
    }
}
static void DoomXbandVoteDraw(LauncherModel *m,const LauncherTheme &th) {
    if(!doom_vote_ui.active || !doom_vote_ui.vote.nonce)return;
    if(!ImGui::IsPopupOpen("Choose deathmatch level"))ImGui::OpenPopup("Choose deathmatch level");
    ImGui::SetNextWindowSize(ImVec2(px(720),px(620)),ImGuiCond_Appearing);
    if(!ImGui::BeginPopupModal("Choose deathmatch level",nullptr,ImGuiWindowFlags_NoResize))return;
    auto &v=doom_vote_ui.vote;uint64_t now=SDL_GetTicks();
    const auto *mine=DoomXbandVoteMap(v.local_choice),*other=DoomXbandVoteMap(v.choices[v.role^1]);
    ImGui::Text("Your vote: E%uM%u %s%s",mine->episode,mine->map,mine->name,v.local_locked?" (confirmed)":"");
    ImGui::Text("Opponent: E%uM%u %s%s",other->episode,other->map,other->name,(v.locked&(1u<<(v.role^1)))?" (confirmed)":"");
    unsigned highlight=v.local_choice;
    if(v.animating) {
        int complete=0;highlight=DoomXbandVoteLotteryFrame(&v.lottery,now>=v.began?now-v.began:0,&complete);
        ImGui::TextColored(col(th.warn),"%s",v.lottery.steps?(complete?"Lottery complete":"LEVEL LOTTERY") : "Both players chose the same level");
    } else ImGui::TextWrapped("Choose a level, then confirm. Matching votes select that map; different votes start the original-style lottery.");
    if(ImGui::BeginListBox("##deathmatch-levels",ImVec2(-1,px(330)))) {
        for(unsigned i=0;i<DOOM_XBAND_LEVEL_COUNT;i++) {
            const auto *map=DoomXbandVoteMap(i);char label[128];std::snprintf(label,sizeof(label),"E%uM%u  %s",map->episode,map->map,map->name);
            if(DoomUi::Selectable(label,i==highlight) && !v.local_locked)DoomXbandVoteChoose(&v,i,0);
            if(v.animating && i==highlight)ImGui::SetScrollHereY(.5f);
        }
        ImGui::EndListBox();
    }
    if(!v.local_locked && DoomUi::Button("Confirm level",ImVec2(px(180),0)))DoomXbandVoteChoose(&v,v.local_choice,1);
    if(v.local_locked && !v.animating)ImGui::TextUnformatted("Waiting for the other player's confirmed vote...");
    if(v.local_done)ImGui::Text("Selected: %s. Waiting for both players...",DoomXbandVoteMap(v.lottery.selected)->name);
    if(now-doom_vote_ui.began>120000)ImGui::TextWrapped("Voting has taken over two minutes. Check that both players have the same version, or leave and create a new lobby.");
    ImGui::TextUnformatted("Cheat codes are disabled in multiplayer.");
    if(DoomUi::Button("Leave lobby")) {
        const auto *np=np_cb(m);if(np)np_lobby_leave(m,np);doom_vote_ui={};ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
// A local pair can stop in the regular waiting room or go straight to voting.
static bool DoomXbandAutoStart() {
    const char *manual=std::getenv("DOOM_XBAND_WAIT_IN_LOBBY");
    return !manual || std::strcmp(manual,"1");
}
static void DoomXbandOnlineLobbyTest(LauncherModel *m,const char *role) {
    const char *enabled=std::getenv("DOOM_XBAND_ONLINE_TEST"),*url=std::getenv("RNET_LOBBY_URL");
    if(!enabled || std::strcmp(enabled,"1") || !url || std::strncmp(url,"ws://127.0.0.1:",15))return;
    const auto *np=np_cb(m);if(!np)return;
    static bool entered=false,created=false,joined=false,started=false;
    static Uint64 last_list=0;
    bool host=!std::strcmp(role,"host");
    if(!host && std::strcmp(role,"guest"))return;
    if(!entered) {
        entered=true;np_enter_netplay(m,2);
        if(np->set_player_name)np->set_player_name(np->ctx,host?"XBAND Host Test":"XBAND Guest Test");
        if(np->connect)(void)np->connect(np->ctx);
    }
    if(np->pump)np->pump(np->ctx);
    if(!np->connected || !np->connected(np->ctx) || !rnet_lobby_player_id()[0])return;
    if(host && !created) {
        char endpoint[64]="127.0.0.1:7777";
        if(np->create && !np->create(np->ctx,"XBAND online loopback test",endpoint,"",&m->s,0,2))created=true;
    }
    if(!host && !joined) {
        if(SDL_GetTicks()-last_list>=500 && np->request_list){np->request_list(np->ctx);last_list=SDL_GetTicks();}
        if(np->list_count && np->list_get)for(int i=0;i<np->list_count(np->ctx);i++) {
            RecompLauncherCNetplayLobby row={};
            if(np->list_get(np->ctx,i,&row) && !std::strcmp(row.name,"XBAND online loopback test")) {
                char bind[64]="127.0.0.1:0";
                if(np->join && !np->join(np->ctx,row.lobby_id,"",bind))joined=true;
                break;
            }
        }
    }
    if(host && !started && DoomXbandAutoStart() && np->all_ready && np->all_ready(np->ctx) && np->member_count && np->member_count(np->ctx)==2) {
        started=true;np_lobby_start(m,np);
    }
    np_try_launch(m);
}
static void DoomXbandLocalLobby(LauncherModel *m) {
    if(const char *online_role=std::getenv("DOOM_XBAND_ONLINE_TEST_ROLE")) {DoomXbandOnlineLobbyTest(m,online_role);return;}
    const char *role=std::getenv("DOOM_XBAND_LOCAL_ROLE");
    const char *port=std::getenv("DOOM_XBAND_TEST_PORT");
    if(!role || !port)return;
    static bool entered=false,attempted=false;
    static Uint64 began=0;
    static int members=-1;
    const auto *np=np_cb(m);if(!np)return;
    if(!entered) {
        entered=true;began=SDL_GetTicks();
        const char *name=!std::strcmp(role,"host")?"Local Host":"Local Guest";
        std::snprintf(m->s.netplay_player_name,sizeof(m->s.netplay_player_name),"%s",name);
        np_enter_netplay(m,1);
        // Keep the synthetic name out of the user's saved LAN profile.
        rnet_lobby_set_display_name(name);
    }
    if(np->pump)np->pump(np->ctx);
    if(!attempted) {
        char endpoint[64];std::snprintf(endpoint,sizeof(endpoint),"127.0.0.1:%s",port);
        bool host=!std::strcmp(role,"host");int rc=-1;
        if(host) {
            attempted=true;
            if(np->create)rc=np->create(np->ctx,"Local XBAND lobby",endpoint,"",&m->s,1,2);
            if(!rc)if(FILE *f=std::fopen("../host-ready.txt","w")){std::fprintf(f,"%s\n",port);std::fclose(f);}
        } else {
            char ready[32]={};
            if(FILE *f=std::fopen("../host-ready.txt","r")){std::fscanf(f,"%31s",ready);std::fclose(f);}
            if(std::strcmp(ready,port)) {
                if(SDL_GetTicks()-began>15000) {
                    attempted=true;
                    std::snprintf(m->netplay_status,sizeof(m->netplay_status),"Local host did not become ready. Close both local windows and try again.");
                }
                return; /* keep drawing while host loads */
            }
            attempted=true;char id[80],bind[64]="127.0.0.1:0";
            std::snprintf(id,sizeof(id),"lan:%s",endpoint);
            if(np->join)rc=np->join(np->ctx,id,"",bind);
            if(!rc && np->set_ready)np->set_ready(np->ctx,1);
        }
        m->netplay_local_room=true;m->netplay_lan_only=true;m->netplay_lobby_max_slots=2;
        std::snprintf(m->netplay_status,sizeof(m->netplay_status),"%s",
            rc?"Local lobby could not connect. Close both local windows and try a new pair.":
            (DoomXbandAutoStart()?"Connected. The game opens for level voting when both players join.":""));
        if(FILE *f=std::fopen("xband-local-test.log","a")){std::fprintf(f,"role=%s port=%s setup_result=%d\n",role,port,rc);std::fclose(f);}
    }
    int count=np->member_count?np->member_count(np->ctx):0;
    if(count!=members) {
        members=count;
        if(FILE *f=std::fopen("xband-local-test.log","a")){std::fprintf(f,"role=%s members=%d\n",role,count);std::fclose(f);}
    }
    static bool start_requested=false;
    if(!start_requested && !std::strcmp(role,"host") && DoomXbandAutoStart() && np->all_ready && np->all_ready(np->ctx)) {
        start_requested=true;np_lobby_start(m,np);
    }
}
static void DoomXbandBotPreview() {
    static uint8_t walls[14*10];static DoomBotState bot;
    static int x=2,y=3,shots=0;static unsigned heading=0;
    static bool initialized=false,run=false,hurt=false,empty=false,hidden=false;
    static double next=0;
    static DoomBotDecision decision={};
    auto reset=[&]() {
        std::memset(walls,0,sizeof(walls));
        for(int j=0;j<10;j++)for(int i=0;i<14;i++)
            if(!i || !j || i==13 || j==9 || (i==7 && j<7))walls[j*14+i]=1;
        DoomBotReset(&bot,42);bot.memory=120;bot.seen_x=11;bot.seen_y=3;
        x=2;y=3;heading=0;shots=0;decision={};next=0;
    };
    if(!initialized){initialized=true;reset();}
    DoomUi::Checkbox("Run navigation preview",&run);ImGui::SameLine();
    if(DoomUi::Button("Reset preview"))reset();
    DoomUi::Checkbox("Low health",&hurt);ImGui::SameLine();DoomUi::Checkbox("No ammo",&empty);
    ImGui::SameLine();DoomUi::Checkbox("Hide opponent",&hidden);
    DoomBotObservation o={walls,14,10,x,y,11,3,heading,hurt?15:100,empty?0:50,!hidden,1,0x5ab4,0x5600};
    if(run && ImGui::GetTime()>=next) {
        next=ImGui::GetTime()+0.15;
        decision=DoomBotThink(&bot,&o);
        if(decision.packet.joy_timing&0x0100)heading=(heading+2048)&65535;
        if(decision.packet.joy_timing&0x0200)heading=(heading-2048)&65535;
        /* This draws the planner's requested route, not Doom physics. */
        if(decision.mode!=DoomBotAttack){x=decision.next_x;y=decision.next_y;}
        shots+=decision.fire;
    }
    ImGui::Text("Mode: %s | route: %d cells | shots: %d",DoomBotModeName(decision.mode),decision.path_length,shots);
    ImVec2 origin=ImGui::GetCursorScreenPos();float cell=px(20);
    auto *draw=ImGui::GetWindowDrawList();
    for(int j=0;j<10;j++)for(int i=0;i<14;i++) {
        ImVec2 a(origin.x+i*cell,origin.y+j*cell),b(a.x+cell-1,a.y+cell-1);
        draw->AddRectFilled(a,b,walls[j*14+i]?IM_COL32(100,100,110,255):IM_COL32(25,30,36,255));
    }
    draw->AddCircleFilled(ImVec2(origin.x+(x+.5f)*cell,origin.y+(y+.5f)*cell),cell*.32f,IM_COL32(80,220,130,255));
    if(!hidden)draw->AddCircleFilled(ImVec2(origin.x+11.5f*cell,origin.y+3.5f*cell),cell*.32f,IM_COL32(230,90,80,255));
    ImGui::Dummy(ImVec2(14*cell,10*cell));
    ImGui::TextWrapped("Green: bot planner. Red: test opponent. Gray: walls. This is a separate planner preview. Start an offline match above to play with the in-game bot.");
}
static bool DoomXbandModeTab(const char *label) {
    const bool active = ImGui::BeginTabItem(label);
    DoomUi::Feedback(label, ImGui::IsItemClicked());
    return active;
}
static bool DoomXbandCommitLocal(LauncherModel *m) {
    // Save resources for the child profiles without changing single-player Mods.
    DoomXbandPrepareRotations();
    bool ok=mod_commit_launch(m);
    snes_mod_runtime_end_temporary_c();
    return ok;
}

static void DoomXbandSetup(LauncherModel *m,const LauncherTheme &th) {
    // BeginPopupModal also clears its open flag when no popup was requested.
    // Only a user closing a visible popup should play the return sound.
    if (!ImGui::IsPopupOpen("XBAND Multiplayer")) return;
    DoomXbandSettings &options=xband_preferences;
    static char status[160]={};
    DoomXbandRoomPopupBounds();
    ImGui::SetNextWindowSize(ImVec2(px(740),px(700)));
    bool open=true; /* Keep a title-bar Close available while the bot tab scrolls. */
    if(!ImGui::BeginPopupModal("XBAND Multiplayer",&open,ImGuiWindowFlags_NoResize)) {
        if (!open) DoomUi::pending = DoomLauncherSounds::Return;
        return;
    }
    if(g_picker.active && g_picker.from_setup) {
        if(open)draw_builtin_rom_picker_contents(m,th,false);
        else builtin_picker_finish(nullptr);
        ImGui::EndPopup();
        return;
    }
    const float width=ImGui::GetContentRegionAvail().x;
    ImGui::TextColored(col(th.accent2),"Your settings");
    DoomXbandPersonalSettings(m,th,true);
    ImGui::Separator();
    ImGui::TextColored(col(th.accent2),"Match settings");
    int mode=options.cooperative?1:0;
    bool changed=DoomUi::RadioButton("Deathmatch",&mode,0);
    if(width>=px(400))ImGui::SameLine(0,px(22));
    changed|=DoomUi::RadioButton("Cooperative campaign",&mode,1);
    DoomXbandSettings next=options;
    next.cooperative=mode;
    if(mode) {
        changed|=DoomUi::Combo("Co-op difficulty",&next.coop_difficulty,xband_skills,IM_ARRAYSIZE(xband_skills));
        ImGui::TextWrapped("Higher difficulties change monster placement and use the original difficulty rules.");
    } else {
        int rule=DoomXbandFinishIndex(next.frag_limit);
        changed|=DoomUi::Combo("Deathmatch round",&rule,xband_finishes,IM_ARRAYSIZE(xband_finishes));
        next.frag_limit=xband_limits[rule];
        ImGui::TextWrapped("A level exit or the frag limit ends the round and starts another map vote.");
    }
    changed|=DoomXbandPickupControls(next.pickup_rules,true);
    if(changed) {
        if(DoomXbandSettingsWrite(DOOM_XBAND_SETTINGS_FILE,&next))options=next;
        else std::snprintf(status,sizeof(status),"Could not save multiplayer preferences.");
    }
    ImGui::TextWrapped("These defaults apply to rooms you host, bots and quick two-window games. In a lobby, the host sets the match rules and shared Mods for both players.");
    ImGui::Separator();
    if(ImGui::BeginTabBar("xband-modes")) {
        if(DoomXbandModeTab("Online")) {
            ImGui::TextWrapped("Create or join a two-player room on a compatible lobby service. The game tries a direct connection first. If the service provides a TURN relay, you can play without port forwarding.");
            if(DoomUi::Button("Open online lobby setup")) {
                if(!DoomXbandCheckHandoff(m))ImGui::CloseCurrentPopup();
                else {np_open_online(m);ImGui::CloseCurrentPopup();}
            }
            ImGui::TextWrapped("Both players need the same version. Start the match to vote for a level in the game.");
            ImGui::TextWrapped("%s",status);
            ImGui::EndTabItem();
        }
        if(DoomXbandModeTab("LAN")) {
            ImGui::TextWrapped("Use the same version on both computers. You can play on your local network without port forwarding. The host's firewall may ask for permission.");
            if(DoomUi::Button("Open LAN lobby setup")) {
                if(!DoomXbandCheckHandoff(m))ImGui::CloseCurrentPopup();
                else {np_enter_netplay(m,1);ImGui::CloseCurrentPopup();}
            }
            ImGui::TextWrapped(options.cooperative?
                "Vote for a starting map together. Keys are shared for the level. Surviving players keep their inventory when you advance.":
                "Vote for a map in the game. Matching votes start that map. Different votes start the roulette.");
            const bool quick=DoomUi::Button(options.cooperative?
                "Play co-op in two local windows":"Play deathmatch in two local windows");
            if(width>=px(550))ImGui::SameLine();
            const bool lobby=DoomUi::Button("Two-window lobby");
            if(quick || lobby) {
                char error[512];
                if(!DoomXbandCheckHandoff(m))ImGui::CloseCurrentPopup();
                else if(!DoomXbandCommitLocal(m))
                    std::snprintf(status,sizeof(status),"Check your Mods settings before opening the two windows.");
                else if(!DoomXbandLaunchTwo(launcher_model_rom_path(m),lobby,error,sizeof(error)))
                    std::snprintf(status,sizeof(status),"%s",error);
                else {
                    g_doom_atmosphere.sync_multiplayer();
                    std::snprintf(status,sizeof(status),"%s",lobby?
                        "Choose rules and press Play in the Local Host window.":
                        "Opened two voting windows. Confirm a level in each window to start the match.");
                }
            }
            ImGui::TextWrapped("Use the two-window lobby to change rules and mods as Local Host. Close both windows before starting another pair.");
            ImGui::TextWrapped("%s",status);
            ImGui::EndTabItem();
        }
        if(DoomXbandModeTab("Offline bot")) {
            static unsigned offline_level=0;
            const auto *selected=DoomXbandVoteMap(offline_level);
            if(DoomUi::BeginCombo("Level",selected->name)) {
                for(unsigned i=0;i<DOOM_XBAND_LEVEL_COUNT;i++) {
                    const auto *level=DoomXbandVoteMap(i);char label[96];
                    std::snprintf(label,sizeof(label),"E%uM%u %s",level->episode,level->map,level->name);
                    if(DoomUi::Selectable(label,i==offline_level))offline_level=i;
                }
                ImGui::EndCombo();
            }
            ImGui::TextWrapped(options.cooperative?
                "Your marine companion follows you, fights nearby visible monsters, and avoids firing when you cross its aim. It uses native movement and weapons, including melee when ammunition runs out. Complex routes may still need your help.":
                "Fight a native marine bot offline. It explores spawn routes, turns toward opponents it can see, shoots, and tries to recover when blocked. Navigation is basic and can get stuck on complex routes.");
            bool offline_vote=options.offline_vote!=0;
            if(DoomUi::Checkbox("Vote for a level with the bot",&offline_vote)) {
                DoomXbandSettings previous=options;options.offline_vote=offline_vote;
                if(!DoomXbandSettingsWrite(DOOM_XBAND_SETTINGS_FILE,&options)) {
                    options=previous;std::snprintf(status,sizeof(status),"Could not save multiplayer preferences.");
                }
            }
            ImGui::TextWrapped("Voting uses the in-game XBAND screen. The bot picks its own map; different choices run the lottery. Turn voting off to use the selected level directly.");
            if(DoomUi::Button(options.cooperative?"Play offline co-op":"Play offline deathmatch")) {
                if(!DoomXbandCheckHandoff(m))ImGui::CloseCurrentPopup();
                else if(recomp_netplay_host_in_lan())std::snprintf(status,sizeof(status),"Leave your LAN lobby before starting an offline match.");
                else if(launcher_model_prepare_rom_patch(m) && DoomXbandCommitLocal(m) && DoomXbandLobbyOfflineMode(offline_level,options.cooperative?1:0,status,sizeof(status))) {
                    // The launcher handoff plays GOOD once. Suppress the normal button click.
                    DoomUi::pending = -1;
                    m->s.netplay_launch={};m->action=LNG_ACTION_LAUNCH;ImGui::CloseCurrentPopup();
                }
            }
            ImGui::TextWrapped("%s",status);
            if(DoomUi::CollapsingHeader("Bot navigation preview"))DoomXbandBotPreview();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::Separator();
    if(DoomUi::Button("Close",ImVec2(px(120),0)))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
