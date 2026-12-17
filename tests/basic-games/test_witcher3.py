# Tests of The Witcher 3 plugin on Linux: the data directory is the game folder and the
# mod data checker takes the layouts of the Remastered (5.0x) archives (mods/, dlc/ and
# bin/ at the top, lowercase) and fixes the older ones.
from pathlib import Path
from typing import TypeAlias, cast
from unittest.mock import MagicMock

import mobase
from test_detection import _load_basic_games

V = mobase.ModDataChecker.VALID
F = mobase.ModDataChecker.FIXABLE
I = mobase.ModDataChecker.INVALID  # noqa: E741

_MENU = "bin/config/r4game/user_config_matrix/pc"

_tree_values: TypeAlias = list["str | tuple[str, _tree_values]"]


def make_tree(
    values: _tree_values, root: mobase.IFileTree | None = None
) -> mobase.IFileTree:
    if root is None:
        root = cast(mobase.IFileTree, mobase.private.makeTree())  # type: ignore

    for value in values:
        if isinstance(value, str):
            root.addFile(value)
        else:
            sub_tree = root.addDirectory(value[0])
            make_tree(value[1], sub_tree)

    return root


def _checker() -> mobase.ModDataChecker:
    game = _load_basic_games()["Witcher3Game"]
    organizer = MagicMock()
    registered: list[object] = []
    organizer.gameFeatures().registerFeature.side_effect = (
        lambda _game, feature, *_: registered.append(feature) or True
    )
    game.init(organizer)
    checkers = [f for f in registered if isinstance(f, mobase.ModDataChecker)]
    assert len(checkers) == 1
    return checkers[0]


def _files(tree: mobase.IFileTree) -> set[str]:
    return {e.path("/") for e in tree.walk() if e.isFile()}


def _fixed(values: _tree_values) -> set[str]:
    checker = _checker()
    tree = make_tree(values)
    assert checker.dataLooksValid(tree) == F
    return _files(checker.fix(tree))


_MOD = ("modfasttravelpack", [("content", ["en.w3strings", "blob0.bundle"])])
_DLC = ("dlcfasttravelpack", [("content", ["blob0.bundle", "metadata.store"])])


def test_fast_travel_pack_layout_is_valid():  # mod 7202, Remastered 3.0.1
    tree = make_tree(
        [
            (
                "bin",
                [
                    (
                        "config",
                        [
                            (
                                "r4game",
                                [
                                    (
                                        "user_config_matrix",
                                        [("pc", ["FastTravelPack.xml"])],
                                    )
                                ],
                            )
                        ],
                    )
                ],
            ),
            ("dlc", [_DLC]),
            ("mods", [_MOD]),
        ]
    )
    assert _checker().dataLooksValid(tree) == V


def test_only_mods_is_valid():  # mods 12967 and 12959
    assert _checker().dataLooksValid(make_tree([("mods", [_MOD])])) == V


def test_capitalized_folders_are_valid():  # Classic and Next-Gen archives
    tree = make_tree([("Mods", [_MOD]), ("DLC", [_DLC])])
    assert _checker().dataLooksValid(tree) == V


def test_loose_mod_folder_goes_into_mods():
    assert _fixed([_MOD]) == {
        "mods/modfasttravelpack/content/en.w3strings",
        "mods/modfasttravelpack/content/blob0.bundle",
    }


def test_loose_dlc_folder_goes_into_dlc():
    assert _fixed([_DLC, _MOD]) == {
        "dlc/dlcfasttravelpack/content/blob0.bundle",
        "dlc/dlcfasttravelpack/content/metadata.store",
        "mods/modfasttravelpack/content/en.w3strings",
        "mods/modfasttravelpack/content/blob0.bundle",
    }


def test_loose_mod_folder_merges_with_mods():
    other = ("modother", [("content", ["a.bundle"])])
    assert _fixed([("mods", [other]), _MOD]) == {
        "mods/modother/content/a.bundle",
        "mods/modfasttravelpack/content/en.w3strings",
        "mods/modfasttravelpack/content/blob0.bundle",
    }


def test_wrapper_folder_is_unwrapped():
    assert _fixed([("Fast Travel Pack 3.0.1", [("mods", [_MOD]), "readme.txt"])]) == {
        "mods/modfasttravelpack/content/en.w3strings",
        "mods/modfasttravelpack/content/blob0.bundle",
    }


def test_menu_xml_at_the_top_goes_into_the_menu_folder():
    assert _fixed([_MOD, "FastTravelPack.xml"]) == {
        f"{_MENU}/FastTravelPack.xml",
        "mods/modfasttravelpack/content/en.w3strings",
        "mods/modfasttravelpack/content/blob0.bundle",
    }


def test_junk_next_to_the_data_is_removed():
    assert _fixed([("mods", [_MOD]), "readme.md", "preview.png"]) == {
        "mods/modfasttravelpack/content/en.w3strings",
        "mods/modfasttravelpack/content/blob0.bundle",
    }


def test_unknown_layouts_are_invalid():
    checker = _checker()
    assert checker.dataLooksValid(make_tree([("content", ["blob0.bundle"])])) == I
    assert checker.dataLooksValid(make_tree(["readme.txt"])) == I
    assert checker.dataLooksValid(make_tree([("textures", ["a.dds"])])) == I


def test_an_executable_is_invalid():
    tree = make_tree([("mods", [_MOD]), "WitcherScriptMerger.exe"])
    assert _checker().dataLooksValid(tree) == I


def test_the_data_directory_is_the_game_folder(steam):
    game = _load_basic_games()["Witcher3Game"]
    game.detectGame()
    assert game.isInstalled()
    root = steam / "steamapps/common/The Witcher 3"
    assert Path(game.gameDirectory().absolutePath()) == root
    assert Path(game.dataDirectory().absolutePath()) == root
    # Remastered installs ship only the DX12 build
    assert game.binaryName() == "bin/x64_dx12/witcher3.exe"
