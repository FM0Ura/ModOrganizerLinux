#ifndef GAMEGAMEBRYO_H
#define GAMEGAMEBRYO_H

#include "iplugingame.h"

class BSAInvalidation;
class DataArchives;
class LocalSavegames;
class SaveGameInfo;
class BSAInvalidation;
class LocalSavegames;
class ScriptExtender;
class GamePlugins;
class UnmanagedMods;

#include <QObject>
#include <QString>
#ifdef _WIN32
#include <ShlObj.h>
#include <dbghelp.h>
#endif
#include <ipluginfilemapper.h>
#include <iplugingame.h>
#include <memory>

#include "gamebryosavegame.h"
#include "igamefeatures.h"

class GameGamebryo : public MOBase::IPluginGame, public MOBase::IPluginFileMapper
{
  Q_OBJECT
  Q_INTERFACES(MOBase::IPlugin MOBase::IPluginGame MOBase::IPluginFileMapper)

  friend class GamebryoScriptExtender;
  friend class GamebryoSaveGameInfo;
  friend class GamebryoSaveGameInfoWidget;
  friend class GamebryoSaveGame;

  /**
   * Some Bethesda games do not have a valid file version but a valid product
   * version. If the file version starts with FALLBACK_GAME_VERSION, the product
   * version will be tried.
   */
  static constexpr const char* FALLBACK_GAME_VERSION = "1.0.0";

public:
  GameGamebryo();

  void detectGame() override;
  bool init(MOBase::IOrganizer* moInfo) override;

public:  // IPluginGame interface
  // getName
  // initializeProfile
  virtual std::vector<std::shared_ptr<const MOBase::ISaveGame>>
  listSaves(QDir folder) const override;

  virtual bool isInstalled() const override;
  virtual QIcon gameIcon() const override;
  virtual QDir gameDirectory() const override;
  virtual QDir dataDirectory() const override;
  // secondaryDataDirectories
  virtual void setGamePath(const QString& path) override;
  virtual QDir documentsDirectory() const override;
  virtual QDir savesDirectory() const override;
  // executables
  // steamAPPId
  // primaryPlugins
  // enabledPlugins
  // gameVariants
  virtual void setGameVariant(const QString& variant) override;
  virtual QString binaryName() const override;
  // gameShortName
  // primarySources
  // validShortNames
  // iniFiles
  // DLCPlugins
  // CCPlugins
  // blueprintPrefix
  virtual LoadOrderMechanism loadOrderMechanism() const override;
  virtual SortMechanism sortMechanism() const override;
  // nexusModOrganizerID
  // nexusGameID
  virtual bool looksValid(QDir const&) const override;
  virtual QString gameVersion() const override;
  virtual QString getLauncherName() const override;

public:  // IPluginFileMapper interface
  virtual MappingType mappings() const;

public:  // Other (e.g. for game features)
  QString myGamesPath() const;

  // the path of the existing file that matches filePath when the case of its file name
  // is ignored, or filePath when there is none: on Linux, the Proton prefix has
  // Skyrim.ini where iniFiles() names skyrim.ini; filePath itself on Windows
  static QString resolveIgnoringCase(const QString& filePath);

protected:
  // Retrieve the saves extension for the game.
  virtual QString savegameExtension() const   = 0;
  virtual QString savegameSEExtension() const = 0;

  // Create a save game.
  virtual std::shared_ptr<const GamebryoSaveGame>
  makeSaveGame(QString filepath) const = 0;

  QFileInfo findInGameFolder(const QString& relativePath) const;
  QString selectedVariant() const;
  WORD getArch(QString const& program) const;

  QString localAppFolder() const;
  // Arguably this shouldn't really be here but every gamebryo program seems to
  // use it
  static QString getLootPath();

  // This function is not terribly well named as it copies exactly where it's told
  // to, irrespective of whether it's in the profile...
  static void copyToProfile(const QString& sourcePath, const QDir& destinationDirectory,
                            const QString& sourceFileName);

  static void copyToProfile(const QString& sourcePath, const QDir& destinationDirectory,
                            const QString& sourceFileName,
                            const QString& destinationFileName);

  virtual QString identifyGamePath() const;

  virtual bool prepareIni(const QString& exec);

  static std::unique_ptr<BYTE[]> getRegValue(HKEY key, LPCWSTR path, LPCWSTR value,
                                             DWORD flags, LPDWORD type);

  static QString findInRegistry(HKEY baseKey, LPCWSTR path, LPCWSTR value);

  static QString getKnownFolderPath(REFKNOWNFOLDERID folderId, bool useDefault);

  static QString getSpecialPath(const QString& name);

  QString determineMyGamesPath(const QString& gameName) const;

  static QString parseEpicGamesLocation(const QStringList& manifests);

  static QString parseSteamLocation(const QString& appid, const QString& directoryName);

protected:
  void registerFeature(std::shared_ptr<MOBase::GameFeature> feature);

#ifndef _WIN32
  // <compatdata>/pfx/drive_c/users/steamuser of the Proton prefix of this game, or
  // empty when the game has no prefix (never run with Proton)
  QString protonUserFolder() const;

#ifndef _WIN32
  // when the game had no Proton prefix as Mod Organizer started (detectGame()) and has
  // one now, moves My Games to it and prepares the profile for it, like when a profile
  // is opened; the files of the XDG folders stay there. Runs before a program runs,
  // which is when it is safe: no refresh reads the folders, and the virtual file system
  // gets its mappings afterwards. Returns whether it moved
  virtual bool moveToNewPrefix();
#endif

  // initializes the configuration of the profile again when it has profile-specific
  // INIs, which restores the profile INIs that earlier versions created empty (they
  // looked for the INIs of the prefix with the case of iniFiles()); runs when a profile
  // is opened and before a program runs
  void repairProfileInis(const MOBase::IProfile* profile) const;

  // replaces the existing profileIni by a copy of source when profileIni is empty or
  // only has the [Launcher] bEnableFileSelection=1 of prepareIni() (kept), and source
  // is not empty; copyToProfile() calls it for the files that already exist
  static void repairProfileIni(const QString& source, const QString& profileIni);
#endif

protected:
  // to access organizer for game features, avoid having to pass it to all saves since
  // we already pass the game
  friend class GamebryoSaveGame;

  QString m_GamePath;
  QString m_MyGamesPath;
  QString m_GameVariant;
  MOBase::IOrganizer* m_Organizer;

#ifndef _WIN32
private:
  // the last determineMyGamesPath(): its argument, and whether the path is in the
  // Proton prefix
  mutable QString m_MyGamesName;
  mutable bool m_MyGamesInPrefix = false;
#endif
};

#endif  // GAMEGAMEBRYO_H
