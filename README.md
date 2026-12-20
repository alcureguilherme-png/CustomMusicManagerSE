# Custom Music Manager - Skyrim SE/AE native plugin

A from-scratch 64-bit SKSE plugin that replaces the original 32-bit
`fnCustomMusicManager.dll` of the Oldrim mod "Custom Music Manager" (Nexus LE #103347).
It registers the same four Papyrus native functions the original MCM script
(`fnCustomMusicManagerMCM.pex`) calls:

| Papyrus function (global, on `fnCustomMusicManagerMCM`) | Behaviour |
|---|---|
| `PlayMusic(int index, float volume)` | 0 = `Data\CustomMusic\default`, 1..12 = `type01`..`type12`. Shuffled MP3 playlist, loops forever. Empty/missing folder = silence. |
| `StopMusic()` | Fades out and stops. |
| `SetVolume(float volume)` | 0..1, applies to the current track. |
| `SetFadeout(int seconds)` | Fade length used when switching or stopping. |

Uses Address Library, so it is not tied to one game version (1.6.1170 included).

## Build with GitHub (no local tools)
1. Create a free GitHub repository and upload **all files of this folder**
   (including the hidden `.github` folder) to it.
2. Open the **Actions** tab, pick **Build plugin**, and if it did not start, press **Run workflow**.
3. When it turns green, open the run and download the artifact **fnCustomMusicManager-SE**.
   It contains `SKSE/Plugins/fnCustomMusicManager.dll`.

## Install (Mod Organizer 2)
1. Install the original Custom Music Manager zip as a mod (ESP, `scripts`, `CustomMusic`).
2. Replace its `SKSE/Plugins/fnCustomMusicManager.dll` with the DLL built here.
3. Requirements: SKSE64, Address Library for SKSE Plugins, SkyUI SE.
4. Put your `.mp3` files in `CustomMusic\default` and `CustomMusic\type01..type12`.
5. In Skyrim's audio settings set **Music volume to 0** (the vanilla music engine is not touched).
6. Open MCM -> Custom Music Manager and enable/configure the music types.

Log file: `Documents\My Games\Skyrim Special Edition\SKSE\fnCustomMusicManager.log`
