// Encoding of INI files, see iniencoding_linux.h.

#include "iniencoding_linux.h"

#include <QStringDecoder>

#include <algorithm>
#include <iterator>

namespace MOBase::linux
{

namespace
{

  // 0x80 to 0x9f in Windows-1252, the rest is Latin-1; the five unassigned bytes are
  // the control characters of the same number, as on Windows
  constexpr char16_t Windows1252High[] = {
      0x20ac, 0x0081, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
      0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008d, 0x017d, 0x008f,
      0x0090, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
      0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x009d, 0x017e, 0x0178};

  static_assert(std::size(Windows1252High) == 0x20);

  QString fromWindows1252(const QByteArray& data)
  {
    QString s = QString::fromLatin1(data);
    for (QChar& c : s) {
      if (c.unicode() >= 0x80 && c.unicode() < 0xa0) {
        c = QChar(Windows1252High[c.unicode() - 0x80]);
      }
    }
    return s;
  }

  std::optional<QByteArray> toWindows1252(const QString& s)
  {
    QByteArray data;
    data.reserve(s.size());

    for (const QChar c : s) {
      const char16_t u = c.unicode();
      if (u < 0x80 || (u >= 0xa0 && u <= 0xff)) {
        data.append(static_cast<char>(u));
        continue;
      }

      const auto* itor =
          std::find(std::begin(Windows1252High), std::end(Windows1252High), u);
      if (itor == std::end(Windows1252High)) {
        return {};
      }
      data.append(static_cast<char>(0x80 + (itor - std::begin(Windows1252High))));
    }

    return data;
  }

  // UTF-16 is copied as it is, unpaired surrogates included
  QString fromUtf16LE(const QByteArray& data)
  {
    QString s;
    s.reserve(data.size() / 2);
    for (qsizetype i = 0; i + 1 < data.size(); i += 2) {
      s.append(QChar(static_cast<uchar>(data[i]), static_cast<uchar>(data[i + 1])));
    }
    return s;
  }

  QByteArray toUtf16LE(const QString& s)
  {
    QByteArray data;
    data.reserve(s.size() * 2);
    for (const QChar c : s) {
      data.append(static_cast<char>(c.cell()));
      data.append(static_cast<char>(c.row()));
    }
    return data;
  }

}  // namespace

IniText decodeIni(const QByteArray& data)
{
  if (data.startsWith("\xff\xfe")) {
    return {data.left(2), IniEncoding::Utf16LE, fromUtf16LE(data.mid(2))};
  }

  const QByteArray bom  = data.startsWith("\xef\xbb\xbf") ? data.left(3) : QByteArray();
  const QByteArray rest = data.mid(bom.size());

  if (rest.isValidUtf8()) {
    // the flag keeps a second BOM
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::ConvertInitialBom);
    return {bom, IniEncoding::Utf8, utf8.decode(rest)};
  }

  return {bom, IniEncoding::Windows1252, fromWindows1252(rest)};
}

std::optional<QByteArray> encodeIni(const IniText& ini)
{
  switch (ini.encoding) {
  case IniEncoding::Utf16LE:
    return ini.bom + toUtf16LE(ini.text);

  case IniEncoding::Windows1252:
    if (const auto data = toWindows1252(ini.text)) {
      return ini.bom + *data;
    }
    return {};

  case IniEncoding::Utf8:
    break;
  }

  // only unpaired surrogates can't be converted
  if (!ini.text.isValidUtf16()) {
    return {};
  }
  return ini.bom + ini.text.toUtf8();
}

}  // namespace MOBase::linux
