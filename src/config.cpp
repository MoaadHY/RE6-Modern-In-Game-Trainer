#include "config.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

Config cfg;
Toggle toggles[T_COUNT] = {
    {"GodMode", "God mode", "Hits do no damage and health stays full. Grabs and scripted deaths can still happen.", false, 0},
    {"InfiniteStamina", "Infinite stamina", "The stamina gauge stays full.", false, 0},
    {"InfiniteAmmo", "Infinite ammo, no reload", "Firing never uses a round.", false, 0},
    {"InfiniteGrenades", "Infinite grenades", "Throwing does not use one up.", false, 0},
    {"InfiniteTablets", "Infinite health tablets", "Taking a tablet does not use it up. You need at least one.", false, 0},
    {"NoRecoil", "No recoil", "Shots do not kick the aim.", false, 0},
    {"NoSway", "No weapon sway", "The aim stays still.", false, 0},
    {"OneHitKill", "One-hit kill", "Any damage kills. Some bosses only die at set points in the fight.", false, 0},
    {"MoveSpeed", "Movement speed", "Your character moves and acts faster or slower.", false, 0},
    {"AimSpeed", "Speed while aiming", "The same, while a weapon is raised.", false, 0},
    {"PartnerGodMode", "Partner god mode", "The computer-controlled partner takes no damage.", false, 0},
    {"PartnerAmmo", "Partner infinite ammo", "The partner's guns and grenades are not used up.", false, 0},
    {"FreezeEnemies", "Freeze enemies", "Enemies stop moving. They can still be hurt and killed.", false, 0},
    {"HealthBars", "Enemy health bars", "Shows a small bar above each enemy, also through walls.", false, 0},
    {"Camera", "Custom camera", "Applies the sliders below to the normal gameplay camera.", false, 0},
    {"FreezeTimer", "Freeze timer", "Mercenaries: the clock does not run down. Turn it off to finish the round.", false, 0},
    {"KeepCombo", "Keep combo", "Mercenaries: a running combo does not time out.", false, 0},
};
static std::wstring g_path;
static ULONGLONG g_dirty;

static std::wstring W(const char* s) { return std::wstring(s, s + strlen(s)); }
static float GetF(const wchar_t* sec, const wchar_t* key, float def, float lo, float hi) {
    wchar_t b[64]; GetPrivateProfileStringW(sec, key, L"", b, 64, g_path.c_str());
    wchar_t* end; double v = wcstod(b, &end);
    if (end == b || !std::isfinite(v)) return def;
    return std::clamp((float)v, lo, hi);
}
static int GetKey(const wchar_t* key, int def, const wchar_t* sec = L"Hotkeys") {
    wchar_t b[32]; GetPrivateProfileStringW(sec, key, L"", b, 32, g_path.c_str());
    if (!b[0]) return def;
    if ((b[0] == L'F' || b[0] == L'f') && b[1] >= L'1' && b[1] <= L'9') {
        int n = _wtoi(b + 1); return n >= 1 && n <= 24 ? VK_F1 + n - 1 : def;
    }
    if (!_wcsicmp(b, L"Insert")) return VK_INSERT;
    if (!_wcsicmp(b, L"Home")) return VK_HOME;
    if (!_wcsicmp(b, L"End")) return VK_END;
    if (!_wcsicmp(b, L"None")) return 0;
    if (!b[1] && iswalpha(b[0])) return towupper(b[0]);
    int n = (int)wcstol(b, nullptr, 0);
    return n >= 0 && n < 256 ? n : def;
}
static void PutS(const wchar_t* sec, const wchar_t* key, const wchar_t* v) { WritePrivateProfileStringW(sec, key, v, g_path.c_str()); }
static void PutF(const wchar_t* sec, const wchar_t* key, float v) { wchar_t b[32]; swprintf(b, 32, L"%.2f", v); PutS(sec, key, b); }
static void PutKey(const wchar_t* key, int vk) {
    wchar_t b[16];
    if (!vk) wcscpy_s(b, L"None");
    else if (vk == VK_INSERT) wcscpy_s(b, L"Insert");
    else if (vk == VK_HOME) wcscpy_s(b, L"Home");
    else if (vk == VK_END) wcscpy_s(b, L"End");
    else if (vk >= VK_F1 && vk <= VK_F24) swprintf(b, 16, L"F%d", vk - VK_F1 + 1);
    else swprintf(b, 16, L"0x%02X", vk);
    PutS(L"Hotkeys", key, b);
}

void ConfigLoad(const std::wstring& path) {
    g_path = path;
#ifdef SWITCH_ONLY
    cfg.menuKey = 0; cfg.padMenu = cfg.startOpen = false;
    cfg.switchKey = GetKey(L"SwitchKey", VK_F5, L"Settings");
    cfg.padSwitch = GetPrivateProfileIntW(L"Settings", L"ControllerSwitch", 1, g_path.c_str()) != 0;
    cfg.showMessage = GetPrivateProfileIntW(L"Settings", L"ShowMessage", 1, g_path.c_str()) != 0;
#else
    cfg.menuKey = GetKey(L"Menu", VK_INSERT);
    if (!cfg.menuKey) cfg.menuKey = VK_INSERT;
    cfg.switchKey = GetKey(L"SwitchCharacter", VK_F5);
    cfg.padSwitch = GetPrivateProfileIntW(L"Menu", L"ControllerSwitch", 1, g_path.c_str()) != 0;
    cfg.barNumbers = GetPrivateProfileIntW(L"Values", L"HealthNumbers", 0, g_path.c_str()) != 0;
    cfg.barRange = GetF(L"Values", L"HealthBarRange", 25, 5, 80);
    cfg.startOpen = GetPrivateProfileIntW(L"Menu", L"StartOpen", 0, g_path.c_str()) != 0;
    cfg.padMenu = GetPrivateProfileIntW(L"Menu", L"ControllerShortcut", 1, g_path.c_str()) != 0;
    cfg.uiScale = GetF(L"Menu", L"Scale", 1.0f, 0.75f, 2.5f);
    cfg.runSpeed = GetF(L"Values", L"RunSpeed", 1.5f, 0.5f, 3.0f);
    cfg.aimSpeed = GetF(L"Values", L"AimSpeed", 1.5f, 0.5f, 3.0f);
    cfg.fovAdd = GetF(L"Values", L"FovAdd", 0, -20, 45);
    cfg.camDist = GetF(L"Values", L"CameraDistance", 0, -60, 300);
    cfg.pointsMult = GetF(L"Values", L"SkillPointMultiplier", 1, 1, 10);
    for (auto& t : toggles) {
        t.on = GetPrivateProfileIntW(L"Toggles", W(t.key).c_str(), 0, g_path.c_str()) != 0;
        t.hotkey = GetKey(W(t.key).c_str(), 0);
    }
#endif
}
void ConfigSave() {
    g_dirty = 0;
#ifndef SWITCH_ONLY                              // the switch's own file is only edited by hand
    PutKey(L"Menu", cfg.menuKey);
    PutF(L"Menu", L"Scale", cfg.uiScale);
    PutS(L"Menu", L"ControllerShortcut", cfg.padMenu ? L"1" : L"0");
    PutF(L"Values", L"RunSpeed", cfg.runSpeed);
    PutF(L"Values", L"AimSpeed", cfg.aimSpeed);
    PutF(L"Values", L"FovAdd", cfg.fovAdd);
    PutF(L"Values", L"CameraDistance", cfg.camDist);
    PutF(L"Values", L"SkillPointMultiplier", cfg.pointsMult);
    PutF(L"Values", L"HealthBarRange", cfg.barRange);
    PutS(L"Values", L"HealthNumbers", cfg.barNumbers ? L"1" : L"0");
    PutS(L"Menu", L"ControllerSwitch", cfg.padSwitch ? L"1" : L"0");
    PutKey(L"SwitchCharacter", cfg.switchKey);
    for (auto& t : toggles) { PutS(L"Toggles", W(t.key).c_str(), t.on ? L"1" : L"0"); PutKey(W(t.key).c_str(), t.hotkey); }
#endif
}
void ConfigTouch() { g_dirty = GetTickCount64(); }
void ConfigTick() { if (g_dirty && GetTickCount64() - g_dirty > 1000) ConfigSave(); }
