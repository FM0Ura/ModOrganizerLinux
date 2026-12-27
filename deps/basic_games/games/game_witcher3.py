from pathlib import Path
from typing import List

from PyQt6.QtCore import QDir

import mobase

from ..basic_features import BasicGameSaveGameInfo
from ..basic_features.basic_save_game_info import BasicGameSaveGame
from ..basic_game import BasicGame

# Top folders of a mod archive extracted in the game folder (compared with casefold())
_TOP_FOLDERS = ("mods", "dlc", "bin")
_MENU = "bin/config/r4game/user_config_matrix/pc"
_JUNK_EXTENSIONS = (".txt", ".md", ".pdf", ".png", ".jpg", ".jpeg", ".webp", ".url")
# Patch scripts for Windows that some archives carry
_SCRIPT_EXTENSIONS = (".bat", ".cmd", ".ps1")


class Witcher3SaveGame(BasicGameSaveGame):
    def allFiles(self):
        return [self._filepath.name, self._filepath.name.replace(".sav", ".png")]


class Witcher3ModDataChecker(mobase.ModDataChecker):
    """
    Checks and fixes the layout of a mod archive against the game folder (the data
    directory). Remastered (5.0x) archives are extracted in the game folder, with
    mods/, dlc/ and bin/ at the top (lowercase); older archives may have the mod* and
    dlc* folders at the top, a menu .xml at the top or a wrapper folder.
    """

    @staticmethod
    def _is_junk(entry: mobase.FileTreeEntry) -> bool:
        return entry.isFile() and entry.name().casefold().endswith(
            _JUNK_EXTENSIONS + _SCRIPT_EXTENSIONS
        )

    @staticmethod
    def _destination(entry: mobase.FileTreeEntry) -> str | None:
        """The folder the entry has to be moved into; None if it is not recognized or
        already in place."""
        name = entry.name().casefold()
        if entry.isFile():
            return _MENU if name.endswith(".xml") else None
        if name in _TOP_FOLDERS:
            return None
        if name.startswith("mod"):
            return "mods"
        if name.startswith("dlc"):
            return "dlc"
        return None

    def _is_recognized(self, entry: mobase.FileTreeEntry) -> bool:
        return self._destination(entry) is not None or (
            entry.isDir() and entry.name().casefold() in _TOP_FOLDERS
        )

    def _wrapper(self, level: mobase.IFileTree) -> mobase.IFileTree | None:
        """The only folder of the level (ignoring junk) if it is not recognized."""
        entries = [e for e in level if not self._is_junk(e)]
        if len(entries) == 1 and isinstance(entries[0], mobase.IFileTree):
            if not self._is_recognized(entries[0]):
                return entries[0]
        return None

    def _levels(self, tree: mobase.IFileTree) -> list[mobase.IFileTree]:
        levels = [tree]
        while (wrapper := self._wrapper(levels[-1])) is not None:
            levels.append(wrapper)
        return levels

    def dataLooksValid(
        self, filetree: mobase.IFileTree
    ) -> mobase.ModDataChecker.CheckReturn:
        levels = self._levels(filetree)
        for level in levels:
            for entry in level:
                if entry.isFile() and entry.name().casefold().endswith(".exe"):
                    return mobase.ModDataChecker.INVALID
        if not any(self._is_recognized(e) for e in levels[-1]):
            return mobase.ModDataChecker.INVALID
        if len(levels) == 1 and all(
            e.isDir() and e.name().casefold() in _TOP_FOLDERS for e in filetree
        ):
            return mobase.ModDataChecker.VALID
        return mobase.ModDataChecker.FIXABLE

    def fix(self, filetree: mobase.IFileTree) -> mobase.IFileTree:
        levels = self._levels(filetree)
        for level in levels:
            for entry in [e for e in level if self._is_junk(e)]:
                level.remove(entry)
        if len(levels) > 1:
            # rename the wrapper first: a child with the same name would be merged
            # into it and be deleted with it
            filetree.move(levels[1], "__unwrap__")
            for entry in list(levels[-1]):
                filetree.move(entry, "/", mobase.IFileTree.InsertPolicy.MERGE)
            filetree.remove(levels[1])
        for entry in list(filetree):
            destination = self._destination(entry)
            if destination is not None:
                filetree.move(
                    entry,
                    f"{destination}/{entry.name()}",
                    mobase.IFileTree.InsertPolicy.MERGE,
                )
        return filetree


class Witcher3Game(BasicGame):
    Name = "Witcher 3 Support Plugin"
    Author = "Holt59"
    Version = "1.1.0"

    GameName = "The Witcher 3: Wild Hunt"
    GameShortName = "witcher3"
    GaneNexusHame = "witcher3"
    GameNexusId = 952
    GameSteamId = [499450, 292030]
    GameGogId = [1640424747, 1495134320, 1207664663, 1207664643]
    GameBinary = "bin/x64/witcher3.exe"
    # Next-gen installs may ship only the DX12 build (no bin/x64).
    _DX12_BINARY = "bin/x64_dx12/witcher3.exe"
    # the game folder (upstream: Mods), as mod archives carry mods/, dlc/ and bin/ at
    # the top (Witcher3ModDataChecker)
    GameDataPath = "%GAME_PATH%"
    GameSaveExtension = "sav"
    GameDocumentsDirectory = "%DOCUMENTS%/The Witcher 3"
    GameSavesDirectory = "%GAME_DOCUMENTS%/gamesaves"
    GameSupportURL = (
        r"https://github.com/ModOrganizer2/modorganizer-basic_games/wiki/"
        "Game:-The-Witcher-3"
    )

    def init(self, organizer: mobase.IOrganizer):
        super().init(organizer)
        self._register_feature(BasicGameSaveGameInfo(lambda s: s.with_suffix(".png")))
        self._register_feature(Witcher3ModDataChecker())
        return True

    def binaryName(self) -> str:
        game_dir = self.gameDirectory()
        if not game_dir.exists(self.GameBinary) and game_dir.exists(self._DX12_BINARY):
            return self._DX12_BINARY
        return super().binaryName()

    def looksValid(self, directory: QDir):
        return directory.exists(self.GameBinary) or directory.exists(self._DX12_BINARY)

    def iniFiles(self):
        files = ["user.settings", "input.settings"]
        if self.gameDirectory().exists(self._DX12_BINARY):
            files.append("dx12user.settings")
        # Priority and state of the mods
        return [*files, "mods.settings"]

    def listSaves(self, folder: QDir) -> List[mobase.ISaveGame]:
        ext = self._mappings.savegameExtension.get()
        return [
            Witcher3SaveGame(path)
            for path in Path(folder.absolutePath()).glob(f"*.{ext}")
        ]
