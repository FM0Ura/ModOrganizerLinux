#ifndef MODLLINK_H
#define MODLLINK_H

#include <QString>

#include <optional>

// modl:// links: a direct download from any site,
//
//   modl://<game>/?url=<encoded https:// url>[&name=][&modname=][&version=][&source=]
//
// On Windows nxmhandler.exe translates them into the `download` command of Mod
// Organizer; on Linux the desktop file passes the link itself (nxmhandler_linux.h)
struct ModlLink
{
  // short name of the game, in lowercase; may not be one that Mod Organizer knows
  // ("other")
  QString game;
  QString url;
  // the rest is optional
  QString name, modName, version, source;

  static bool isModlLink(const QString& link);

  // empty when the link has no game or its url is not an https:// one, like the
  // `download` command requires
  static std::optional<ModlLink> parse(const QString& link);
};

#endif  // MODLLINK_H
