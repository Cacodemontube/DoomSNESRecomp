/* The game takes over SDL's event loop when a match launches. Keep the
 * launcher's own window, context, theme and chat log. Do not retain the
 * stack-owned settings, game description or original launcher model. */
namespace {
struct DoomMatchWindow {
    LauncherPlatform platform{};
    LauncherModel chat{};
    LauncherTheme theme{};
    SDL_Window *game=nullptr;
    const char *section="XBAND  /  OFFLINE";
    bool online=false,lan=false,dirty=true,script=false,connected=false;
    Uint64 next_draw=0,next_chat=0;
    float scale=0;
    uint32_t last_message=0;
    bool visible() const {
        return !(SDL_GetWindowFlags(platform.window)&(SDL_WINDOW_HIDDEN|SDL_WINDOW_MINIMIZED));
    }
    void back_to_game() {
        if(!game)return;
        if(SDL_GetWindowFlags(game)&SDL_WINDOW_MINIMIZED)SDL_RestoreWindow(game);
        SDL_RaiseWindow(game);
    }
    void draw();
};
static DoomMatchWindow *match_ui;

// Messages and seats belong to the still-connected lobby backend. Only
// this small piece of editor state needs to outlive the game's chat window.
static struct {
    int mode;
    uint32_t seen;
    char draft[sizeof(LauncherModel::netplay_chat_edit)];
} returning_room;

static void RestoreMatchRoom(LauncherModel *m) {
    if(!returning_room.mode)return;
    const auto *np=np_cb(m);
    m->netplay_mode=returning_room.mode;
    m->netplay_lan_only=m->netplay_mode==1;
    np_scope(np,m->netplay_mode);
    if(np_lobby_seated(m,np)) {
        m->netplay_local_room=m->netplay_lan_only;
        m->netplay_chat_seen_seq=returning_room.seen;
        std::memcpy(m->netplay_chat_edit,returning_room.draft,sizeof(returning_room.draft));
        m->netplay_lobby_max_slots=2;
        g_lobby_settings_synced=false;
        launcher_model_set_view(m,LNG_VIEW_LOBBY);
    } else {
        // The server may have closed a room while the game was running.
        m->netplay_list_fresh=false;
        launcher_model_set_view(m,LNG_VIEW_NETPLAY);
        std::snprintf(m->netplay_status,sizeof(m->netplay_status),"The previous lobby is no longer available.");
    }
    returning_room={};
}

void DoomMatchWindow::draw() {
    LauncherPlatform *p=&platform;
    const auto& th=theme;
    const auto* np=chat.netplay;
    const bool foreground=SDL_GetKeyboardFocus()==p->window;
    launcher_platform_refresh_metrics(p);
    if(p->pixel_w<=0 || p->pixel_h<=0)return;
    if(scale!=p->display_scale || g_emoji_atlas_dirty) {
        apply_scale(th,p->display_scale,asset("assets/fonts/LatoLatin-Regular.ttf").c_str(),
             asset("assets/fonts/NotoSansJP-Subset.ttf").c_str(),
             asset("assets/fonts/NotoSansSymbols2-Regular.ttf").c_str(),
             asset("assets/fonts/OpenMoji-black-glyf.ttf").c_str());
        scale=p->display_scale;
    }
    DoomUi::BeginFrame();
#ifdef RUI_IMGUI_LEGACY_GL
    if(g_legacy_gl)ImGui_ImplOpenGL2_NewFrame();else
#endif
    ImGui_ImplOpenGL3_NewFrame();
    auto& io=ImGui::GetIO();
    io.ConfigFlags&=~ImGuiConfigFlags_NavEnableGamepad;
    if(foreground)io.ConfigFlags&=~ImGuiConfigFlags_NoMouseCursorChange;
    else io.ConfigFlags|=ImGuiConfigFlags_NoMouseCursorChange;
    LNG_ImplSDL_NewFrame();
    apply_logical_display(p);
    ImGui::NewFrame();
    ImGuiViewport* vp=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    draw_crt_background(vp->Pos,vp->Size);
    ImGui::Begin("##match_launcher",nullptr,ImGuiWindowFlags_NoDecoration|
        ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoBringToFrontOnFocus);
    g_doom_chrome.title_bar(&chat,th);
    const float top=ImGui::GetCursorPosY();
    const float right=ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosY(top+px(8));
    eyebrow(section);
    ImGui::SetCursorPos(ImVec2(right-px(174),top));
    if(DoomUi::Button("Back to game",ImVec2(px(174),px(36))))back_to_game();
    ImGui::SetCursorPosY(top+px(50));
    const float h=std::max(px(180),ImGui::GetContentRegionAvail().y-ImGui::GetFrameHeight()-px(32));
    begin_container("match_panel",ImVec2(0,h),ImGuiChildFlags_None);
    if((lan || online) && np && connected) {
        if(chat.netplay_status[0])ImGui::TextColored(col(th.warn),"%s",chat.netplay_status);
        const auto seen=chat.netplay_chat_seen_seq;
        draw_lobby_chat(&chat,th,np);
        // ImGui applies scroll-to-newest on the next frame, even when
        // the player is reading the chat on a second monitor.
        if(seen!=chat.netplay_chat_seen_seq)dirty=true;
    } else {
        eyebrow("MATCH IN PROGRESS");
        ImGui::Spacing();
        ImGui::TextWrapped("%s",!lan && !online
            ? "You are playing with a bot. Lobby chat is available when you play with another person over LAN or online."
            : "Lobby chat is disconnected. Close the game window to return to the launcher.");
    }
    end_container();
    ImGui::Spacing();
    bool effects=g_doom_atmosphere.sounds_enabled;
    if(DoomUi::Checkbox("Sounds##match_effects",&effects))g_doom_atmosphere.toggle_sounds();
    ImGui::SameLine(0,px(22));
    ImGui::TextColored(col(th.text_muted),"%s",g_doom_atmosphere.music_enabled
        ? "Launcher music paused during the match" : "Launcher music is off");
    if(chat.action!=LNG_ACTION_NONE || p->should_quit) {
        chat.action=LNG_ACTION_NONE;p->should_quit=false;
        if(!script)SDL_MinimizeWindow(p->window);
        back_to_game();
    }
    ImGui::End();
    draw_netplay_moderation_modal(&chat,th);
    draw_netplay_report_modal(&chat,th);
    ImGui::Render();
    glViewport(0,0,p->pixel_w,p->pixel_h);
    glClearColor(th.background.r,th.background.g,th.background.b,1.f);
    glClear(GL_COLOR_BUFFER_BIT);
#ifdef RUI_IMGUI_LEGACY_GL
    if(g_legacy_gl)ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());else
#endif
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if(script)launcher_debug_step(p,&chat);
    DoomUi::EndFrame();
    // Never use the launcher's legacy frame limiter in the game loop.
    SDL_GL_SwapWindow(p->window);
}

static void KeepMatchWindow(LauncherPlatform* p,LauncherModel* m,const LauncherTheme* th) {
    auto& window=*(match_ui=new DoomMatchWindow);
    // We handle each top-level close request by its window ID. SDL's
    // automatic quit also fires when the other window is temporarily hidden
    // (for example during fullscreen changes) and would end the match.
#ifdef SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE,"0");
#endif
    window.platform=*p;
    window.theme=*th;g_th=&window.theme;
    window.scale=p->display_scale;
    window.online=DoomXbandOnlineActive()!=0;
    window.lan=recomp_netplay_host_in_lan()!=0;
    window.connected=window.online || recomp_netplay_host_lan_match_active();
    window.script=getenv("LNG_SCRIPT") && getenv("LNG_TEST_HIDDEN");
    // All chat callbacks belong to the process-wide lobby, not the GUI stack.
    window.chat.netplay=m->netplay;
    window.chat.netplay_supported=m->netplay_supported;
    window.chat.netplay_mode=m->netplay_mode;
    window.chat.netplay_chat_seen_seq=m->netplay_chat_seen_seq;
    std::memcpy(window.chat.netplay_chat_edit,m->netplay_chat_edit,sizeof(m->netplay_chat_edit));
    // The launcher mixer was stopped before GOOD. Reopen just the effect
    // voices. No tracker is decoded while this window is retained.
    g_doom_atmosphere.save();
    g_doom_atmosphere.start_audio();
    g_doom_chrome.desktop.release();
    launcher_input_shutdown();
    SDL_GL_SetSwapInterval(0);
    const char* title="DoomSNESRecomp - XBAND";
    if(window.online)window.section="XBAND  /  ONLINE";
    else if(window.lan) {
        window.section="XBAND  /  LAN";
        if(const char *role=getenv("DOOM_XBAND_LOCAL_ROLE")) {
            const bool host=std::strcmp(role,"host")==0;
            title=host ? "DoomSNESRecomp - Host chat" : "DoomSNESRecomp - Guest chat";
            window.section=host ? "XBAND  /  LOCAL HOST" : "XBAND  /  LOCAL GUEST";
        }
    }
    SDL_SetWindowTitle(p->window,title);
    SDL_SetWindowOpacity(p->window,1);
    if(!window.script)SDL_ShowWindow(p->window);
    window.draw();
    SDL_GL_MakeCurrent(nullptr,nullptr);
    SDL_GL_ResetAttributes();
    p->window=nullptr;p->gl=nullptr;
    if(getenv("DOOM_LAUNCHER_UI_PROBE"))
        std::fprintf(stderr,"[doom-match-ui] retained online=%d lan=%d effects=%d tracker=%d music target=%d\n",
            window.online,window.lan,g_doom_atmosphere.sounds_enabled,
            g_doom_atmosphere.module!=nullptr,g_doom_atmosphere.music_wanted());
}
} // namespace

extern "C" int DoomXbandMatchUiActive(void) {return match_ui!=nullptr;}
extern "C" int DoomXbandMatchUiPrepareReturn(void) {
    if(!match_ui || (!match_ui->lan && !match_ui->online))return 0;
    returning_room.mode=match_ui->lan?1:2;
    returning_room.seen=match_ui->chat.netplay_chat_seen_seq;
    std::memcpy(returning_room.draft,match_ui->chat.netplay_chat_edit,sizeof(returning_room.draft));
    DoomXbandPregameNotifyReturn();
    DoomXbandMarkLobbyReturn();
    return 1;
}
extern "C" int DoomXbandMatchUiFocused(void) {
    return match_ui && SDL_GetKeyboardFocus()==match_ui->platform.window;
}
extern "C" void DoomXbandMatchUiRaise(void) {
    if(!match_ui)return;
    SDL_Window *w=match_ui->platform.window;
    if(SDL_GetWindowFlags(w)&SDL_WINDOW_MINIMIZED)SDL_RestoreWindow(w);
    SDL_RaiseWindow(w);
    if(match_ui->connected)match_ui->chat.netplay_chat_focus=true;
    if(getenv("DOOM_LAUNCHER_UI_PROBE"))
        std::fprintf(stderr,"[doom-match-ui] raised chat=%d\n",match_ui->connected);
    match_ui->dirty=true;
}
extern "C" int DoomXbandMatchUiEvent(const void *event) {
    if(!match_ui)return 0;
    auto& w=*match_ui;
    SDL_Event e=*static_cast<const SDL_Event*>(event);
#if defined(LNG_SDL3)
    if(SDL_GetWindowFromEvent(&e)!=w.platform.window)return 0;
    if(e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
#else
    if(!((e.type==SDL_WINDOWEVENT || e.type==SDL_KEYDOWN || e.type==SDL_KEYUP ||
         e.type==SDL_TEXTINPUT || e.type==SDL_TEXTEDITING || e.type==SDL_MOUSEMOTION ||
         e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP || e.type==SDL_MOUSEWHEEL)
         && e.window.windowID==SDL_GetWindowID(w.platform.window)))return 0;
    if(e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_CLOSE) {
#endif
        SDL_MinimizeWindow(w.platform.window);w.back_to_game();return 1;
    }
    scale_mouse_event(e,w.platform.input_scale);
    LNG_ImplSDL_ProcessEvent(&e);
    w.dirty=true;
    return 1;
}
extern "C" void DoomXbandMatchUiFrame(void *game_window) {
    if(!match_ui)return;
    auto& w=*match_ui;
    w.game=static_cast<SDL_Window*>(game_window);
    const auto *np=w.chat.netplay;
    const Uint64 now=SDL_GetTicks();
    if(np && (w.lan || w.online) && now>=w.next_chat) {
        // Keep chat work independent of how fast the game renders. The
        // gameplay transport and vote packets still run at full speed.
        w.next_chat=now+32;
        // LAN's game receiver drains the seated socket. Online signalling
        // belongs to the game, so pump only the existing chat connection.
        if(w.lan && recomp_netplay_host_lan_match_active() && np->pump)np->pump(np->ctx);
        if(w.online)rnet_lobby_pump();
        bool connected=w.lan ? recomp_netplay_host_lan_match_active() && !DoomXbandRuntimeLinkEnded() :
            rnet_lobby_connected() && rnet_lobby_in_lobby();
        if(connected!=w.connected){w.connected=connected;w.dirty=true;}
        int n=connected && np->chat_count && np->chat_get?np->chat_count(np->ctx):0;
        RecompLauncherCNetplayChatMessage last{};
        if(n && np->chat_get(np->ctx,n-1,&last) && last.seq!=w.last_message) {
            w.last_message=last.seq;
            w.dirty=true;
            // Deliver chat notifications even when minimized. The same
            // sequence cursor prevents replaying the sound on restore.
            auto& notify=g_doom_atmosphere.sounds.lobby;
            for(int i=0;i<n;++i) {
                RecompLauncherCNetplayChatMessage msg{};
                if(np->chat_get(np->ctx,i,&msg) && notify.incoming(msg.seq,msg.is_local,
                    msg.is_system,recomp_moderation_is_ignored(msg.account)))
                    g_doom_atmosphere.ui_sound(DoomLauncherSounds::ChatReceive);
            }
            notify.finish(last.seq);
            if(getenv("DOOM_LAUNCHER_UI_PROBE"))
                std::fprintf(stderr,"[doom-match-ui] lines=%d last_local=%d\n",n,last.is_local);
        }
    }
    // Leave the previous frame on the desktop while the game is focused.
    // No idle GL swaps, visualizer updates, sleep calls or second event pump.
    if(!w.script && ((!w.dirty && !DoomXbandMatchUiFocused()) || !w.visible()))return;
    if(now<w.next_draw)return;
    w.next_draw=now+32;
    SDL_Window *previous=SDL_GL_GetCurrentWindow();
    SDL_GLContext context=SDL_GL_GetCurrentContext();
#if defined(LNG_SDL3)
    if(!SDL_GL_MakeCurrent(w.platform.window,w.platform.gl))return;
#else
    if(SDL_GL_MakeCurrent(w.platform.window,w.platform.gl)!=0)return;
#endif
    w.dirty=false;
    w.draw();
    SDL_GL_MakeCurrent(previous,context);
}
extern "C" void DoomXbandMatchUiClose(void) {
    if(!match_ui)return;
    auto& p=match_ui->platform;
    SDL_Window *previous=SDL_GL_GetCurrentWindow();
    SDL_GLContext context=SDL_GL_GetCurrentContext();
    if(previous==p.window){previous=nullptr;context=nullptr;}
    SDL_GL_MakeCurrent(p.window,p.gl);
    CloseLauncherGraphics();
    launcher_platform_set_quit_sdl(false);
    launcher_platform_close(&p);
    launcher_platform_set_quit_sdl(true);
    SDL_GL_MakeCurrent(previous,context);
    delete match_ui;match_ui=nullptr;g_th=nullptr;
}
