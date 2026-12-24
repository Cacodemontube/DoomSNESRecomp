/* Doom's Version page. Included by the ImGui launcher alongside its other
 * Doom-specific panels. The ticker and readable view share the same copy. */
static const char* const DoomAuthorParagraphs[] = {
    "Codename Caco presents... DoomSNESRecomp! Now you can enjoy SNES Doom on a PC with tons of optional enhancements. "
    "You might wonder to yourself: \"Why play this on PC when PC Doom is a thing?\" and to be completely honest... "
    "It's merely for the novelty of playing Randal Linden's wonderful reverse engineered engine on hardware it wasn't supposed to... "
    "You can even play online and over LAN with friends, either with a Discord connection or a direct IP connection! "
    "I hope you guys like all the stuff added...",
    "Special thanks to: Super_Tails_66, rtxgtxnavi-gif, Chazgoat for their extensive work on playtesting the optimized builds "
    "and a very special thanks to the great Randal \"Randy\" Linden for his amazing engine he made in 1995. "
    "This project is dedicated to your work and I hope it will preserve it for years to come!",
    "P.S. This project has been made with AI assistance. I understand if it can bother some people but I promise that I'll give it "
    "much better quality control than the stereotypical \"vibe code slop\" you hear from online. Anyways Cacodemontube, out! :)"
};

static void DoomVersionLogo(ImDrawList* dl, ImVec2 center, float size, double seconds,
                            const LauncherTheme& th) {
    if (!g_brand.id || g_brand.w <= 0 || g_brand.h <= 0) return;
    const float r = size * .5f;
    const float angle = (float)std::fmod(seconds * (6.28318530718 / 12.0), 6.28318530718);
    const float sn = std::sin(angle), cs = std::cos(angle);
    // Keep the edge layers touching through the two edge-on frames.
    const float face = std::copysign(std::max(.028f,std::fabs(cs)),cs);
    const float w = r * .70f * g_brand.w / g_brand.h, h = r * .70f;
    // A restrained halo behind the red mark, using only existing draw-list
    // primitives and the launcher's logo texture on both OpenGL backends.
    for (int i = 8; i > 0; --i)
        dl->AddCircleFilled(center, r * (.22f + .092f*i), IM_COL32(212,36,23,5), 48);
    dl->AddCircle(center, r, imcol(th.accent2,.22f), 64);
    for (int i=0; i<4; ++i) {
        float a = i * 1.57079633f;
        dl->PathArcTo(center,r,a-.15f,a+.15f,8);
        dl->PathStroke(imcol(th.accent2,.78f),0,1.8f);
    }

    // Rotate the textured emblem in depth. Draw the darker edge first,
    // keeping a thin silhouette even when its face is edge-on.
    const float depth = r*.060f;
    auto corner = [&](float x, float y, float z) {
        const float k = 1.f / (1.f + (x*sn - z*cs) / (r*5.f));
        return ImVec2(center.x + (x*face + z*sn)*k, center.y + y*k);
    };
    const int layers = g_legacy_gl ? 5 : 8;
    for (int i=0; i<=layers; ++i) {
        const float z = (cs<0 ? -depth : depth) * (2.f*i/layers - 1.f);
        const int light = (int)(184.f + 71.f*std::fabs(cs));
        const ImU32 tint = i==layers ? IM_COL32(255,light,light,255) : IM_COL32(145,62,54,255);
        dl->AddImageQuad(tid(g_brand),
            corner(-w,-h,z),corner(w,-h,z),corner(w,h,z),corner(-w,h,z),
            ImVec2(0,0),ImVec2(1,0),ImVec2(1,1),ImVec2(0,1),tint);
    }
}

static void DoomVersionIdentity(const LauncherTheme& th, double elapsed, float compact) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const bool narrow = width < px(486);
    const float size = narrow ? px(80) : px(126-54*compact);
    const float height = narrow ? px(192) : px(138-44*compact);
    const float left = narrow ? p.x : p.x + size + px(42-10*compact);
    const float y = narrow ? p.y + size + px(12) : p.y + (height - px(90))*.5f;
    const float available = p.x + width - left;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    DoomVersionLogo(dl,ImVec2(narrow ? p.x+width*.5f : p.x+size*.5f+px(8),
        p.y+(narrow ? size : height)*.5f), size, elapsed, th);

    const char* name = "DoomSNESRecomp";
    const char* author = "Author: Lars de Wilde (Cacodemontube)";
    const char* environment = "SNESRecomp Dev Environment by: Matt Stanley (mstan)";
    const char* release = DOOM_DISPLAY_VERSION;
#ifdef DOOM_RELEASE_UPDATES
    const auto status = DoomUpdatePoll();
    if (status.demo && status.installed[0]) release = status.installed;
#endif
    char version[48];
    std::snprintf(version,sizeof(version),"V%s",release);
    ImFont* title = g_doom_title_font ? g_doom_title_font : ImGui::GetFont();
    const float badge = ImGui::CalcTextSize(version).x + px(28);
    const float natural = title->CalcTextSizeA(px(36),FLT_MAX,0,name).x;
    const float scale = std::clamp((available-badge-px(16))/natural,.4f,1.f);
    const float name_w = natural*scale, title_h = px(36)*scale;
    const float x = narrow ? left+(available-name_w-badge-px(16))*.5f : left;
    dl->AddText(title,title_h,ImVec2(x+1,y+2),IM_COL32(0,0,0,175),name);
    dl->AddText(title,title_h,ImVec2(x,y),imcol(th.text),name);
    const ImVec2 tag(x+name_w+px(16),y+(title_h-px(28))*.5f+1);
    const ImVec2 end(tag.x+badge,tag.y+px(28));
    dl->AddRectFilled(tag,end,imcol(th.accent2,.12f),px(6));
    dl->AddRect(tag,end,imcol(th.accent2,.6f),px(6));
    dl->AddText(ImVec2(tag.x+px(14),tag.y+(px(28)-ImGui::GetFontSize())*.5f),imcol(th.accent2),version);
    const float fit = std::min(1.f,available/ImGui::CalcTextSize(environment).x);
    float line_y = y+title_h+px(8);
    for(const char* line : {author,environment}) {
        const float line_w = ImGui::CalcTextSize(line).x*fit;
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize()*fit,
            ImVec2(narrow ? left+(available-line_w)*.5f : left,line_y),
            imcol(th.text,.89f),line);
        line_y += ImGui::GetFontSize()*fit+px(5);
    }
    ImGui::Dummy(ImVec2(width,height));
}

static void DoomVersionTicker(const LauncherTheme& th, double seconds, float compact) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, h = px(60-20*compact);
    const ImVec2 end(p.x+w,p.y+h);
    const ImU32 ink = IM_COL32(3,14,9,255), clear = IM_COL32(3,14,9,0);
    dl->AddRectFilled(p,end,ink,px(7));
    ImFont* font = g_doom_scroll_font ? g_doom_scroll_font : ImGui::GetFont();
    const float font_h = px(22);
    static const std::string message = [] {
        std::string text;
        for (const char* part : DoomAuthorParagraphs) {
            if (!text.empty()) text += ' ';
            text += part;
        }
        return text;
    }();
    const float period = font->CalcTextSizeA(font_h,FLT_MAX,0,message.c_str()).x + px(96);
    // Allow time to read the opening words after the page slides in.
    const float offset = (float)std::fmod(std::max(0.0,seconds-2.0)*82.0,period);
    const float inset = px(24);
    dl->PushClipRect(ImVec2(p.x+1,p.y),ImVec2(end.x-1,end.y),true);
    for (float x=p.x+inset-offset; x<end.x; x+=period) {
        dl->AddText(font,font_h,ImVec2(x,p.y+(h-font_h)*.5f),IM_COL32(126,242,151,255),message.c_str());
    }
    const float top=p.y+px(7), bottom=end.y-px(7);
    dl->AddRectFilledMultiColor(ImVec2(p.x,top),ImVec2(p.x+inset,bottom),ink,clear,clear,ink);
    dl->AddRectFilledMultiColor(ImVec2(end.x-inset,top),ImVec2(end.x,bottom),clear,ink,ink,clear);
    dl->PopClipRect();
    dl->AddRect(p,end,imcol(th.accent2,.32f),px(7));
    ImGui::Dummy(ImVec2(w,h));
}

static void DoomVersionPage(const LauncherTheme& th) {
    struct Playback {
        int frame=-1;
        double opened=0, last=0, elapsed=0;
        bool paused=false, expanded=false;
    };
    static Playback message;
    const double now=ImGui::GetTime();
    const int frame=ImGui::GetFrameCount();
    if (frame!=message.frame+1 || now<message.last) {
        message=Playback{};
        message.opened=message.last=now;
    }
    if (!message.paused && !message.expanded) message.elapsed+=now-message.last;
    message.last=now;
    message.frame=frame;

    // Keep all three sections visible on shorter laptop screens. Measure
    // the body itself so expanding the letter cannot change the layout.
    const float room=ImGui::GetWindowHeight();
    const float compact=std::clamp((px(680)-room)/px(352),0.f,1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(px(24-5*compact),px(24-15*compact)));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(px(8),px(8-4*compact)));
    if (begin_panel("doom_version")) {
        if (room>=px(306)) eyebrow("VERSION INFORMATION");
        DoomVersionIdentity(th,now-message.opened,compact);
    }
    end_panel();
    if (begin_panel("doom_note")) {
        const float width=ImGui::GetContentRegionAvail().x;
        const float right=ImGui::GetCursorPosX()+width;
        const float y=ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(y+px(7));
        eyebrow("FROM THE AUTHOR");
        const float row=width<px(425) ? ImGui::GetCursorPosY() : y;
        const float controls=message.expanded ? px(128) : px(208);
        ImGui::SetCursorPos(ImVec2(right-controls,row));
        if (!message.expanded) {
            if (DoomUi::Button(message.paused ? "Resume###motion" : "Pause###motion",ImVec2(px(96),px(30))))
                message.paused=!message.paused;
            ImGui::SameLine(0,px(8));
        }
        if (DoomUi::Button(message.expanded ? "Back to ticker###read" : "Read all###read",
                           ImVec2(message.expanded ? px(128) : px(104),px(30))))
            message.expanded=!message.expanded;
        ImGui::SetCursorPosY(row+px(44-8*compact));
        if (message.expanded) {
            ImGui::PushTextWrapPos(0);
            for (const char* part : DoomAuthorParagraphs) ImGui::TextUnformatted(part);
            ImGui::PopTextWrapPos();
        } else DoomVersionTicker(th,message.elapsed,compact);
    }
    end_panel();
    if (begin_panel("doom_transparency")) {
        eyebrow("AI ASSISTANCE");
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted("I used AI to help write and review code, track down bugs, and build tests for DoomSNESRecomp. "
                               "I directed the changes and tested the game with feedback from players.");
        ImGui::PopTextWrapPos();
    }
    end_panel();
    ImGui::PopStyleVar(2);
}
