#include "../src/linux/protonlauncher_linux.h"

#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTemporaryDir>

namespace
{
void write(const QString& path, const QByteArray& content)
{
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile f(path);
  ASSERT_TRUE(f.open(QIODevice::WriteOnly));
  f.write(content);
}

QString canonical(const QString& path)
{
  return QFileInfo(path).canonicalFilePath();
}

class ProtonLauncher : public ::testing::Test
{
protected:
  void SetUp() override
  {
    m_oldHome   = qgetenv("HOME");
    m_oldBridge = qgetenv("MO2_VFS_BRIDGE");
    qputenv("MO2_VFS_BRIDGE", "direct");
    qputenv("HOME", QFile::encodeName(m_tmp.path()));
    // the .NET variables of whoever runs the tests must not leak into them
    const auto host = QProcessEnvironment::systemEnvironment();
    for (const auto& name : host.keys()) {
      if (name.startsWith("DOTNET_ROOT")) {
        m_oldDotnet.append({name.toLocal8Bit(), host.value(name).toLocal8Bit()});
        qunsetenv(name.toLocal8Bit().constData());
      }
    }
    m_steam = m_tmp.path() + "/.local/share/Steam";
    m_game  = m_steam + "/steamapps/common/Skyrim Special Edition";
    write(m_steam + "/steamapps/appmanifest_489830.acf",
          "\"AppState\" { \"installdir\" \"Skyrim Special Edition\" }");
    write(m_game + "/SkyrimSE.exe", "MZ");
    write(m_game + "/tools/run me.bat", "@echo off");
    QDir().mkpath(m_steam + "/steamapps/compatdata/489830/pfx");
    write(m_steam + "/steamapps/compatdata/489830/version", "11.0-100");
    write(m_steam + "/steamapps/common/Proton - Experimental/proton",
          "CURRENT_PREFIX_VERSION=\"11.0-100\"");
    write(m_steam + "/compatibilitytools.d/GE-Proton11-7/proton", "x");
    write(m_steam + "/compatibilitytools.d/GE-Proton11-7/compatibilitytool.vdf",
          "\"compatibilitytools\" { \"compat_tools\" { \"GE-Proton11-7\" { "
          "\"install_path\" \".\" \"display_name\" \"GE-Proton11-7\" } } }");
  }

  void TearDown() override
  {
    qputenv("HOME", m_oldHome);
    qputenv("MO2_VFS_BRIDGE", m_oldBridge);
    qunsetenv("DOTNET_ROOT");
    qunsetenv("DOTNET_ROOT_X64");
    for (const auto& [name, value] : m_oldDotnet) {
      qputenv(name.constData(), value);
    }
  }

  proton::LaunchParameters exe(const QString& rel, const QString& args = {})
  {
    proton::LaunchParameters p;
    p.binary         = QFileInfo(m_game + "/" + rel);
    p.arguments      = args;
    p.gameSteamAppId = "489830";
    return p;
  }

  QTemporaryDir m_tmp;
  QByteArray m_oldHome, m_oldBridge;
  QList<std::pair<QByteArray, QByteArray>> m_oldDotnet;
  QString m_steam, m_game;
};
}  // namespace

TEST_F(ProtonLauncher, WindowsExeArgv)
{
  const auto r = proton::makeLaunch(exe("SkyrimSE.exe"));
  EXPECT_EQ(r.argv, (QStringList{"umu-run", m_game + "/SkyrimSE.exe"}));
  EXPECT_EQ(r.workingDirectory, m_game);
  EXPECT_EQ(r.winePrefix, m_steam + "/steamapps/compatdata/489830");
  EXPECT_EQ(
      r.environment,
      (QStringList{"WINEPREFIX=" + m_steam + "/steamapps/compatdata/489830",
                   "GAMEID=umu-489830", "STORE=steam", "SteamAppId=489830",
                   "SteamGameId=489830",
                   "PROTONPATH=" + m_steam + "/steamapps/common/Proton - Experimental",
                   "STEAM_COMPAT_CLIENT_INSTALL_PATH=" + m_steam,
                   "STEAM_COMPAT_INSTALL_PATH=" + canonical(m_game),
                   "STEAM_COMPAT_LIBRARY_PATHS=" + canonical(m_steam + "/steamapps")}));
}

namespace
{
QStringList dllOverrides(const VfsSpawnRequest& r)
{
  return r.environment.filter(QRegularExpression("^WINEDLLOVERRIDES="));
}
}  // namespace

// the forced libraries of USVFS are proxy DLLs next to the game: Wine only loads those
// instead of its own when told to
TEST_F(ProtonLauncher, ForcedLibrariesBecomeDllOverrides)
{
  qunsetenv("WINEDLLOVERRIDES");
  auto p            = exe("SkyrimSE.exe");
  p.forcedLibraries = {"version.dll", "WinMM.DLL", "version.dll"};
  EXPECT_EQ(dllOverrides(proton::makeLaunch(p)),
            QStringList{"WINEDLLOVERRIDES=version=n,b;winmm=n,b"});

  // not a DLL that the game itself asks for by name
  p.forcedLibraries = {"C:\\mods\\x.dll", "sub/y.dll", "z.asi", "a=b.dll", ".dll", ""};
  EXPECT_EQ(dllOverrides(proton::makeLaunch(p)), QStringList{});
}

TEST_F(ProtonLauncher, OwnDllOverridesWinOverForcedLibraries)
{
  auto p            = exe("SkyrimSE.exe");
  p.forcedLibraries = {"version.dll", "winmm.dll", "dinput8.dll"};
  p.environment     = {"WINEDLLOVERRIDES=Version.dll,*winmm=b;d3d9=n;"};
  EXPECT_EQ(dllOverrides(proton::makeLaunch(p)),
            QStringList{"WINEDLLOVERRIDES=Version.dll,*winmm=b;d3d9=n;dinput8=n,b"});

  // those of the environment of Mod Organizer are kept too
  p.environment.clear();
  qputenv("WINEDLLOVERRIDES", "winmm=");
  EXPECT_EQ(dllOverrides(proton::makeLaunch(p)),
            QStringList{"WINEDLLOVERRIDES=winmm=;version=n,b;dinput8=n,b"});
  qunsetenv("WINEDLLOVERRIDES");
}

TEST_F(ProtonLauncher, GameInAnotherLibraryComesFirstInTheLibraryPaths)
{
  QTemporaryDir other;
  ASSERT_TRUE(other.isValid());
  const auto library = other.path() + "/SteamLibrary";
  const auto game    = library + "/steamapps/common/Oblivion";
  write(library + "/steamapps/appmanifest_22330.acf",
        "\"AppState\" { \"installdir\" \"Oblivion\" }");
  write(game + "/Oblivion.exe", "MZ");
  QDir().mkpath(m_steam + "/steamapps/compatdata/22330/pfx");
  write(m_steam + "/steamapps/compatdata/22330/version", "11.0-100");
  write(m_steam + "/steamapps/libraryfolders.vdf",
        "\"libraryfolders\" { \"0\" { \"path\" \"" + m_steam.toUtf8() +
            "\" } \"1\" { \"path\" \"" + library.toUtf8() + "\" } }");

  proton::LaunchParameters p;
  p.binary         = QFileInfo(game + "/Oblivion.exe");
  p.gameSteamAppId = "22330";
  const auto r     = proton::makeLaunch(p);

  const auto i = r.environment.indexOf("STEAM_COMPAT_CLIENT_INSTALL_PATH=" + m_steam);
  ASSERT_GE(i, 0);
  EXPECT_EQ(
      r.environment.mid(i + 1),
      (QStringList{"STEAM_COMPAT_INSTALL_PATH=" + canonical(game),
                   "STEAM_COMPAT_LIBRARY_PATHS=" + canonical(library + "/steamapps") +
                       ":" + canonical(m_steam + "/steamapps")}));
}

TEST_F(ProtonLauncher, SteamReachedThroughASymlinkGivesResolvedPaths)
{
  QTemporaryDir real;
  ASSERT_TRUE(real.isValid());
  const auto target = real.path() + "/RealSteam";
  ASSERT_TRUE(QDir().rename(m_steam, target));
  ASSERT_TRUE(QFile::link(target, m_steam));
  ASSERT_NE(canonical(m_steam), m_steam);

  const auto r = proton::makeLaunch(exe("SkyrimSE.exe"));
  EXPECT_TRUE(r.environment.contains("STEAM_COMPAT_INSTALL_PATH=" + target +
                                     "/steamapps/common/Skyrim Special Edition"));
  EXPECT_TRUE(
      r.environment.contains("STEAM_COMPAT_LIBRARY_PATHS=" + target + "/steamapps"));
}

TEST_F(ProtonLauncher, ArgumentsAreSplitLikeTheCommandLine)
{
  const auto r =
      proton::makeLaunch(exe("SkyrimSE.exe", R"(-forcesteamloader "a b" c)"));
  EXPECT_EQ(r.argv, (QStringList{"umu-run", m_game + "/SkyrimSE.exe",
                                 "-forcesteamloader", "a b", "c"}));
}

TEST_F(ProtonLauncher, ArgumentSplittingKeepsBackslashes)
{
  const auto r = proton::makeLaunch(exe("SkyrimSE.exe", R"(-d C:\Games\x a"b c"d)"));
  EXPECT_EQ(r.argv, (QStringList{"umu-run", m_game + "/SkyrimSE.exe", "-d",
                                 R"(C:\Games\x)", "ab cd"}));
}

TEST_F(ProtonLauncher, ApostrophesAreLiteral)
{
  const auto r = proton::makeLaunch(exe("SkyrimSE.exe", "-title Assassin's Creed"));
  EXPECT_EQ(r.argv, (QStringList{"umu-run", m_game + "/SkyrimSE.exe", "-title",
                                 "Assassin's", "Creed"}));
}

TEST_F(ProtonLauncher, BatchFilesRunThroughCmd)
{
  const auto r = proton::makeLaunch(exe("tools/run me.bat", "x"));
  EXPECT_EQ(r.argv,
            (QStringList{"umu-run", "cmd", "/c", m_game + "/tools/run me.bat", "x"}));
  EXPECT_EQ(r.workingDirectory, m_game + "/tools");
}

TEST_F(ProtonLauncher, ExecutableSettingsWin)
{
  auto p             = exe("SkyrimSE.exe");
  p.proton           = "ge-proton11-7";
  p.environment      = {"DXVK_HUD=fps", "WINEDLLOVERRIDES=dxgi=n,b"};
  p.workingDirectory = m_tmp.path();
  p.output           = "/tmp/x.log";
  const auto r       = proton::makeLaunch(p);
  EXPECT_TRUE(r.environment.contains("PROTONPATH=" + m_steam +
                                     "/compatibilitytools.d/GE-Proton11-7"));
  EXPECT_EQ(r.environment.mid(r.environment.size() - 2),
            (QStringList{"DXVK_HUD=fps", "WINEDLLOVERRIDES=dxgi=n,b"}));
  EXPECT_EQ(r.workingDirectory, m_tmp.path());
  EXPECT_EQ(r.output, "/tmp/x.log");
}

TEST_F(ProtonLauncher, LauncherVariablesWinOverTheExecutable)
{
  auto p        = exe("SkyrimSE.exe");
  p.environment = {"PROTONPATH=/evil",
                   "WINEPREFIX=/evil",
                   "GAMEID=evil",
                   "STORE=evil",
                   "SteamAppId=1",
                   "SteamGameId=1",
                   "STEAM_COMPAT_CLIENT_INSTALL_PATH=/evil",
                   "STEAM_COMPAT_LIBRARY_PATHS=/evil",
                   "DXVK_HUD=fps"};
  const auto r  = proton::makeLaunch(p);

  for (const auto& e : r.environment) {
    EXPECT_FALSE(e.contains("evil")) << e.toStdString();
  }
  EXPECT_FALSE(r.environment.contains("SteamAppId=1"));
  EXPECT_FALSE(r.environment.contains("SteamGameId=1"));
  EXPECT_TRUE(
      r.environment.contains("WINEPREFIX=" + m_steam + "/steamapps/compatdata/489830"));
  EXPECT_TRUE(r.environment.contains("PROTONPATH=" + m_steam +
                                     "/steamapps/common/Proton - Experimental"));
  EXPECT_TRUE(r.environment.contains("SteamAppId=489830"));
  // the user's other variables still apply
  EXPECT_EQ(r.environment.last(), "DXVK_HUD=fps");
}

TEST_F(ProtonLauncher, OtherSteamAndUmuVariablesOfTheUserApply)
{
  // only the names the launcher sets are reserved
  auto p        = exe("SkyrimSE.exe");
  p.environment = {"STEAM_COMPAT_MOUNTS=/x", "UMU_LOG=1"};
  const auto r  = proton::makeLaunch(p);
  EXPECT_EQ(r.environment.mid(r.environment.size() - 2),
            (QStringList{"STEAM_COMPAT_MOUNTS=/x", "UMU_LOG=1"}));
}

TEST_F(ProtonLauncher, ExecutableAppIdChoosesThePrefix)
{
  write(m_steam + "/steamapps/appmanifest_22330.acf",
        "\"AppState\" { \"installdir\" \"Oblivion\" }");
  QDir().mkpath(m_steam + "/steamapps/common/Oblivion");
  QDir().mkpath(m_steam + "/steamapps/compatdata/22330/pfx");
  auto p       = exe("SkyrimSE.exe");
  p.steamAppId = "22330";
  p.proton     = "GE-Proton11-7";
  const auto r = proton::makeLaunch(p);
  EXPECT_EQ(r.winePrefix, m_steam + "/steamapps/compatdata/22330");
  EXPECT_TRUE(r.environment.contains("SteamAppId=22330"));
}

TEST_F(ProtonLauncher, ConfiguredProtonMissing)
{
  auto p   = exe("SkyrimSE.exe");
  p.proton = "proton_8";
  try {
    proton::makeLaunch(p);
    FAIL();
  } catch (const proton::LaunchError& e) {
    const std::string m = e.what();
    EXPECT_NE(m.find("proton_8"), std::string::npos) << m;
    EXPECT_NE(m.find("GE-Proton11-7"), std::string::npos) << m;
  }
}

TEST_F(ProtonLauncher, SteamMappingProtonMissing)
{
  write(m_steam + "/config/config.vdf",
        "\"InstallConfigStore\" { \"Software\" { \"Valve\" { \"Steam\" { "
        "\"CompatToolMapping\" { \"489830\" { \"name\" \"proton_8\" } } } } } }");
  try {
    proton::makeLaunch(exe("SkyrimSE.exe"));
    FAIL();
  } catch (const proton::LaunchError& e) {
    const std::string m = e.what();
    EXPECT_NE(m.find("proton_8"), std::string::npos) << m;
    EXPECT_NE(m.find("not installed"), std::string::npos) << m;
  }
}

TEST_F(ProtonLauncher, NoPrefix)
{
  QDir(m_steam + "/steamapps/compatdata").removeRecursively();
  try {
    proton::makeLaunch(exe("SkyrimSE.exe"));
    FAIL();
  } catch (const proton::LaunchError& e) {
    const std::string m = e.what();
    EXPECT_NE(m.find("Run the game once from Steam"), std::string::npos) << m;
  }
}

TEST_F(ProtonLauncher, NoGameAppId)
{
  auto p           = exe("SkyrimSE.exe");
  p.gameSteamAppId = "";
  try {
    proton::makeLaunch(p);
    FAIL();
  } catch (const proton::LaunchError& e) {
    const std::string m = e.what();
    EXPECT_NE(m.find("no Steam app ID"), std::string::npos) << m;
  }
}

TEST_F(ProtonLauncher, HostDotnetRootIsClearedForWindowsPrograms)
{
  // a .NET SDK installed on Linux points DOTNET_ROOT to a Linux path; in Wine, the
  // apphost of a .NET program follows it and does not find the runtime of the prefix
  qputenv("DOTNET_ROOT", "/home/user/.dotnet");
  qputenv("DOTNET_ROOT_X64", "/home/user/.dotnet");
  auto p        = exe("SkyrimSE.exe");
  p.environment = {"DXVK_HUD=fps"};
  const auto r  = proton::makeLaunch(p);
  EXPECT_TRUE(r.environment.contains("DOTNET_ROOT="));
  EXPECT_TRUE(r.environment.contains("DOTNET_ROOT_X64="));
  EXPECT_EQ(r.environment.last(), "DXVK_HUD=fps");
}

TEST_F(ProtonLauncher, DotnetRootOfTheExecutableWins)
{
  qputenv("DOTNET_ROOT", "/home/user/.dotnet");
  auto p        = exe("SkyrimSE.exe");
  p.environment = {R"(DOTNET_ROOT=C:\Program Files\dotnet)"};
  const auto r  = proton::makeLaunch(p);
  EXPECT_FALSE(r.environment.contains("DOTNET_ROOT="));
  EXPECT_EQ(r.environment.last(), R"(DOTNET_ROOT=C:\Program Files\dotnet)");
}

TEST_F(ProtonLauncher, NativeProgramsKeepTheHostDotnetRoot)
{
  qputenv("DOTNET_ROOT", "/home/user/.dotnet");
  write(m_tmp.path() + "/tool.sh", "#!/bin/sh\n");
  proton::LaunchParameters p;
  p.binary     = QFileInfo(m_tmp.path() + "/tool.sh");
  const auto r = proton::makeLaunch(p);
  EXPECT_TRUE(r.environment.isEmpty());
}

TEST_F(ProtonLauncher, NativeProgramsRunDirectly)
{
  write(m_tmp.path() + "/tool.sh", "#!/bin/sh\n");
  proton::LaunchParameters p;
  p.binary      = QFileInfo(m_tmp.path() + "/tool.sh");
  p.arguments   = R"(a "b c")";
  p.environment = {"X=1"};
  const auto r  = proton::makeLaunch(p);
  EXPECT_EQ(r.argv, (QStringList{m_tmp.path() + "/tool.sh", "a", "b c"}));
  EXPECT_EQ(r.environment, QStringList{"X=1"});  // no STEAM_COMPAT_* for native ones
  EXPECT_EQ(r.workingDirectory, m_tmp.path());
  EXPECT_TRUE(r.winePrefix.isEmpty());
}

TEST_F(ProtonLauncher, InvalidEnvironmentEntriesAreDropped)
{
  EXPECT_EQ(proton::validEnvironment(
                {"FOO", "=x", "1A=b", "", "  ", "OK=1", "_U=", "A_B9=x=y"}),
            (QStringList{"OK=1", "_U=", "A_B9=x=y"}));
}

TEST_F(ProtonLauncher, WindowsProgramTypes)
{
  for (const auto* n : {"a.exe", "a.EXE", "a.bat", "a.Cmd", "a.com"}) {
    EXPECT_TRUE(proton::isWindowsProgram(QFileInfo(n))) << n;
  }
  for (const auto* n : {"a.sh", "a", "a.exe.txt", "a.jar"}) {
    EXPECT_FALSE(proton::isWindowsProgram(QFileInfo(n))) << n;
  }
}
