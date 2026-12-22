# RE6 Character Switch

Swap places with your partner at any time in **Resident Evil 6** (Steam). Press **F5**, or both sticks (**L3 + R3**) on a controller.

> **OFFLINE / SOLO ONLY.** Do not use this online. The mod blocks itself when it detects an online or split-screen session, but that is a safety net, not a promise. Remove it before you play online. You use it at your own risk.

**Want cheats too?** RE6 Ultimate Trainer already includes this switch. You need only one of the two. If both are installed, this one stays off.

## What it does
- Swaps you with your partner on the spot, for example Leon and Helena. You take over their body, weapons, camera and on-screen display, and the computer takes over your old character.
- Press again to go back. There is no limit.
- Works in the campaign, with the partner who is with you.
- No cheats and no menu. It does not make anyone stronger.

## Install
1. Open your game folder, the one with `BH6.exe`. In Steam: right-click the game > Manage > Browse local files.
2. Get [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases), the **32-bit** version (`Ultimate-ASI-Loader.zip`, not the x64 one). Put its `dinput8.dll` in the game folder. If a `dinput8.dll` is already there, it belongs to another mod: do not overwrite it. It may already be an ASI loader, so try step 3 first.
3. Extract this mod's zip into the game folder. You should now have `scripts\RE6CharacterSwitch.asi`.
4. Start a campaign chapter and press **F5** once you and your partner can move.

## Settings
Open `scripts\RE6CharacterSwitch.ini` in Notepad. You can change the key, turn the controller shortcut off, and hide the "Playing as ..." message. Restart the game afterwards.

## Good to know
- You cannot switch during cutscenes and other scripted scenes, while either of you is down, or when your partner is not there. The mod then tells you why.
- The controller shortcut needs an Xbox-type controller. A PlayStation controller works through a tool such as DS4Windows.

## Troubleshooting
- **The right stick does not move the camera or aim left and right:** turn off Steam Input for this game. In Steam: right-click Resident Evil 6 > Properties > Controller > Disable Steam Input. This happens without the mod too.
- **Nothing happens when you press F5:** check that the ASI loader is the 32-bit version and that `scripts\RE6CharacterSwitch.log` was created. If there is no log, the loader is not working.
- **"Character switch is not available":** your game version is different from the one this was made for.

## Uninstall
Delete the files that start with `RE6CharacterSwitch` from the `scripts` folder. Delete `dinput8.dll` too if no other mod needs it. The game's own files are never changed.

## Reporting bugs
Say what you were doing and in which chapter, and attach `scripts\RE6CharacterSwitch.log`. It does not contain your user name, Steam ID or folders.

## Licence and credits
Released under the [MIT License](LICENSE). Uses [Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut and [MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu. Their licences are in the `vendor` folder.

Fan-made. Not affiliated with or endorsed by Capcom. Resident Evil is a trademark of Capcom.
