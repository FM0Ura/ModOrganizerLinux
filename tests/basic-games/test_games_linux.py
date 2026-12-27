# Games of basic_games whose folders or DLLs need the Proton prefix on Linux.
import os
from pathlib import Path
from unittest.mock import MagicMock

import mobase
import pytest
from test_detection import _load_basic_games
from test_folders import _user
from test_witcher3 import _files, make_tree


def _game(name: str):
    game = _load_basic_games()[name]
    game.detectGame()
    return game


def _checker(name: str) -> mobase.ModDataChecker:
    game = _game(name)
    organizer = MagicMock()
    registered: list[object] = []
    organizer.gameFeatures().registerFeature.side_effect = lambda _game, feature, *_: (
        registered.append(feature) or True
    )
    game.init(organizer)
    return next(f for f in registered if isinstance(f, mobase.ModDataChecker))


# ---- all games


def test_no_game_has_a_windows_path(steam):
    import basic_games
    from basic_games.basic_game import BasicGame

    (steam / "game/LocalData/id").mkdir(parents=True)  # Master Duel looks there
    for game in basic_games.createPlugins():
        if not isinstance(game, BasicGame):
            continue
        game.setGamePath(str(steam / "game"))
        paths = [game.binaryName(), game.getLauncherName(), *game.iniFiles()]
        paths += [
            d.absolutePath()
            for d in (
                game.dataDirectory(),
                game.documentsDirectory(),
                game.savesDirectory(),
            )
        ]
        assert not [p for p in paths if "\\" in p], game.gameName()


# ---- Oblivion Remastered


def test_oblivion_remastered_saves_in_its_prefix(steam):
    game = _game("OblivionRemasteredGame")
    assert Path(game.savesDirectory().absolutePath()) == (
        _user(steam, "2623190")
        / "Documents/My Games/Oblivion Remastered/Saved/SaveGames"
    )


@pytest.mark.parametrize("ini", ["Oblivion.ini", "Oblivion_default.ini"])
def test_oblivion_remastered_profile_gets_the_ini_of_the_game(steam, tmp_path, ini):
    from PyQt6.QtCore import QDir

    game = _game("OblivionRemasteredGame")
    game._organizer = MagicMock()
    data = Path(game.gameDirectory().absolutePath()) / (
        "OblivionRemastered/Content/Dev/ObvData"
    )
    data.mkdir(parents=True)
    (data / ini).write_text("[General]\n")
    profile = tmp_path / "profile"
    profile.mkdir()
    game.initializeProfile(QDir(str(profile)), mobase.ProfileSetting.CONFIGURATION)
    assert (profile / "Oblivion.ini").read_text() == "[General]\n"


# ---- Subnautica


def test_subnautica_lists_the_saves_of_its_prefix(steam):
    game = _game("SubnauticaGame")
    slot = _user(steam, "264710") / (
        "AppData/LocalLow/Unknown Worlds/Subnautica/Subnautica/SavedGames/slot0000"
    )
    slot.mkdir(parents=True)
    saves = game.listSaves(game.savesDirectory())
    assert [Path(s.getFilepath()) for s in saves] == [slot]


# ---- Microsoft Flight Simulator 2020

_MSFS = "AppData/Roaming/Microsoft Flight Simulator"


def test_msfs_default_packages_folder(steam):
    game = _game("MSFS2020Game")
    folder = _user(steam, "1250410") / _MSFS
    assert Path(game.dataDirectory().absolutePath()) == folder / "Packages/Community"


def test_msfs_packages_folder_of_its_config(steam, tmp_path):
    game = _game("MSFS2020Game")
    user = _user(steam, "1250410")
    config = user / _MSFS / "UserCfg.opt"
    config.parent.mkdir(parents=True)
    drives = steam / "steamapps/compatdata/1250410/pfx/dosdevices"
    drives.mkdir()
    (drives / "c:").symlink_to("../drive_c")
    other = tmp_path / "other disk"
    other.mkdir()
    (drives / "d:").symlink_to(other)

    config.write_text('InstalledPackagesPath = "C:\\users\\steamuser\\Pack"\n')
    assert os.path.realpath(game.dataDirectory().absolutePath()) == str(
        user / "Pack/Community"
    )
    config.write_text('Other 1\nInstalledPackagesPath "D:\\MSFS"\n')
    assert os.path.realpath(game.dataDirectory().absolutePath()) == str(
        other / "MSFS/Community"
    )


# ---- Tony Hawk's Underground 2 (not on Steam)


def test_thug2_has_its_executables(steam):
    import basic_games

    game = next(
        g
        for g in basic_games.createPlugins()
        if g.gameName() == "Tony Hawk's Underground 2"
    )
    game.setGamePath(str(steam))
    assert [e.title() for e in game.executables()][:3] == [
        "Tony Hawk's Underground 2",
        "Tony Hawk's Underground 2 Launcher",
        "Tony Hawk's Underground 2 (ClownJob'd)",
    ]


# ---- proxy DLLs


@pytest.mark.parametrize(
    "name, dll",
    [("NierAutomataGame", "dinput8.dll"), ("StellarBladeGame", "dwmapi.dll")],
)
def test_proxy_dll_is_a_forced_library(steam, name, dll):
    loads = _game(name).executableForcedLoads()
    assert [(load.library(), load.enabled()) for load in loads] == [(dll, True)]


# ---- NieR:Automata


def test_nier_layouts():
    checker = _checker("NierAutomataGame")
    look = checker.dataLooksValid
    assert look(make_tree([("data", [("pl", ["pl0000.dat"])])])) == (
        mobase.ModDataChecker.VALID
    )
    assert look(make_tree(["dinput8.dll", "FAR.ini", "readme.txt"])) == (
        mobase.ModDataChecker.VALID
    )
    assert look(make_tree(["readme.txt"])) == mobase.ModDataChecker.INVALID
    assert look(make_tree(["setup.exe"])) == mobase.ModDataChecker.INVALID
    assert look(make_tree([("Option A", ["pl0000.dat"])])) == (
        mobase.ModDataChecker.INVALID
    )


def test_nier_folders_and_files_of_data_are_moved_there():
    checker = _checker("NierAutomataGame")
    tree = make_tree(
        [("PL", ["pl0000.dat", "pl0000.dtt"]), "wp0300.dat", "um5a00.dtt", "readme.md"]
    )
    assert checker.dataLooksValid(tree) == mobase.ModDataChecker.FIXABLE
    assert {f.casefold() for f in _files(checker.fix(tree))} == {
        "data/pl/pl0000.dat",
        "data/pl/pl0000.dtt",
        "data/wp/wp0300.dat",
        "data/um/um5a00.dtt",
        "readme.md",
    }


# ---- The Witcher 3


def test_witcher3_settings_of_the_remastered(steam):
    game = _game("Witcher3Game")
    assert game.iniFiles() == [
        "user.settings",
        "input.settings",
        "dx12user.settings",
        "mods.settings",
    ]


def test_witcher3_without_dx12(steam):
    game = _game("Witcher3Game")
    root = Path(game.gameDirectory().absolutePath())
    (root / "bin/x64").mkdir()
    (root / "bin/x64_dx12/witcher3.exe").rename(root / "bin/x64/witcher3.exe")
    assert "dx12user.settings" not in game.iniFiles()


def test_witcher3_scripts_of_windows_are_dropped():
    checker = _checker("Witcher3Game")
    tree = make_tree([("mods", [("modA", ["x.bundle"])]), "Patch.bat", "patch.PS1"])
    assert checker.dataLooksValid(tree) == mobase.ModDataChecker.FIXABLE
    assert _files(checker.fix(tree)) == {"mods/modA/x.bundle"}
