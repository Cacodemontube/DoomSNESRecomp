/* Shared by the XBAND setup dialog and the waiting room. The local copy
 * holds this player's preferences only. Never copy a guest's view of the
 * host's rules back into it. */
static DoomXbandSettings xband_preferences;
static const char *const xband_modes[]={"Deathmatch","Cooperative campaign"};
static const int xband_limits[]={0,5,10,20};
static const char *const xband_finishes[]={
    "Unlimited (end at level exit)","First to 5 frags","First to 10 frags","First to 20 frags"
};
static const char *const xband_skills[]={
    "I'm Too Young to Die","Hey, Not Too Rough","Hurt Me Plenty","Ultra-Violence","Nightmare!"
};

static int DoomXbandFinishIndex(int limit) {
    for(int i=0;i<IM_ARRAYSIZE(xband_limits);++i)
        if(xband_limits[i]==limit)return i;
    return 0;
}

// Keep dialogs and their close buttons inside the custom frame after a resize.
static void DoomXbandRoomPopupBounds() {
    const ImGuiViewport *vp=ImGui::GetMainViewport();
    ImVec2 center=vp->GetCenter();
    center.y+=px(12);
    ImGui::SetNextWindowPos(center,ImGuiCond_Always,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0,0),
        ImVec2((std::max)(1.0f,vp->Size.x-px(24)),(std::max)(1.0f,vp->Size.y-px(64))));
}

static bool DoomXbandSelectRoomMode(LauncherModel *m,const DoomXbandSettings &options) {
    const auto *np=np_cb(m);
    const int variant=DoomXbandSettingsVariant(&options);
    return variant>=0 && np && np->session_variant_set && !np->session_variant_set(np->ctx,variant);
}

static bool DoomXbandRoomChoice(const char *label,float width,bool editable,
                                int &index,const char *const *items,int count) {
    bool changed=false;
    if(editable) {
        ImGui::PushID(label);
        ImGui::SetNextItemWidth(width);
        if(DoomUi::BeginCombo("##rule",items[index],ImGuiComboFlags_HeightRegular)) {
            for(int i=0;i<count;++i) {
                const bool selected=i==index;
                if(DoomUi::Selectable(items[i],selected) && !selected) {
                    index=i;
                    changed=true;
                }
                if(selected)ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    } else {
        /* Keep the same line height and full contrast without suggesting
         * that a guest can open this dropdown. */
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(items[index]);
    }
    return changed;
}

// The same controls set defaults in setup and live rules in the lobby.
// Guests always see the agreed values, even if their own defaults differ.
static bool DoomXbandPickupControls(unsigned &rules,bool editable) {
    const char* respawn="Items respawn (30s)";
    const char* stay="Weapons stay";
    const float gap=px(22);
    const float needed=ImGui::CalcTextSize(respawn).x+ImGui::CalcTextSize(stay).x+gap+
                       2*(ImGui::GetFrameHeight()+ImGui::GetStyle().ItemInnerSpacing.x);
    const bool row=ImGui::GetContentRegionAvail().x>=needed;
    bool items=(rules&DOOM_XBAND_RESPAWN_ITEMS)!=0;
    bool weapons=(rules&DOOM_XBAND_WEAPONS_STAY)!=0;
    if(!editable) {
        ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha,0.82f);
        ImGui::BeginDisabled();
    }
    bool changed=DoomUi::Checkbox(respawn,&items);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled|ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Items return after 30 seconds of play.\nPartial invisibility and invulnerability never respawn.");
    if(row)ImGui::SameLine(0,gap);
    changed|=DoomUi::Checkbox(stay,&weapons);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled|ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Weapons stay on the map for both players.\nEach player can take each weapon once per life.\nThis overrides the respawn timer for weapons.");
    if(!editable) {
        ImGui::EndDisabled();
        ImGui::PopStyleVar();
        return false;
    }
    if(changed)rules=(items?DOOM_XBAND_RESPAWN_ITEMS:0)|(weapons?DOOM_XBAND_WEAPONS_STAY:0);
    return changed;
}

static char xband_local_note[256];
static bool xband_rotations_checked;

static void DoomXbandSavePersonal(const DoomXbandSettings &next) {
    if(DoomXbandSettingsWrite(DOOM_XBAND_SETTINGS_FILE,&next))
        xband_preferences=next;
    else
        std::snprintf(xband_local_note,sizeof(xband_local_note),"Could not save your multiplayer settings.");
}

static bool DoomXbandHasIWAD() {
    char wad[4096];
    return snes_mod_runtime_resource_path_c("doom.rotations","pc-rotations","doom-wad",wad,sizeof(wad))
        && DoomRotationsCheckIWAD(wad,nullptr,0);
}

static void DoomXbandChooseIWAD(LauncherModel *m,bool setup) {
    PickRequest req;
    req.title="Choose DOOM.WAD from Doom or The Ultimate Doom";
    req.patterns={"*.wad","*.WAD"};
    req.description="Doom IWAD";
    req.from_setup=setup;
    req.on_pick=[m](const char *path) {
        if(!path)return;
        if(!DoomRotationsCheckIWAD(path,xband_local_note,sizeof(xband_local_note)))return;
        const auto *mods=m->mods;
        if(!mods || !mods->feature_resource_set_path ||
           !mods->feature_resource_set_path(mods->ctx,"doom.rotations","pc-rotations","doom-wad",path) ||
           !snes_mod_runtime_save_selections_c()) {
            std::snprintf(xband_local_note,sizeof(xband_local_note),"Could not save the local IWAD selection.");
            return;
        }
        DoomXbandSettings next=xband_preferences;
        next.sprite_rotations=1;
        DoomXbandSavePersonal(next);
    };
    // A native dialog would stop polling the network while a player browses.
    if(setup)ui_pick(m,std::move(req));
    else open_builtin_picker(m,std::move(req));
}

static void DoomXbandPersonalSettings(LauncherModel *m,const LauncherTheme &th,bool setup) {
    if(!xband_rotations_checked) {
        xband_rotations_checked=true;
        if(xband_preferences.sprite_rotations && !DoomXbandHasIWAD()) {
            xband_preferences.sprite_rotations=0;
            std::snprintf(xband_local_note,sizeof(xband_local_note),
                          "Doom IWAD unavailable. Tick Sprite rotations to choose it again.");
        }
    }
    const float width=ImGui::GetContentRegionAvail().x;
    const char *labels[]={"Game sound effects","Animated marines","Sprite rotations (IWAD)"};
    const auto itemWidth=[](const char *label) {
        return ImGui::GetFrameHeight()+ImGui::GetStyle().ItemInnerSpacing.x+ImGui::CalcTextSize(label).x;
    };
    const float first=itemWidth(labels[0]),second=itemWidth(labels[1]),last=itemWidth(labels[2]);
    const bool row=first+second+last+px(24)<=width;
    const float gap=row?(width-first-second-last)*0.5f:px(16);
    bool sound=xband_preferences.sound_effects!=0;
    bool animated=xband_preferences.animated_marines!=0;
    bool rotations=xband_preferences.sprite_rotations!=0;
    bool changed=DoomUi::Checkbox(labels[0],&sound);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Play multiplayer sound effects. Launcher sounds are separate.");
    if(row || first+gap+second<=width)ImGui::SameLine(0,gap);
    changed|=DoomUi::Checkbox(labels[1],&animated);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Show walking, firing and pain animations. Off uses the original shooting pose.");
    if(row)ImGui::SameLine(0,gap);
    if(DoomUi::Checkbox(labels[2],&rotations)) {
        xband_local_note[0]=0;
        if(rotations && !DoomXbandHasIWAD())DoomXbandChooseIWAD(m,setup);
        else changed=true;
    }
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Show marines, enemies and projectiles from eight angles.\nOnly you need DOOM.WAD from Doom or The Ultimate Doom.");
    if(changed) {
        DoomXbandSettings next=xband_preferences;
        next.sound_effects=sound;
        next.animated_marines=animated;
        next.sprite_rotations=rotations;
        DoomXbandSavePersonal(next);
    }
    if(xband_local_note[0]) {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(col(th.warn),"%s",xband_local_note);
        ImGui::PopTextWrapPos();
    } else if(setup) {
        ImGui::TextWrapped("Rotations use your copy of DOOM.WAD. The other player can use frontal sprites.");
    }
}

static void DoomXbandRoomPanel(LauncherModel *m,const LauncherTheme &th,
                               const RecompLauncherCNetplayCallbacks *np,bool host,bool compact) {
    const int variant=np->session_variant_get?np->session_variant_get(np->ctx):-1;
    const auto *rule=DoomXbandRuleForVariant(variant);
    const bool editable=host && np->session_variant_set;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(px(14),px(compact?8:14)));
    if(compact)ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(px(8),px(5)));
    ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0.018f,0.060f,0.036f,0.83f));
    if(ImGui::BeginChild("##xband_room_options",ImVec2(0,0),
                         ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY)) {
        const float width=ImGui::GetContentRegionAvail().x;
        const float gap=px(16);
        const bool pair=width>=px(460);
        const float left=pair?(width-gap)*0.46f:width;
        const float right=pair?width-left-gap:width;
        const float second=ImGui::GetCursorPosX()+left+gap;
        ImGui::TextColored(col(th.accent2),"MATCH RULES");
        ImGui::SameLine(0,gap);
        ImGui::TextColored(col(th.text_muted),host?"You are the host":"Set by the host");
        if(rule) {
            /* When switching modes, restore the host's last choice for
             * that mode. The inactive preference never goes on the wire. */
            int mode=rule->cooperative;
            ImGui::TextColored(col(th.text_muted),"Game mode");
            if(pair) {
                ImGui::SameLine(second);
                ImGui::TextColored(col(th.text_muted),mode?"Co-op difficulty":"Round ends");
            }
            bool changed=DoomXbandRoomChoice("Game mode",left,editable,mode,
                                             xband_modes,IM_ARRAYSIZE(xband_modes));
            DoomXbandSettings next=xband_preferences;
            next.cooperative=mode;
            if(pair)ImGui::SameLine(second);
            else ImGui::TextColored(col(th.text_muted),mode?"Co-op difficulty":"Round ends");
            if(mode) {
                if(!changed)next.coop_difficulty=rule->coop_difficulty;
                changed|=DoomXbandRoomChoice("Co-op difficulty",right,editable,
                    next.coop_difficulty,xband_skills,IM_ARRAYSIZE(xband_skills));
            } else {
                int finish=DoomXbandFinishIndex(changed?next.frag_limit:rule->frag_limit);
                changed|=DoomXbandRoomChoice("Round ends",right,editable,finish,
                                             xband_finishes,IM_ARRAYSIZE(xband_finishes));
                next.frag_limit=xband_limits[finish];
            }
            next.pickup_rules=rule->pickup_rules;
            changed|=DoomXbandPickupControls(next.pickup_rules,editable);
            if(changed && editable) {
                if(!DoomXbandSelectRoomMode(m,next)) {
                    std::snprintf(m->netplay_status,sizeof(m->netplay_status),
                                  "Could not update the room. Check the connection and try again.");
                } else {
                    xband_preferences=next;
                    if(!DoomXbandSettingsWrite(DOOM_XBAND_SETTINGS_FILE,&xband_preferences))
                        std::snprintf(m->netplay_status,sizeof(m->netplay_status),
                                      "Room updated, but the new defaults could not be saved.");
                }
            }
            if(!compact) {
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(col(th.text_muted),"%s",mode?
                    "Exit a level to continue the campaign together.":
                    (next.frag_limit?"A level exit or the frag limit starts a new map vote.":
                                     "Exit the level to end the round and vote again."));
                ImGui::PopTextWrapPos();
            }
        } else {
            ImGui::TextColored(col(th.warn),"Unsupported rules. Both players need the same build.");
        }
        if(!compact)ImGui::Spacing();
        ImGui::Separator();
        if(!compact)ImGui::Spacing();
        ImGui::TextColored(col(th.accent2),"YOUR SETTINGS");
        ImGui::SameLine(0,gap);
        ImGui::TextColored(col(th.text_muted),"Only on this PC");
        DoomXbandPersonalSettings(m,th,false);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(compact?2:1);
}
