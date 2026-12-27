// A Proton prefix created while Mod Organizer is open (the game is run from Steam for
// the first time after the instance was opened): the plugin, loaded like Mod Organizer
// loads it, starts with the XDG folders and moves to the prefix right before the next
// program runs (IOrganizer::onAboutToRun()), with the INIs prepared as when a profile
// is opened.

#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPluginLoader>
#include <QTemporaryDir>

#include <uibase/game_features/igamefeatures.h>
#include <uibase/game_features/localsavegames.h>
#include <uibase/game_features/unmanagedmods.h>
#include <uibase/ipluginfilemapper.h>
#include <uibase/iplugingame.h>
#include <uibase/iprofile.h>

#include "MockOrganizer.h"

#include <functional>
#include <map>
#include <memory>
#include <ostream>
#include <typeindex>

using testing::A;
using testing::NiceMock;
using testing::Return;

namespace
{

struct LateGame
{
  const char* name;        // test name
  const char* plugin;      // the plugin file
  const char* appId;       // Steam app id
  const char* installDir;  // steamapps/common/<installDir>
  const char* myGames;     // Documents/My Games/<myGames>
};

void PrintTo(const LateGame& g, std::ostream* os)
{
  *os << g.name;
}

const LateGame skyrimSE{"SkyrimSE", SKYRIMSE_PLUGIN, "489830", "Skyrim Special Edition",
                        "Skyrim Special Edition"};
const LateGame starfield{"Starfield", GAME_PLUGIN_STARFIELD, "1716740", "Starfield",
                         "Starfield"};

const LateGame lateGames[] = {
    skyrimSE,
    {"Skyrim", GAME_PLUGIN_SKYRIM, "72850", "Skyrim", "Skyrim"},
    {"SkyrimVR", GAME_PLUGIN_SKYRIMVR, "611670", "SkyrimVR", "Skyrim VR"},
    {"Enderal", GAME_PLUGIN_ENDERAL, "933480", "Enderal", "Enderal"},
    {"EnderalSE", GAME_PLUGIN_ENDERALSE, "976620", "Enderal Special Edition",
     "Enderal Special Edition"},
    {"Oblivion", GAME_PLUGIN_OBLIVION, "22330", "Oblivion", "Oblivion"},
    {"Fallout3", GAME_PLUGIN_FALLOUT3, "22300", "Fallout 3", "Fallout3"},
    {"FalloutNV", GAME_PLUGIN_FALLOUTNV, "22380", "Fallout New Vegas", "FalloutNV"},
    {"Fallout4", GAME_PLUGIN_FALLOUT4, "377160", "Fallout 4", "Fallout4"},
    {"Fallout4VR", GAME_PLUGIN_FALLOUT4VR, "611660", "Fallout 4 VR", "Fallout4VR"},
    starfield,
};

bool write(const QString& path, const QByteArray& content)
{
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

std::string read(const QString& path)
{
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll().toStdString() : "<missing>";
}

// the features of the plugin, by type, like GameFeatures of the application
class FakeFeatures : public IGameFeatures
{
public:
  bool registerFeature(QStringList const&, std::shared_ptr<GameFeature> feature, int,
                       bool) override
  {
    return add(feature);
  }
  bool registerFeature(IPluginGame*, std::shared_ptr<GameFeature> feature, int,
                       bool) override
  {
    return add(feature);
  }
  bool registerFeature(std::shared_ptr<GameFeature> feature, int, bool) override
  {
    return add(feature);
  }
  bool unregisterFeature(std::shared_ptr<GameFeature>) override { return false; }

protected:
  std::shared_ptr<GameFeature>
  gameFeatureImpl(std::type_info const& info) const override
  {
    const auto it = m_features.find(info);
    return it == m_features.end() ? nullptr : it->second;
  }
  int unregisterFeaturesImpl(std::type_info const&) override { return 0; }

private:
  bool add(const std::shared_ptr<GameFeature>& feature)
  {
    m_features[feature->typeInfo()] = feature;
    return true;
  }

  std::map<std::type_index, std::shared_ptr<GameFeature>> m_features;
};

class LateProfile : public IProfile
{
public:
  QString path;
  bool localSettings = false;
  bool localSaves    = false;

  QString name() const override { return "Default"; }
  QString absolutePath() const override { return path; }
  bool localSavesEnabled() const override { return localSaves; }
  bool localSettingsEnabled() const override { return localSettings; }
  bool invalidationActive(bool* supported) const override
  {
    if (supported != nullptr) {
      *supported = true;
    }
    return false;
  }
  QString absoluteIniFilePath(QString iniFile) const override
  {
    return path + "/" + iniFile;
  }
};

// a HOME with the native Steam client, whose library has the game but not its Proton
// prefix; the documents of the game are in ~/Documents/My Games
class LatePrefixBase : public testing::Test
{
protected:
  void setUp(const LateGame& g)
  {
    ASSERT_TRUE(m_home.isValid());
    m_oldHome = qgetenv("HOME");
    qputenv("HOME", QFile::encodeName(m_home.path()));
    m_oldConfigHome = qgetenv("XDG_CONFIG_HOME");
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(m_home.path() + "/.config"));
    m_oldDataHome = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", QFile::encodeName(m_home.path() + "/.local/share"));

    const QString steam = m_home.path() + "/.local/share/Steam";
    m_game              = steam + "/steamapps/common/" + g.installDir;
    m_user =
        steam + "/steamapps/compatdata/" + g.appId + "/pfx/drive_c/users/steamuser";
    m_prefixDocs    = m_user + "/Documents/My Games/" + g.myGames;
    m_xdgDocs       = m_home.path() + "/Documents/My Games/" + g.myGames;
    m_profile->path = m_home.path() + "/profile";

    ASSERT_TRUE(write(steam + "/steamapps/appmanifest_" + g.appId + ".acf",
                      "\"AppState\"\n{\n\t\"appid\"\t\t\"" + QByteArray(g.appId) +
                          "\"\n\t\"installdir\"\t\t\"" + QByteArray(g.installDir) +
                          "\"\n}\n"));
    ASSERT_TRUE(QDir().mkpath(m_game + "/Data"));
    ASSERT_TRUE(QDir().mkpath(m_profile->path));

    m_loader          = std::make_unique<QPluginLoader>(g.plugin);
    QObject* instance = m_loader->instance();
    ASSERT_NE(instance, nullptr) << m_loader->errorString().toStdString();
    m_plugin = qobject_cast<IPluginGame*>(instance);
    ASSERT_NE(m_plugin, nullptr);
    ASSERT_TRUE(write(m_game + "/" + m_plugin->binaryName(), ""));

    ON_CALL(m_organizer, gameFeatures()).WillByDefault(Return(&m_features));
    ON_CALL(m_organizer, profile()).WillByDefault(Return(m_profile));
    ON_CALL(m_organizer, profilePath()).WillByDefault(Return(m_profile->path));
    ON_CALL(m_organizer, onAboutToRun(A<const std::function<bool(const QString&)>&>()))
        .WillByDefault([this](const std::function<bool(const QString&)>& f) {
          m_aboutToRun = f;
          return true;
        });
  }

  // Mod Organizer starts
  void open()
  {
    m_plugin->detectGame();
    ASSERT_TRUE(m_plugin->init(&m_organizer));
    ASSERT_TRUE(m_aboutToRun);
  }

  bool run() { return m_aboutToRun(m_game + "/" + m_plugin->binaryName()); }

  std::string documents() const
  {
    return m_plugin->documentsDirectory().absolutePath().toStdString();
  }

  void TearDown() override
  {
    qputenv("HOME", m_oldHome);
    restore("XDG_CONFIG_HOME", m_oldConfigHome);
    restore("XDG_DATA_HOME", m_oldDataHome);
  }

  static void restore(const char* name, const QByteArray& value)
  {
    if (value.isNull()) {
      qunsetenv(name);
    } else {
      qputenv(name, value);
    }
  }

  QTemporaryDir m_home;
  QByteArray m_oldHome, m_oldConfigHome, m_oldDataHome;
  QString m_game;
  QString m_user;
  QString m_prefixDocs;
  QString m_xdgDocs;
  FakeFeatures m_features;
  NiceMock<MockOrganizer> m_organizer;
  std::shared_ptr<LateProfile> m_profile = std::make_shared<LateProfile>();
  std::function<bool(const QString&)> m_aboutToRun;
  std::unique_ptr<QPluginLoader> m_loader;
  IPluginGame* m_plugin = nullptr;
};

class LatePrefix : public LatePrefixBase, public testing::WithParamInterface<LateGame>
{
protected:
  void SetUp() override { setUp(GetParam()); }
};

class LatePrefixSkyrimSE : public LatePrefixBase
{
protected:
  void SetUp() override { setUp(skyrimSE); }
};

class LatePrefixStarfield : public LatePrefixBase
{
protected:
  void SetUp() override { setUp(starfield); }
};

}  // namespace

TEST_P(LatePrefix, UsedByTheNextRun)
{
  ASSERT_TRUE(QDir().mkpath(m_xdgDocs));
  open();
  ASSERT_EQ(documents(), m_xdgDocs.toStdString());

  ASSERT_TRUE(QDir().mkpath(m_prefixDocs));
  // only before a run: nothing changes under what uses the folders meanwhile
  EXPECT_EQ(documents(), m_xdgDocs.toStdString());

  EXPECT_TRUE(run());

  EXPECT_EQ(documents(), m_prefixDocs.toStdString());
  EXPECT_EQ(m_plugin->savesDirectory().absolutePath().toStdString(),
            (m_prefixDocs + "/Saves").toStdString());

  // what the virtual file system gets after the callback
  const auto saves = m_features.gameFeature<LocalSavegames>();
  ASSERT_NE(saves, nullptr);
  for (const auto& m : saves->mappings(QDir(m_profile->path + "/saves"))) {
    EXPECT_TRUE(m.destination.startsWith(m_prefixDocs + "/"))
        << m.destination.toStdString();
  }
  auto* mapper = dynamic_cast<IPluginFileMapper*>(m_plugin);
  ASSERT_NE(mapper, nullptr);
  for (const auto& m : mapper->mappings()) {
    EXPECT_TRUE(m.destination.startsWith(m_user + "/")) << m.destination.toStdString();
  }
}

// without ~/Documents/My Games/<game>, the documents have no folder until then
TEST_P(LatePrefix, UsedByTheNextRunWithoutXdgDocuments)
{
  open();
  ASSERT_TRUE(QDir().mkpath(m_prefixDocs));

  EXPECT_TRUE(run());

  EXPECT_EQ(documents(), m_prefixDocs.toStdString());
}

TEST_P(LatePrefix, StaysInTheXdgFoldersWithoutPrefix)
{
  ASSERT_TRUE(QDir().mkpath(m_xdgDocs));
  open();

  EXPECT_TRUE(run());

  EXPECT_EQ(documents(), m_xdgDocs.toStdString());
}

INSTANTIATE_TEST_SUITE_P(Linux, LatePrefix, testing::ValuesIn(lateGames),
                         [](const testing::TestParamInfo<LateGame>& info) {
                           return std::string(info.param.name);
                         });

// the INIs and saves in the XDG folders stay as they are, and are not copied over those
// of the prefix
TEST_F(LatePrefixSkyrimSE, KeepsTheFilesOfBothFolders)
{
  ASSERT_TRUE(write(m_xdgDocs + "/Skyrim.ini", "[General]\r\nsLanguage=XDG\r\n"));
  ASSERT_TRUE(write(m_xdgDocs + "/Saves/a.ess", "xdg save"));
  open();
  ASSERT_TRUE(write(m_prefixDocs + "/Skyrim.ini", "[General]\r\nsLanguage=PREFIX\r\n"));
  ASSERT_TRUE(write(m_prefixDocs + "/Saves/a.ess", "prefix save"));

  EXPECT_TRUE(run());

  EXPECT_EQ(read(m_xdgDocs + "/Skyrim.ini"), "[General]\r\nsLanguage=XDG\r\n");
  EXPECT_EQ(read(m_xdgDocs + "/Saves/a.ess"), "xdg save");
  EXPECT_EQ(read(m_prefixDocs + "/Saves/a.ess"), "prefix save");
  EXPECT_NE(read(m_prefixDocs + "/Skyrim.ini").find("sLanguage=PREFIX"),
            std::string::npos);
}

// profile-specific INIs: an empty one is restored from the prefix, one with content is
// the user's
TEST_F(LatePrefixSkyrimSE, RestoresOnlyTheEmptyProfileInis)
{
  m_profile->localSettings = true;
  const QByteArray own     = "[Display]\r\nbFull Screen=0\r\n";
  ASSERT_TRUE(write(m_profile->path + "/skyrim.ini", ""));
  ASSERT_TRUE(write(m_profile->path + "/skyrimcustom.ini", own));
  open();
  ASSERT_TRUE(write(m_prefixDocs + "/Skyrim.ini", "[General]\r\nsLanguage=PREFIX\r\n"));
  ASSERT_TRUE(write(m_prefixDocs + "/SkyrimCustom.ini", "[Display]\r\niSize W=1\r\n"));

  EXPECT_TRUE(run());

  EXPECT_NE(read(m_profile->path + "/skyrim.ini").find("sLanguage=PREFIX"),
            std::string::npos);
  const auto custom = read(m_profile->path + "/skyrimcustom.ini");
  EXPECT_NE(custom.find("bFull Screen=0"), std::string::npos) << custom;
  EXPECT_EQ(custom.find("iSize W"), std::string::npos) << custom;
}

// local saves with the INIs of the game: the INI of the prefix, which the game reads,
// has to name the folder the saves are mapped to
TEST_F(LatePrefixSkyrimSE, PreparesTheLocalSavesInThePrefix)
{
  m_profile->localSaves = true;
  open();
  ASSERT_TRUE(write(m_prefixDocs + "/SkyrimCustom.ini", ""));

  EXPECT_TRUE(run());

  const auto ini = read(m_prefixDocs + "/SkyrimCustom.ini");
  EXPECT_NE(ini.find("sLocalSavePath=__MO_Saves\\"), std::string::npos) << ini;

  // the virtual file system creates the folder
  const auto saves = m_features.gameFeature<LocalSavegames>();
  ASSERT_NE(saves, nullptr);
  const auto mappings = saves->mappings(QDir(m_profile->path + "/saves"));
  ASSERT_EQ(mappings.size(), 1u);
  EXPECT_EQ(QDir::cleanPath(mappings[0].destination).toStdString(),
            (m_prefixDocs + "/__MO_Saves").toStdString());
  EXPECT_TRUE(mappings[0].createTarget);
}

// the profile is only prepared again when the folders move
TEST_F(LatePrefixSkyrimSE, LeavesAPrefixThatWasThereAlone)
{
  m_profile->localSaves = true;
  ASSERT_TRUE(write(m_prefixDocs + "/SkyrimCustom.ini", ""));
  open();
  ASSERT_EQ(documents(), m_prefixDocs.toStdString());

  EXPECT_TRUE(run());

  EXPECT_EQ(read(m_prefixDocs + "/SkyrimCustom.ini"), "");
}

// AppData/Local/Starfield/ContentCatalog.txt has the names of the creations
TEST_F(LatePrefixStarfield, ReadsTheContentCatalogOfThePrefix)
{
  open();
  ASSERT_TRUE(QDir().mkpath(m_prefixDocs));
  ASSERT_TRUE(write(m_user + "/AppData/Local/Starfield/ContentCatalog.txt",
                    R"({"TM_1": {"Title": "A Creation", "Files": ["creation.esm"]}})"));

  EXPECT_TRUE(run());

  const auto mods = m_features.gameFeature<UnmanagedMods>();
  ASSERT_NE(mods, nullptr);
  EXPECT_EQ(mods->secondaryFiles("A Creation"), QStringList{"creation.esm"});
}
