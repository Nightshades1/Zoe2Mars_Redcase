# Zoe2Mars_Redcase

Zoe2Mars_Redcase is an attempt to allow researcher to reverse engine the PS2 / PC Mars version while providing an in-game mod panel for the PC version with a bunch of features such as extracting/overriding cygames files, allowing modding to some extent.</br>

Many Assets names were recovered back from their hash due to leftover in the .bin files, especially the short stage name used by the development,Their meaning properly written in the mod panel :)</br></br>
[![Ask DeepWiki](https://deepwiki.com/badge.svg)](https://deepwiki.com/Nightshades1/Zoe2Mars_Redcase) or
Head over the [Redcase Wiki]([https://github.com/Nightshades1/Zoe2Mars_Redcase/wiki/Setting-up-Zoe2-Mars](https://github.com/Nightshades1/Zoe2Mars_Redcase/wiki/Preparing-ZOE2-(Mars-PC-Special-Edition-%E2%80%90-PS2))) for the install instruction/usage.</br>
<img width="90%" height="90%" alt="image" src="https://github.com/user-attachments/assets/74d203c9-8c24-4d0c-a37b-05b409f49707" />
</br>

# Transparency regarding the use of AI
1. Everything that may be done solely through the use of AI regarding docs or for example the code for the looseless loader are purposely placed in a "AI_Generated" folder as to not mix Human+AI work.
2. This is a full R&D project and licensed under `Attribution-NonCommercial-ShareAlike 4.0 International (CC BY-NC-SA 4.0)`

# Known Issues
* Hook may fail at the start of the game due to racing conditions, if the mod panel isn't shown/working when you press INS/INSERT, relaunch the game with the mod launcher, It may be fixed at a later time.
* Due to how the game work, To load a "stage" properly with the correct audio, you must go to the main menu then go in "new game" or "load game" then you can freely load a stage using the mod Panel, A bit like how the "Load Screen" work ... Otherwise the garbage implementation of the PS2 Audio Logic will forcefully refuse to load the soundtrack properly,Alternatively you can intentionally "loose" and reach the gameover screen, selecting continue will reset the audio system and initialize the track of the stage, This issue affect all ZOE2 Version and on any platform. (most likely the crap scripting system .scx that does that).
* Due to how the game work, Sending a `LoadRequest` while a FMV is playing, will freeze the game thread.


### Roadmap (2026)
- [x] Extraction/~~Creation of STAGE.DAT~~ (Partially Deprecated, See Bellow)
- [x] Cygames Packages hook, Extraction/Overrides, Allowing modding.
- [x] In-Game mod panel with a ZOE2 Theme.
- [x] Fix Wwise Audio issue.
- [x] Add Renderdoc injection for the game.
- [x] ~~Patches to play with a decrypted STAGE.DAT~~ (Deprecated in favor of the game file loader replacement).
1. Files for the `PS2 Special Edition - SLES_511.13` and the `PC Mars Demo/Full game` are now directly readt from the `<stage>` folder.
2. PS2 version require a mini `STAGE.DAT` with the soundpaks data,each being aligned without sections nor headers, and each sector offset in a `ps2_sound.cnf` (used in the looseless loader hook), Due to how the game stream the Audio.

### Roadmap (2027)
- [ ] StageDec removal in favor of a full QT Software.
- [ ] Development of a Script Editor with C Style syntax.
- [ ] (PC) Implement a small patch to restore the `DebugPrint` feature for the game, as to restore the ability to output text through the scripting engine granting overview about what's happening in the game, kinda a way to debug our scripts.
- [ ] Document each `"chara"` functions `Parameters/OptionArgs` and `GV_<vars> shared across all stages` for the Script Editor.
</br>
And more to come ¯\(°_o)/¯

# Building the source
Visual Studio 2026 with C++ 20 and cmake, vcpkg manifest will be used to download the dependencies when you build.</br>
Simply open the folder, head to the cmake target and right click on the project then "install" once built everything will be inside the `out/install/<x64 Release|x64 Debug>/`

### Special Thanks
[@Surihix](https://github.com/Surihix) For feedback about the "ZOE2" Theme made for the Mod Panel.</br>
### This project use
[imgui](https://github.com/ocornut/imgui)</br>
[cli11](https://github.com/cliutils/cli11)</br>
[Detours](https://github.com/microsoft/Detours)</br>
[vcpkg](https://github.com/microsoft/vcpkg/)</br>
[wwise](https://www.audiokinetic.com/)
