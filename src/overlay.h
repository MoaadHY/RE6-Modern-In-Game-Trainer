#pragma once
#include <cstdint>
bool OverlayInstall();   // hooks Direct3D 9 and input; call once from the init thread
void OverlaySetOpen(bool open);
// What the game was last given for the right stick (-32768..32767), and where controllers were seen.
struct PadView { volatile int rx, ry; volatile unsigned xinputSlots, dinputPads; };
extern PadView g_padView;
bool OverlayHookPad(uintptr_t module);   // controller filter for a delay-loaded XInput
