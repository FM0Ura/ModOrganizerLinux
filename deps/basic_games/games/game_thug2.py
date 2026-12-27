# -*- encoding: utf-8 -*-

from PyQt6.QtCore import QDir, QFileInfo

import mobase

from ..basic_game import BasicGame, replace_variables


class THPS4Game(BasicGame):
    Name = "Tony Hawk's Underground 2 Support Plugin"
    Author = "uwx"
    Version = "1.0.0"

    GameName = "Tony Hawk's Underground 2"
    GameShortName = "thug2"
    GameBinary = "THUG2.exe"
    GameDataPath = "Data"

    def executables(self):
        return [
            mobase.ExecutableInfo(
                "Tony Hawk's Underground 2",
                QFileInfo(self.gameDirectory().absoluteFilePath(self.binaryName())),
            ),
            mobase.ExecutableInfo(
                "Tony Hawk's Underground 2 Launcher",
                QFileInfo(self.gameDirectory().absoluteFilePath("../Launcher.exe")),
            ).withWorkingDirectory(
                QDir(QDir.cleanPath(self.gameDirectory().absoluteFilePath("..")))
            ),
            mobase.ExecutableInfo(
                "Tony Hawk's Underground 2 (ClownJob'd)",
                QFileInfo(self.gameDirectory().absoluteFilePath("THUGTWO.exe")),
            ),
            mobase.ExecutableInfo(
                "THUG Pro Launcher",
                QFileInfo(
                    replace_variables(
                        "%LOCALAPPDATA%/THUG Pro/THUGProLauncher.exe", self
                    )
                ),
            ),
            mobase.ExecutableInfo(
                "THUG Pro",
                QFileInfo(
                    replace_variables("%LOCALAPPDATA%/THUG Pro/THUGPro.exe", self)
                ),
            ),
        ]
