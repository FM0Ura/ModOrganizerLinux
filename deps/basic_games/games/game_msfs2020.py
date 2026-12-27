import os
import re
import sys

from PyQt6.QtCore import QDir

from ..basic_game import BasicGame, replace_variables


class MSFS2020Game(BasicGame):
    Name = "Microsoft Flight Simulator 2020 Support Plugin"
    Author = "Deorder"
    Version = "0.0.1"

    GameName = "Microsoft Flight Simulator 2020"
    GameShortName = "msfs2020"
    GameBinary = r"FlightSimulator.exe"
    GameSteamId = [1250410]
    GameSupportURL = (
        r"https://github.com/ModOrganizer2/modorganizer-basic_games/wiki/"
        "Game:-Microsoft-Flight-Simulator-(2020)"
    )

    def dataDirectory(self) -> QDir:
        # Find and use package path specified in Asobo engine options
        AppDataPath = replace_variables("%APPDATA%/Microsoft Flight Simulator", self)
        UserCfgPath = os.path.join(AppDataPath, "UserCfg.opt")
        InstalledPackagesPathPattern = re.compile(
            r'InstalledPackagesPath\s*=?\s*"(.*)"', re.IGNORECASE
        )
        try:
            with open(UserCfgPath, encoding="utf-8", errors="replace") as f:
                for line in f:
                    if match := InstalledPackagesPathPattern.search(line):
                        return QDir(os.path.join(self._local(match[1]), "Community"))
        except OSError:
            # The game has not been run yet
            pass
        return QDir(os.path.join(AppDataPath, "Packages", "Community"))

    def _local(self, path: str) -> str:
        if sys.platform == "win32":
            return path
        from .. import proton_utils

        return proton_utils.linux_path(
            path, proton_utils.steam_ids(self), self.gameName()
        )
