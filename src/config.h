#pragma once
#include "common.h"
struct Toggle { const char* key; const char* label; const char* help; bool on; int hotkey; };
enum ToggleId {
    T_God, T_Stamina, T_Ammo, T_Grenades, T_Tablets, T_NoRecoil, T_NoSway, T_OneHit, T_Speed, T_AimSpeed,
    T_PartnerGod, T_PartnerAmmo, T_Freeze, T_Bars, T_Camera, T_MercTimer, T_MercCombo, T_COUNT
};
struct Config {
    int menuKey = VK_INSERT, switchKey = VK_F5;
    bool startOpen = false;
    bool showMessage = true;                      // "Playing as ..." after a switch
    bool padMenu = true, padSwitch = true;        // Back + R3 opens the menu, L3 + R3 switches character
    float uiScale = 1.0f;
    float runSpeed = 1.5f, aimSpeed = 1.5f;       // 0.5 - 3.0
    float fovAdd = 0.0f, camDist = 0.0f;          // degrees, game units (cm)
    float pointsMult = 1.0f;                      // 1 - 10
    float barRange = 25.0f; bool barNumbers = false;   // metres
};
extern Config cfg;
extern Toggle toggles[T_COUNT];
void ConfigLoad(const std::wstring& path);
void ConfigSave();
void ConfigTouch();   // marks dirty
void ConfigTick();    // saves about a second after the last change
