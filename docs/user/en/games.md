# Games and tools that work

[Português](../pt-BR/games.md) · **English** · Previous: [Updating](updating.md) · Next: [Modlists](modlists.md)

## Working games

| Game | Status |
|------|--------|
| Skyrim Special Edition (Steam + Proton) | Working: mods through the virtual file system, SKSE, LOOT and SSEEdit, checked in the manual tests on Bazzite. |
| Cyberpunk 2077 (Steam + Proton) | Working: mods through the virtual file system, checked manually on Bazzite. CET and RED4ext load on their own (see [Proxy DLLs](#proxy-dlls-wine-dll-overrides)). |
| NieR:Automata (Steam + Proton) | Working: mods through the virtual file system, checked manually on Bazzite. Every mod goes through the manual installer (the plugin, as upstream, does not recognize mod layouts). |
| Stellar Blade (Steam + Proton) | Implemented, manual test pending: a `basic_games` plugin of our own that sorts `.pak` and UE4SS mods on install and generates the UE4SS `mods.txt`. UE4SS loads on its own (see [Stellar Blade](#stellar-blade)). |
| The Witcher 3: Wild Hunt — Remastered (Steam + Proton) | Works: mods through the virtual file system, checked by hand on Bazzite with 4 Remastered mods (`mods/` only, `mods/` + `dlc/` + `bin/config`, FOMOD and a script). The data folder is the game root and the installer recognizes the Remastered layout (see [The Witcher 3](#the-witcher-3)). |

Every other game is only detected (the Bethesda plugins and the about 75 games of
`basic_games`) and has **not** been validated yet. Baldur's Gate 3 has been tried and has
known gaps (see [Troubleshooting](troubleshooting.md#baldurs-gate-3)).

## Tools

Install the tool as a mod (from the downloaded archive, in Mod Organizer) and set up the
executable from the `.exe` **inside the mod's folder** (executables button, binary in
`mods/<mod>/...`). As on Windows, Mod Organizer runs a program from inside `mods/` from
the matching place in the virtual `Data` folder (`mods/Nemesis/Nemesis_Engine/x.exe`
runs as `<game>/Data/Nemesis_Engine/x.exe`), so tools that must be in `Data`, like Nemesis,
work. This holds only for runs with the virtual file system (the default of **Run**), and
the mod must be active in the profile; if it is disabled the program runs from the mod
folder (a warning in the log).

- **Nemesis and BodySlide:** no arguments. What they generate goes to `overwrite` (move it
  to a mod afterwards, as on Windows).
- **Pandora:** use the Nexus build (on GitHub, the `..._win-x64_net.zip`), which ships .NET;
  the zip that depends on an installed .NET does not open in a prefix without .NET 10. In
  5.0.0-beta Pandora itself ignores the `-o` argument: the output goes to `overwrite`.
- **xEdit for other games** (FO4Edit, TES5Edit, FNVEdit...): the executable runs in the
  prefix of the instance's game (or the one in the executable's "Steam AppID" field). The
  game must have run once from Steam, so that the prefix exists and the `Installed Path`
  registry entry, where xEdit looks for the game, is written.

## Python plugins

Mod Organizer uses the Python 3.14 and PyQt6 **inside the AppImage**; nothing to install,
and it never reads your system Python, `PYTHONPATH` or `~/.local` packages. Bundled
Python plugins: DDS preview, format 43 checker, script extender plugin checker, Configurator
(INIs), BAIN installer with wizard, FNIS and `basic_games`.

`basic_games` brings community support for about 75 non-Bethesda game modules. On Linux it
sees only **Steam** games: Mod Organizer finds the installed game by app ID in the Steam
libraries of the user; GOG, Epic, EA and Origin are not detected (logged once). The game's
documents, settings and saves live in its Proton prefix
(`<library>/steamapps/compatdata/<app ID>/pfx/drive_c/users/steamuser/...`), so **run the
game once from Steam** before creating the instance; without a prefix Mod Organizer uses the
XDG folders and says so in the log. Of the `basic_games` games, Cyberpunk 2077 and
NieR:Automata are validated (see the table above); Baldur's Gate 3 was tried and has known
gaps, and the rest are detected but untested. `basic_games` needs no new package. If you
installed `dotnet-runtime-8.0` to try LSLib, you can remove it: in the box (Fedora),
`sudo dnf remove dotnet-runtime-8.0`; on a Bazzite host, where it is layered with
rpm-ostree, `rpm-ostree uninstall dotnet-runtime-8.0`, then reboot.

### Proxy DLLs (Wine DLL overrides)

Some mods load through a "proxy" DLL next to the game, and Wine prefers its own DLL of that
name unless told otherwise. Mod Organizer tells it for the DLLs the game plugin knows, with
`WINEDLLOVERRIDES`, when you start the game: CET and RED4ext in Cyberpunk 2077
(`version.dll`, `winmm.dll`), FAR in NieR:Automata (`dinput8.dll`), UE4SS in Stellar Blade
(`dwmapi.dll`), BepInEx in Subnautica, Valheim and Silksong (`winhttp.dll`), and in
Baldur's Gate 3 the DLLs in the `bin` folder of the active mods (the plugin's
`force_load_dlls` option), such as the Script Extender's `DWrite.dll`.

For another DLL, open **Tools, Modify Executables...**, select the game executable and do
one of these:

- turn on **Force load libraries**, choose **Configure Libraries** and add the name of the
  DLL (`dinput8.dll`, without a folder);
- in the **Proton** group, on the **Environment** line, write `WINEDLLOVERRIDES=<dll>=n,b`
  (without `.dll`; several DLLs separated by commas). What you write there wins over the
  automatic value for the same DLL.

Steam launch options do not apply, since Mod Organizer starts the game through Proton.

### Stellar Blade

A plugin of our own (`deps/basic_games/games/game_stellarblade.py`, not from upstream;
Steam app ID 3489700). The data folder is the **game root**, and the installer sorts mods
into four places:

- loose `.pak`/`.ucas`/`.utoc` files go to `SB/Content/Paks/~mods`;
- UE4SS mods (a folder with `Scripts/main.lua`, `dlls/main.dll` or `enabled.txt`) go to
  `SB/Binaries/Win64/ue4ss/Mods/<mod>`;
- UE4SS itself: `dwmapi.dll` to `SB/Binaries/Win64` and `UE4SS.dll` to
  `SB/Binaries/Win64/ue4ss` (`UE4SS-settings.ini` goes beside `UE4SS.dll`, loose or inside
  `ue4ss/`);
- what already has a path (`SB/...`, `Content/Paks/...`, `LogicMods/...`, `ue4ss/Mods/...`)
  only gets the missing prefix.

Readmes, images and `manifest.json` are dropped. An archive with nothing recognizable (or
with an `.exe` at its root) opens the manual installer; unrecognized files next to
recognized ones stay where they came (game root) and show in the mod's Filetree tab. **A
`LogicMods` mod packed without its `LogicMods` folder lands in `~mods`** (a lone `.pak`
cannot be told apart from a regular one): move it to `SB/Content/Paks/LogicMods` in Mod
Organizer.

Before each run the plugin generates `mods.txt` and `mods.json` in the profile (the UE4SS
default mods, one `<folder> : 1` line for each `ue4ss/Mods` folder of the active mods, and
`Keybinds` last) and maps them to `SB/Binaries/Win64/ue4ss/Mods/`; a `mods.txt` shipped
inside a mod **does not apply**. Saves (`AppData/Local/SB/Saved/SaveGames`, in the prefix)
are listed but are not per profile. The profile's `.ini` files (`Engine.ini`, `Game.ini`,
`Input.ini`, `GameUserSettings.ini`) are mapped to `AppData/Local/SB/Saved/Config/WindowsNoEditor`
only when the profile uses **Use profile-specific Game INI Files** (in **Configure
Profiles**). UE4SS uses a proxy DLL (`dwmapi.dll`), which Mod
Organizer has Wine load when the game starts.

### The Witcher 3

The `basic_games` plugin with a change of ours (Steam app IDs 292030 and 499450). The data
folder is the **game root**, not upstream's `Mods`, because Remastered (patch 5.0x) mods
are meant to be extracted in the game root, with `mods/`, `dlc/` and `bin/` at the top. The
installer takes that layout as it is and fixes the older ones:

- loose `mod*` folders go to `mods/`, loose `dlc*` folders to `dlc/`;
- a loose menu `.xml` goes to `bin/config/r4game/user_config_matrix/pc`;
- a folder that wraps everything is unwrapped, and readmes and images are dropped.

An archive with nothing recognizable, or with an `.exe`, opens the manual installer. A
Remastered install ships only the DX12 executable (`bin/x64_dx12/witcher3.exe`), which the
plugin uses when there is no `bin/x64`. The plugin does **not** write `mods.settings` (mod
priority and activation in 5.02): the order is the game's own. With **Use profile-specific
Game INI Files**, each profile keeps its own `mods.settings`, `user.settings`,
`dx12user.settings` and `input.settings`. On the Remastered, use only mods with the Nexus
"Remastered Compatible" tag.

#### Script Merger

[Script Merger - Remastered](https://www.nexusmods.com/witcher3/mods/13076) (checked with
3.2.1) runs through Mod Organizer and merges the scripts of the active mods. It needs the
.NET 8 Desktop Runtime in the game's prefix: `protontricks 292030 dotnetdesktop8`. To keep
the merge in a mod instead of Overwrite, choose that mod in the executable's settings.

When it opens with `System.ArgumentException: Parameter is not valid` in
`StyledTreeView.RefreshItemMetrics`, the prefix has no font called **Segoe UI**. Proton
answers with Times New Roman, so Script Merger creates the font again and disposes of the
one still in use. Put a font with the family name `Segoe UI` in the prefix's
`drive_c/windows/Fonts`, then open Script Merger again:

- `segoeui.ttf` from a Windows you have a license for; or
- [Selawik](https://github.com/microsoft/Selawik), Microsoft's free font with the same
  metrics, with the family renamed to `Segoe UI` in a font editor or with fontTools.
  Under its own name it does not help.

## Creating BSA/BA2 archives

**Tools, BSA Packer** packs the loose files of a mod into a `.bsa` (Morrowind, Oblivion,
Fallout 3, Fallout: New Vegas, Skyrim, Enderal, Skyrim SE and Enderal SE) or `.ba2`
(Fallout 4 and Starfield, with textures in a separate `... - Textures.ba2`) in the mod's
folder. For the other games (the VR editions, the `basic_games` games) the tool writes no
archive and no plugin, but with `hide_loose_assets` on, upstream still hides the folders.
In **Settings, Plugins, BSA Packer**:

- `create_plugins` creates the empty plugin (`.esp`/`.esl`) that makes the game load the
  archive (none for Morrowind: upstream creates no plugin for it);
- `hide_loose_assets` hides the loose files (the folders become `....mohidden`);
- `blacklisted_files` should list the extensions to leave out, but with the default value it
  is not applied (an upstream defect on every platform: `ArchiveBuilderHelper.cpp` splits the
  list on spaces while the default and the description use `;`), so those files also go into
  the archive (and, with `hide_loose_assets`, still come back loose to their place);
- `compress_archives` compresses.

It is upstream's `bsapacker` plugin: on Linux the archive is written by `libbsarchpp` (on
Windows by `libbsarch`, which exists only there). The format is the same, but LZ4 archives
(Skyrim SE, Enderal SE and Starfield textures; Starfield's main archives use zlib) are not
byte-identical to xEdit's. In a `.bsa`, names are written in lower case, as the game looks
them up; outside Morrowind a file without an extension (for example `docs/LICENSE`) is
left out, and of two files whose names differ only in case only the first goes in (both
cases with a warning in the log). The validation target is Skyrim SE (manual test
pending); the other games are supported, not validated (automated tests only). A single
file above 4 GiB is not created (the reason goes to the log:
`failed to write archive <path>: <message>`).

Next: [Modlists](modlists.md).
