#include "modllink.h"

#include <QUrl>
#include <QUrlQuery>

bool ModlLink::isModlLink(const QString& link)
{
  return link.startsWith("modl://", Qt::CaseInsensitive);
}

std::optional<ModlLink> ModlLink::parse(const QString& link)
{
  if (!isModlLink(link)) {
    return {};
  }

  const QUrl url(link);
  const QUrlQuery query(url);

  const auto value = [&](const char* key) {
    return query.queryItemValue(key, QUrl::FullyDecoded);
  };

  ModlLink r;
  r.game    = url.host();
  r.url     = value("url");
  r.name    = value("name");
  r.modName = value("modname");
  r.version = value("version");
  r.source  = value("source");

  const QUrl download(r.url);
  if (r.game.isEmpty() || !r.url.startsWith("https://") || download.host().isEmpty()) {
    return {};
  }

  return r;
}
