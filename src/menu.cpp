#include "menu.h"
#include "game.h"
#include "signatures.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdio>

static const ImVec4 kAlert(0.85f, 0.42f, 0.38f, 1), kDim(0.56f, 0.56f, 0.55f, 1);   // the only non-grey is the alert
static game::Snapshot snap;
static game::Guard guard = game::Guard::Unknown;
static int* g_binding;              // hotkey being rebound
static char g_toast[96]; static ULONGLONG g_toastUntil;
static ImFont* g_font;

void MenuInitStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = s.GrabRounding = s.TabRounding = s.ScrollbarRounding = 0;
    s.WindowPadding = ImVec2(8, 8); s.FramePadding = ImVec2(5, 2); s.ItemSpacing = ImVec2(8, 4); s.ItemInnerSpacing = ImVec2(5, 4);
    s.IndentSpacing = 16; s.ScrollbarSize = 12; s.GrabMinSize = 9; s.WindowBorderSize = 1; s.FrameBorderSize = 1;
    auto grey = [](float v, float a = 1) { return ImVec4(v, v, v * 0.985f, a); };
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = grey(0.86f); c[ImGuiCol_TextDisabled] = grey(0.46f);
    c[ImGuiCol_WindowBg] = grey(0.105f, 0.94f); c[ImGuiCol_PopupBg] = grey(0.13f, 0.98f); c[ImGuiCol_ChildBg] = grey(0, 0);
    c[ImGuiCol_Border] = grey(0.27f); c[ImGuiCol_Separator] = grey(0.25f);
    c[ImGuiCol_TitleBg] = grey(0.13f); c[ImGuiCol_TitleBgActive] = grey(0.19f); c[ImGuiCol_TitleBgCollapsed] = grey(0.13f, 0.8f);
    c[ImGuiCol_FrameBg] = grey(0.16f); c[ImGuiCol_FrameBgHovered] = grey(0.21f); c[ImGuiCol_FrameBgActive] = grey(0.25f);
    c[ImGuiCol_CheckboxSelectedBg] = grey(0.21f);
    c[ImGuiCol_CheckMark] = grey(0.84f); c[ImGuiCol_SliderGrab] = grey(0.45f); c[ImGuiCol_SliderGrabActive] = grey(0.62f);
    c[ImGuiCol_Button] = grey(0.21f); c[ImGuiCol_ButtonHovered] = grey(0.28f); c[ImGuiCol_ButtonActive] = grey(0.34f);
    c[ImGuiCol_Header] = grey(0.19f); c[ImGuiCol_HeaderHovered] = grey(0.25f); c[ImGuiCol_HeaderActive] = grey(0.30f);
    c[ImGuiCol_ScrollbarBg] = grey(0, 0); c[ImGuiCol_ScrollbarGrab] = grey(0.28f); c[ImGuiCol_ScrollbarGrabHovered] = grey(0.36f); c[ImGuiCol_ScrollbarGrabActive] = grey(0.44f);
    c[ImGuiCol_ResizeGrip] = grey(0.25f); c[ImGuiCol_ResizeGripHovered] = grey(0.35f); c[ImGuiCol_ResizeGripActive] = grey(0.45f);
    c[ImGuiCol_NavCursor] = grey(0.6f); c[ImGuiCol_TextSelectedBg] = grey(0.35f);
    c[ImGuiCol_TableRowBg] = c[ImGuiCol_TableRowBgAlt] = grey(0, 0);
    wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH);
    char path[MAX_PATH * 3]; WideCharToMultiByte(CP_UTF8, 0, win, -1, path, sizeof path, nullptr, nullptr);
    strcat_s(path, "\\Fonts\\tahoma.ttf");
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) g_font = ImGui::GetIO().Fonts->AddFontFromFileTTF(path, 15.0f);
    if (!g_font) g_font = ImGui::GetIO().Fonts->AddFontDefault();
    s.FontSizeBase = 15.0f;
}

static const char* KeyName(int vk) {
    static char b[32];
    if (!vk) return "None";
    if (vk == VK_INSERT) return "Insert";
    if (vk >= VK_F1 && vk <= VK_F24) { snprintf(b, sizeof b, "F%d", vk - VK_F1 + 1); return b; }
    UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    if (vk == VK_HOME || vk == VK_END || vk == VK_DELETE || vk == VK_PRIOR || vk == VK_NEXT || (vk >= VK_LEFT && vk <= VK_DOWN)) sc |= 0x100;
    if (GetKeyNameTextA(sc << 16, b, sizeof b) > 0) return b;
    snprintf(b, sizeof b, "0x%02X", vk); return b;
}

static float Scale() { return cfg.uiScale * std::clamp(ImGui::GetIO().DisplaySize.y / 1080.0f, 0.8f, 2.0f); }
bool MenuIsBindingKey() { return g_binding != nullptr; }
bool MenuHasToast() { return GetTickCount64() < g_toastUntil; }
void MenuToast(const Toggle& t) {
    snprintf(g_toast, sizeof g_toast, "%s: %s%s", t.label, t.on ? "ON" : "OFF", t.on && !game::WritesAllowed() ? " (blocked: not offline)" : "");
    g_toastUntil = GetTickCount64() + 1800;
}
void MenuDrawToast() {
    if (!MenuHasToast()) return;
    ImGui::GetStyle().FontScaleMain = Scale();
    ImGui::SetNextWindowPos(ImVec2(24, 24));
    ImGui::Begin("##toast", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    ImGui::TextUnformatted(g_toast);
    ImGui::End();
}

static game::Bar g_bars[48]; static int g_barCount;
bool MenuHasBars() {
#ifdef TRAINER_READONLY
    const bool on = true;                    // drawing only reads, so the diagnostics build always shows them
#else
    const bool on = toggles[T_Bars].on;
#endif
    g_barCount = on && guard == game::Guard::Offline ? game::EnemyBars(g_bars, IM_ARRAYSIZE(g_bars), cfg.barRange) : 0;
    return g_barCount > 0;
}
void MenuDrawBars() {
    ImDrawList* d = ImGui::GetBackgroundDrawList(); const ImVec2 size = ImGui::GetIO().DisplaySize;
    for (int i = 0; i < g_barCount; i++) {
        const game::Bar& b = g_bars[i];
        const float w = b.width * size.x, h = std::max(4.0f, size.y / 200), x = floorf(b.x * size.x - w / 2), y = floorf(b.y * size.y - h);
        d->AddRectFilled(ImVec2(x - 1, y - 1), ImVec2(x + w + 1, y + h + 1), IM_COL32(0, 0, 0, 170));
        d->AddRectFilled(ImVec2(x, y), ImVec2(x + w * b.frac, y + h), b.frac > 0.3f ? IM_COL32(205, 205, 200, 235) : IM_COL32(190, 90, 80, 235));
        if (!cfg.barNumbers) continue;
        char t[16]; snprintf(t, sizeof t, "%d", b.hp);
        const float fs = size.y / 72; const ImVec2 ts = g_font->CalcTextSizeA(fs, FLT_MAX, 0, t), at(floorf(b.x * size.x - ts.x / 2), y - ts.y - 1);
        d->AddText(g_font, fs, ImVec2(at.x + 1, at.y + 1), IM_COL32(0, 0, 0, 200), t);
        d->AddText(g_font, fs, at, IM_COL32(225, 225, 220, 240), t);
    }
}

void MenuTick() {
    if (game::TakeMessage(g_toast, sizeof g_toast) && cfg.showMessage) g_toastUntil = GetTickCount64() + 1800;
    static ULONGLONG last; static game::Guard shown = (game::Guard)-1; static std::string why; static int lastMode = -2;
    if (GetTickCount64() - last < 100) return;
    last = GetTickCount64();
    guard = game::CheckGuard();
    if (guard != shown || why != game::GuardReason()) {
        shown = guard; why = game::GuardReason();
        LOGI("guard: %s (%s)", guard == game::Guard::Offline ? "OFFLINE, allowed" : guard == game::Guard::Online ? "ONLINE, blocked" : "not ready, blocked", why.c_str());
    }
    int mode = game::Mode();
    if (mode != lastMode) { lastMode = mode; LOGI("mode: %s", mode == 0 ? "campaign" : mode == 1 ? "Mercenaries" : "none"); }
}

static void Help(const char* t) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", t); }
static void Gap() { ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing(); }

static void DrawToggle(int id) {
    Toggle& t = toggles[id];
    const bool ok = game::HookOk(id);
    ImGui::BeginDisabled(!ok);
    if (ImGui::Checkbox(t.label, &t.on)) ConfigTouch();
    ImGui::EndDisabled();
    Help(t.help);
    if (!ok) { ImGui::SameLine(); ImGui::TextDisabled("(not available)"); }
    else if (t.hotkey) { ImGui::SameLine(); ImGui::TextDisabled("(%s)", KeyName(t.hotkey)); }
}
static void Slider(const char* label, float* v, float lo, float hi, const char* fmt) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::SliderFloat(label, v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp)) ConfigTouch();
}
static void SubSlider(const char* label, float* v, float lo, float hi, const char* fmt) { ImGui::Indent(); Slider(label, v, lo, hi, fmt); ImGui::Unindent(); }
static void BindButton(const char* id, int* key, bool allowNone) {
    ImGui::PushID(id);
    char text[64]; snprintf(text, sizeof text, "%s###b", g_binding == key ? "Press a key..." : KeyName(*key));
    if (ImGui::Button(text, ImVec2(ImGui::GetFontSize() * 7, 0))) g_binding = key;
    if (allowNone && *key) { ImGui::SameLine(); if (ImGui::SmallButton("Clear")) { *key = 0; ConfigTouch(); } }
    ImGui::PopID();
}
static void PollBinding() {
    if (!g_binding) return;
    static bool armed; static int* last;
    if (last != g_binding) { last = g_binding; armed = false; }
    bool any = false;
    for (int k = 8; k < 255; k++) {
        if (k >= VK_SHIFT && k <= VK_MENU) continue;
        if (!(GetAsyncKeyState(k) & 0x8000)) continue;
        any = true;
        if (!armed) continue;
        if (k != VK_ESCAPE) { *g_binding = k; ConfigTouch(); }
        g_binding = nullptr; last = nullptr; return;
    }
    if (!any && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) armed = true;
}

static void TabCharacter() {
    ImGui::TextUnformatted(snap.player ? game::CharacterName(snap.player).c_str() : "Not in a chapter");
    if (snap.partner) { ImGui::SameLine(); ImGui::TextColored(kDim, "with %s", game::CharacterName(snap.partner).c_str()); }
    ImGui::BeginDisabled(!game::SwitchOk() || !snap.partner || guard != game::Guard::Offline);
    if (ImGui::Button("Switch to partner")) game::RequestSwitch();
    ImGui::EndDisabled();
    ImGui::SameLine(); ImGui::TextDisabled("(%s%s)", KeyName(cfg.switchKey), cfg.padSwitch ? " or L3 + R3" : "");
    Help("Swaps places with your partner on the spot. Campaign only.");
}
static void TabPlayer() {
    for (int t : {T_God, T_Stamina, T_Ammo, T_Grenades, T_Tablets, T_NoRecoil, T_NoSway, T_OneHit}) DrawToggle(t);
    DrawToggle(T_Speed); SubSlider("Speed", &cfg.runSpeed, 0.5f, 3.0f, "%.2fx");
    DrawToggle(T_AimSpeed); SubSlider("Aiming speed", &cfg.aimSpeed, 0.5f, 3.0f, "%.2fx");
}
static void TabPartner() { DrawToggle(T_PartnerGod); DrawToggle(T_PartnerAmmo); }
static void TabMercs() {
    DrawToggle(T_MercTimer); DrawToggle(T_MercCombo);
    ImGui::TextColored(kDim, "Solo rounds only.");
}
static void TabPoints() {
    ImGui::BeginDisabled(!game::PointsHookOk());
    Slider("Earned points", &cfg.pointsMult, 1, 10, "%.1fx");
    ImGui::EndDisabled();
    Help("Multiplies skill points when the game adds them to your total.");
    static int value; static bool filled; static const char* result = "";
    if (!snap.pointsValid) { filled = false; ImGui::TextColored(kDim, "Load your save to edit skill points."); return; }
    if (!filled) { value = snap.points; filled = true; }
    ImGui::Text("Now: %d", snap.points);
    ImGui::BeginDisabled(guard != game::Guard::Offline);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12); ImGui::InputInt("##pts", &value, 1000, 100000); ImGui::SameLine();
    if (ImGui::Button("Set points")) result = game::SetSkillPoints(value) ? "Skill points set." : "Skill points not changed.";
    ImGui::EndDisabled();
    ImGui::TextDisabled("Saved with your progress. Back up your save first.");
    if (*result) ImGui::TextColored(kDim, "%s", result);
}

static void Row(const char* k, const char* fmt, ...) {
    ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored(kDim, "%s", k); ImGui::TableNextColumn();
    va_list ap; va_start(ap, fmt); ImGui::TextV(fmt, ap); va_end(ap);
}
static void Diagnostics() {
    if (ImGui::BeginTable("diag", 2, ImGuiTableFlags_SizingStretchProp)) {
        Row("Game build", "%s", sig::exactBuild ? "Verified Steam build" : "Unknown build");
        Row("Mode", "%s", snap.player ? game::Mode() == 0 ? "Campaign" : game::Mode() == 1 ? "Mercenaries" : "Other" : "Not in a stage");
        Row("Player", snap.player ? "%s, health %d / %d" : "-", game::CharacterName(snap.player).c_str(), snap.hp, snap.maxHp);
        Row("Partner", snap.partner ? "%s, health %d / %d" : "-", game::CharacterName(snap.partner).c_str(), snap.partnerHp, snap.partnerMaxHp);
        Row("Stamina", snap.player ? "%.0f / %.0f" : "-", snap.stamina, snap.maxStamina);
        Row("Rounds in hand", snap.count >= 0 ? "%d / %d  (item %X)" : "-", snap.count, snap.maxCount, snap.item);
        Row("Enemies", snap.player ? "%d" : "-", snap.enemies);
        Row("Camera FOV", snap.fov > 0 ? "%.1f" : "-", snap.fov);
        Row("Skill points", snap.pointsValid ? "%d" : "-", snap.points);
        if (game::Mode() == 1) Row("Clock / combo", "%.1f s / %d, %.1f s", snap.timer, snap.combo, snap.comboTime);
        Row("Network", snap.netCount >= 0 ? "busy %d, members %d" : "-", snap.netBusy, snap.netCount);
        ImGui::EndTable();
    }
    int good = 0; for (auto& e : sig::table) good += e.addr != 0;
    char h[64]; snprintf(h, sizeof h, "Signatures: %d of %d###sigs", good, (int)sig::Count);
    if (ImGui::TreeNodeEx(h, good == sig::Count ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("sigs", 3, ImGuiTableFlags_SizingStretchProp)) {
            for (auto& e : sig::table) {
                ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(e.name);
                ImGui::TableNextColumn(); ImGui::Text("%08X", (unsigned)e.addr);
                ImGui::TableNextColumn(); ImGui::TextColored(e.addr ? kDim : kAlert, "%s", e.status);
            }
            ImGui::EndTable();
        }
        ImGui::TreePop();
    }
}
static void TabWorld() {
    DrawToggle(T_Freeze); DrawToggle(T_Bars);
    SubSlider("Range", &cfg.barRange, 5, 80, "%.0f m");
    ImGui::Indent(); if (ImGui::Checkbox("Show numbers", &cfg.barNumbers)) ConfigTouch(); ImGui::Unindent();
    DrawToggle(T_Camera);
    ImGui::Indent();
    Slider("Field of view", &cfg.fovAdd, -20, 45, "%+.0f deg"); Slider("Distance", &cfg.camDist, -60, 300, "%+.0f");
    if (ImGui::Button("Reset camera")) { cfg.fovAdd = cfg.camDist = 0; ConfigTouch(); }
    ImGui::Unindent();
}
static void TabSettings() {
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Open / close menu"); ImGui::SameLine(ImGui::GetFontSize() * 15); BindButton("menu", &cfg.menuKey, false);
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Switch character"); ImGui::SameLine(ImGui::GetFontSize() * 15); BindButton("switch", &cfg.switchKey, true);
    if (ImGui::Checkbox("Controller: Back + R3 opens the menu", &cfg.padMenu)) ConfigTouch();
    if (ImGui::Checkbox("Controller: L3 + R3 switches character", &cfg.padSwitch)) ConfigTouch();
    static float scale = 0; if (!scale) scale = cfg.uiScale;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13);
    ImGui::SliderFloat("Menu size", &scale, 0.75f, 2.5f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemDeactivatedAfterEdit()) { cfg.uiScale = scale; ConfigTouch(); }
    Gap();
    for (int i = 0; i < T_COUNT; i++) {
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(toggles[i].label); ImGui::SameLine(ImGui::GetFontSize() * 15);
        BindButton(toggles[i].key, &toggles[i].hotkey, true);
    }
    ImGui::Spacing();
    if (ImGui::Button("Turn everything off")) { for (auto& t : toggles) t.on = false; cfg.pointsMult = 1; ConfigTouch(); }
    ImGui::TextColored(kDim, "Settings save automatically. Log: scripts\\RE6UltimateTrainer.log");
}

static void StatusLine() {
    const char* what = guard == game::Guard::Offline ? "cheats enabled" : "cheats disabled";
    ImGui::TextUnformatted("OFFLINE / SOLO ONLY"); ImGui::SameLine();
    if (guard == game::Guard::Online) ImGui::TextColored(kAlert, "- %s, %s", what, game::GuardReason());
    else ImGui::TextDisabled("- %s, %s", what, game::GuardReason());
    ImGui::Separator();
}

void MenuDraw(bool& open) {
    game::TakeSnapshot(snap);
    PollBinding();
    ImGuiIO& io = ImGui::GetIO();
    const float s = Scale();
    ImGui::GetStyle().FontScaleMain = s;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.04f, io.DisplaySize.y * 0.08f), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(std::min(430 * s, io.DisplaySize.x * 0.95f), std::min(620 * s, io.DisplaySize.y * 0.86f)), ImGuiCond_Appearing);
    if (ImGui::Begin(TRAINER_NAME " " TRAINER_VERSION, &open)) {
        StatusLine();
#ifdef TRAINER_READONLY
        Diagnostics();
#else
        struct { const char* n; void (*f)(); bool open; } groups[] = {{"Character", TabCharacter, true}, {"Player", TabPlayer, true}, {"Partner", TabPartner, false}, {"Enemies & Camera", TabWorld, false},
            {"Mercenaries", TabMercs, false}, {"Skill Points", TabPoints, false}, {"Diagnostics", Diagnostics, false}, {"Settings", TabSettings, false}};
        for (auto& g : groups) if (ImGui::CollapsingHeader(g.n, g.open ? ImGuiTreeNodeFlags_DefaultOpen : 0)) { ImGui::PushID(g.n); ImGui::Indent(6); g.f(); ImGui::Unindent(6); ImGui::Spacing(); ImGui::PopID(); }
#endif
    }
    ImGui::End();
}
