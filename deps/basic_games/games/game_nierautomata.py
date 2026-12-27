import sys

import mobase

from ..basic_features import BasicModDataChecker, GlobPatterns
from ..basic_game import BasicGame

# Folders of data/ named after the prefix of their files (pl/pl0000.dat)
_MODEL_FOLDERS = ("ba", "bg", "bh", "em", "et", "it", "pl", "um", "wp")
# Other folders of data/ that mods replace
_DATA_FOLDERS = (
    *("core", "effect", "event", "font", "misctex", "movie", "novel", "quest"),
    *("shader", "sound", "subtitle", "txtmess", "ui", "ph[0-9f]", "st[0-9]", "wd[0-9]"),
)
_ID = "[0-9a-f]" * 4


class NierAutomataModDataChecker(BasicModDataChecker):
    """
    The data directory is the game folder: mods have a data/ folder, DLLs and their
    settings next to the game, or only what goes inside data/.
    """

    def __init__(self):
        super().__init__(
            GlobPatterns(
                ignore=["*.txt", "*.md", "*.pdf", "*.png", "*.jpg", "*.jpeg", "*.url"],
                valid=["data", "mods", "reshade-shaders", "*.dll", "*.ini"],
                move={
                    **{f: "data/" for f in (*_MODEL_FOLDERS, *_DATA_FOLDERS)},
                    **{f"{f}{_ID}.d[at]t": f"data/{f}/" for f in _MODEL_FOLDERS},
                },
            )
        )


class NierAutomataGame(BasicGame):
    Name = "NieR:Automata Support Plugin"
    Author = "Luca/EzioTheDeadPoet"
    Version = "1.1.0"

    GameName = "NieR:Automata"
    GameShortName = "nierautomata"
    GameNexusName = "nierautomata"
    GameSteamId = 524220
    GameBinary = "NieRAutomata.exe"
    GameDataPath = ""

    def init(self, organizer: mobase.IOrganizer) -> bool:
        super().init(organizer)
        self._register_feature(NierAutomataModDataChecker())
        return True

    def executableForcedLoads(self) -> list[mobase.ExecutableForcedLoadSetting]:
        if sys.platform == "win32":
            return []
        # Linux: the DLL of FAR, which Wine only loads when told to
        return [
            mobase.ExecutableForcedLoadSetting(
                self.binaryName(), "dinput8.dll"
            ).withEnabled(True)
        ]
