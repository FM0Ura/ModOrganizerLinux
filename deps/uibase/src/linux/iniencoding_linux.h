// Encoding of INI files, shared by the reader (inifile_linux.cpp) and the writer
// (registry_linux.cpp), which have to agree.
//
// - a UTF-16LE BOM means UTF-16LE, the only Unicode files Windows recognizes,
// - other files are UTF-8, with or without a BOM, if all of their bytes are valid
// UTF-8,
// - everything else is Windows-1252: the games read INI files with the ANSI functions,
//   and that is the code page of Western Windows and Wine locales.

#ifndef UIBASE_LINUX_INIENCODING_PRIVATE_H
#define UIBASE_LINUX_INIENCODING_PRIVATE_H

#include <QByteArray>
#include <QString>

#include <optional>

namespace MOBase::linux
{

enum class IniEncoding
{
  Utf8,
  Utf16LE,
  Windows1252
};

struct IniText
{
  QByteArray bom;
  IniEncoding encoding = IniEncoding::Utf8;
  QString text;  // without the BOM
};

IniText decodeIni(const QByteArray& data);

// the content of the file, BOM included; empty if the encoding doesn't have one of the
// characters. A decoded file gives the same bytes back, except for UTF-16 with an odd
// number of bytes
std::optional<QByteArray> encodeIni(const IniText& ini);

}  // namespace MOBase::linux

#endif  // UIBASE_LINUX_INIENCODING_PRIVATE_H
