// Inside launcher_imgui.cpp's UI namespace.
static bool doom_update_safe(const LauncherModel* m) {
    if (m->in_session || m->action != LNG_ACTION_NONE) return false;
#ifdef DOOM_XBAND_EXPERIMENT
    if (DoomXbandLocalPairRunning() || std::getenv("DOOM_XBAND_LOCAL_ROLE") ||
        std::getenv("DOOM_XBAND_UDP_ROLE")) return false;
#endif
    return m->view == LNG_VIEW_DASHBOARD || m->view == LNG_VIEW_SETTINGS;
}
static void doom_update_settings(LauncherModel* m, const LauncherTheme& th) {
    if (!doom_update_safe(m)) return;
    const auto status = DoomUpdatePoll();
    const float button = px(194);
    const auto available = ImGui::GetContentRegionAvail().x;
    ImGui::AlignTextToFramePadding();
    if (status.demo) ImGui::TextColored(col(th.accent2),"Offline update demo   /   v%s",status.installed);
    else {
        if (DoomUi::Checkbox("Check for updates at startup",&g_doom_atmosphere.check_updates)) {
            g_doom_atmosphere.save();
            if (!g_doom_atmosphere.check_updates) DoomUpdateDismiss();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Checks for stable GitHub releases when the launcher opens. Installation always asks first.");
    }
    if (available > button + px(310)) {
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x-button);
    }
    if (DoomUi::Button(status.demo ? "Check local demo" : "Check for updates",ImVec2(button,px(32))))
        DoomUpdateCheck(1);
    ImGui::Spacing();
}

static void doom_draw_update(LauncherModel* m,const LauncherTheme& th) {
    if (!doom_update_safe(m) || g_doom_atmosphere.active_intro()) return;
    const auto s = DoomUpdatePoll();
    constexpr const char* id = "DoomSNESRecomp update###DoomRelease";
    const bool open = ImGui::IsPopupOpen(id);
    if (!open) {
        if (s.phase == DOOM_UPDATE_IDLE || (s.phase != DOOM_UPDATE_INSTALLED && !s.manual &&
            (s.phase != DOOM_UPDATE_AVAILABLE || !g_doom_atmosphere.check_updates ||
             m->view != LNG_VIEW_DASHBOARD))) return;
        if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) return;
        ImGui::OpenPopup(id);
    }
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(),ImGuiCond_Always,ImVec2(.5f,.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(vp->Size.x-px(32),px(510)),0),ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(px(22),px(18)));
    if (ImGui::BeginPopupModal(id,nullptr,ImGuiWindowFlags_AlwaysAutoResize |
                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
        bool close = false;
        ImGui::PushTextWrapPos(0);
        switch (s.phase) {
        case DOOM_UPDATE_AVAILABLE: {
            ImGui::TextColored(col(th.accent2),s.demo ? "LOCAL UPDATE DEMO" : "NEW RELEASE AVAILABLE");
            ImGui::Spacing();
            ImGui::Text("v%s   to   v%s      |      %.1f MB",s.installed,s.offered,s.bytes/1000000.0);
            ImGui::Spacing();
            if (s.demo)
                ImGui::TextUnformatted("This simulation uses the ZIP included with the demo. No download is needed.");
            else
                ImGui::TextUnformatted("Get the latest Windows release from Cacodemontube/DoomSNESRecomp on GitHub.");
            ImGui::Spacing();
            if (s.separate)
                ImGui::TextUnformatted("The public release will open in a separate folder under releases. Your development build will stay here.");
            else
                ImGui::TextUnformatted("Your current files will be backed up in Update Backups. Your ROM, saves and settings stay in place.");
            ImGui::Dummy(ImVec2(0,px(9)));
            const float width = ImGui::GetContentRegionAvail().x;
            const float later = px(118);
            if (DoomUi::Button("Update and restart",ImVec2(width-later-ImGui::GetStyle().ItemSpacing.x,px(39))))
                DoomUpdateInstall();
            ImGui::SameLine();
            close = DoomUi::Button("Later",ImVec2(later,px(39))) || ImGui::IsKeyPressed(ImGuiKey_Escape);
            break;
        }
        case DOOM_UPDATE_CHECKING:
            ImGui::TextUnformatted(s.demo?"Checking the local package...":"Checking GitHub for a new release...");
            ImGui::Spacing();
            close = DoomUi::Button("Hide",ImVec2(px(125),px(34)));
            break;
        case DOOM_UPDATE_DOWNLOADING:
        case DOOM_UPDATE_VERIFYING:
        case DOOM_UPDATE_READY:
        case DOOM_UPDATE_RESTARTING:
            ImGui::TextColored(col(th.accent2),"UPDATING TO v%s",s.offered);
            ImGui::Spacing();
            ImGui::TextUnformatted(s.phase == DOOM_UPDATE_DOWNLOADING ?
                (s.demo ? "Opening the local package..." : "Downloading from GitHub...") :
                s.phase == DOOM_UPDATE_VERIFYING ? "Checking the ZIP and backing up your files..." : "Restarting the launcher...");
            ImGui::Spacing();
            ImGui::ProgressBar(s.percent/100.f,ImVec2(-1,px(18)));
            if (s.phase == DOOM_UPDATE_READY && DoomUpdateCommit()) {
                g_doom_atmosphere.stop_music_for_launch();
                g_doom_atmosphere.close_sound_played=true;
                m->action=LNG_ACTION_QUIT;
            }
            break;
        case DOOM_UPDATE_INSTALLED:
        case DOOM_UPDATE_CURRENT:
        case DOOM_UPDATE_ERROR:
            if (s.phase == DOOM_UPDATE_ERROR) {
                ImGui::TextColored(col(th.accent2),"UPDATE UNAVAILABLE");
                ImGui::Spacing();
                ImGui::TextUnformatted(s.error);
            } else if (s.phase == DOOM_UPDATE_INSTALLED) {
                ImGui::TextColored(col(th.accent2),s.demo ? "SIMULATION COMPLETE" : "UPDATE INSTALLED");
                ImGui::Spacing();
                ImGui::Text("DoomSNESRecomp v%s is running.",s.installed);
                if (s.demo) ImGui::TextUnformatted("Only this demo was updated. No public release was installed.");
            } else {
                ImGui::TextColored(col(th.accent2),"UP TO DATE");
                ImGui::Spacing();
                if (s.separate && s.offered[0])
                    ImGui::Text("Release v%s is already installed in your releases folder.",s.offered);
                else
                    ImGui::Text(s.demo ? "The offline demo is already at v%s." : "You have the latest release, v%s.",s.installed);
            }
            ImGui::Dummy(ImVec2(0,px(8)));
            close = DoomUi::Button("OK",ImVec2(px(128),px(36))) || ImGui::IsKeyPressed(ImGuiKey_Escape);
            break;
        default: close = true; break;
        }
        ImGui::PopTextWrapPos();
        if (close) { DoomUpdateDismiss(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

