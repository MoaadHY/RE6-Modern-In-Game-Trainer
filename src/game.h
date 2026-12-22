#pragma once
#include "common.h"
// Reads and edits of game state.
namespace game {
enum class Guard { Unknown, Offline, Online };
Guard CheckGuard();              // evaluated fresh from the game's own state
bool WritesAllowed();            // true only when CheckGuard() says Offline
const char* GuardReason();

int Mode();                      // -1 unknown, 0 campaign, 1 Mercenaries
uintptr_t LocalPlayer();         // 0 outside a stage
uintptr_t PartnerPlayer();       // the computer-controlled partner, 0 when there is none
bool IsClass(uintptr_t obj, const char* cls);          // walks the game's own class chain
std::string CharacterName(uintptr_t player);

struct Snapshot {
    uintptr_t player, partner; int hp, maxHp, partnerHp, partnerMaxHp;
    int item, count, maxCount; float stamina, maxStamina, fov, timer, comboTime; int combo, enemies;
    bool pointsValid; int points; int netBusy, netCount;
};
void TakeSnapshot(Snapshot& s);

struct Bar { float x, y, width, frac, dist; int hp; };       // x, y: 0-1 of the picture
int EnemyBars(Bar* out, int cap, float maxMetres);

bool SetSkillPoints(int value);
void RequestSwitch();            // carried out by the game thread
bool TakeMessage(char* out, size_t n);                       // result of the last switch, once

void BlockInput(bool on);        // the game's own "enabled" switches for pad, keyboard and mouse; call every frame
bool InstallHooks();
bool HookOk(int toggleId);
bool PointsHookOk();
bool SwitchOk();
}
