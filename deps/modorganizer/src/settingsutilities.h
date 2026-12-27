#ifndef SETTINGSUTILITIES_H
#define SETTINGSUTILITIES_H

#include <log.h>

#include <mutex>

namespace MOBase
{
class ExpanderWidget;
}

template <class T, class = void>
struct ValueConverter
{
  static const T& convert(const T& t) { return t; }
};

template <class T>
struct ValueConverter<T, std::enable_if_t<std::is_enum_v<T>>>
{
  static QString convert(const T& t)
  {
    return QString("%1").arg(static_cast<std::underlying_type_t<T>>(t));
  }
};

template <>
struct ValueConverter<QVariantList>
{
  static QString convert(const QVariantList& t)
  {
    return QString("%1").arg(QVariant(t).toStringList().join(","));
  }
};

template <>
struct ValueConverter<QStringList>
{
  static QString convert(const QStringList& t) { return t.join(", "); }
};

// held by every function and scoped class below while it uses a QSettings
//
// QSettings is not thread-safe, but some settings are read outside of the main thread
// (the directory refresher, the check for problems): a value() while the main thread is
// in beginGroup() or in an array gets the wrong key and corrupts the heap, because Qt
// builds the key from the group prefix that is changing; it is recursive because the
// values of a group or array are read while it is open
//
std::recursive_mutex& settingsMutex();

bool shouldLogSetting(const QString& displayName);

template <class T>
void logChange(const QString& displayName, std::optional<T> oldValue, const T& newValue)
{
  if (!shouldLogSetting(displayName)) {
    return;
  }

  using VC = ValueConverter<T>;

  if (oldValue) {
    MOBase::log::debug("setting '{}' changed from '{}' to '{}'", displayName,
                       VC::convert(*oldValue), VC::convert(newValue));
  } else {
    MOBase::log::debug("setting '{}' set to '{}'", displayName, VC::convert(newValue));
  }
}

void logRemoval(const QString& name);

QString settingName(const QString& section, const QString& key);

template <class T>
void setImpl(QSettings& settings, const QString& displayName, const QString& section,
             const QString& key, const T& value)
{
  std::scoped_lock lock(settingsMutex());

  const auto current = getOptional<T>(settings, section, key);

  if (current && *current == value) {
    // no change
    return;
  }

  const auto name = settingName(section, key);

  logChange(displayName, current, value);

  if constexpr (std::is_enum_v<T>) {
    settings.setValue(name, static_cast<std::underlying_type_t<T>>(value));
  } else {
    settings.setValue(name, value);
  }
}

void removeImpl(QSettings& settings, const QString& displayName, const QString& section,
                const QString& key);

template <class T>
std::optional<T> getOptional(const QSettings& settings, const QString& section,
                             const QString& key, std::optional<T> def = {})
{
  std::scoped_lock lock(settingsMutex());

  if (settings.contains(settingName(section, key))) {
    const auto v = settings.value(settingName(section, key));

    if constexpr (std::is_enum_v<T>) {
      return static_cast<T>(v.value<std::underlying_type_t<T>>());
    } else {
      return v.value<T>();
    }
  }

  return def;
}

template <class T>
T get(const QSettings& settings, const QString& section, const QString& key, T def)
{
  if (auto v = getOptional<T>(settings, section, key)) {
    return *v;
  } else {
    return def;
  }
}

template <class T>
void set(QSettings& settings, const QString& section, const QString& key,
         const T& value)
{
  setImpl(settings, settingName(section, key), section, key, value);
}

void remove(QSettings& settings, const QString& section, const QString& key);
void removeSection(QSettings& settings, const QString& section);

class ScopedGroup
{
public:
  ScopedGroup(QSettings& s, const QString& name);
  ~ScopedGroup();

  ScopedGroup(const ScopedGroup&)            = delete;
  ScopedGroup& operator=(const ScopedGroup&) = delete;

  template <class T>
  void set(const QString& key, const T& value)
  {
    setImpl(m_settings, settingName(m_name, key), "", key, value);
  }

  void remove(const QString& key);

  QStringList keys() const;

  template <class F>
  void for_each(F&& f) const
  {
    for (const QString& key : keys()) {
      f(key);
    }
  }

  template <class T>
  std::optional<T> getOptional(const QString& key, std::optional<T> def = {}) const
  {
    return ::getOptional<T>(m_settings, "", key, def);
  }

  template <class T>
  T get(const QString& key, T def = {}) const
  {
    return ::get<T>(m_settings, "", key, def);
  }

private:
  std::unique_lock<std::recursive_mutex> m_lock;
  QSettings& m_settings;
  QString m_name;
};

class ScopedReadArray
{
public:
  ScopedReadArray(QSettings& s, const QString& section);
  ~ScopedReadArray();

  ScopedReadArray(const ScopedReadArray&)            = delete;
  ScopedReadArray& operator=(const ScopedReadArray&) = delete;

  template <class F>
  void for_each(F&& f) const
  {
    for (int i = 0; i < count(); ++i) {
      m_settings.setArrayIndex(i);
      f();
    }
  }

  template <class T>
  std::optional<T> getOptional(const QString& key, std::optional<T> def = {}) const
  {
    return ::getOptional<T>(m_settings, "", key, def);
  }

  template <class T>
  T get(const QString& key, T def = {}) const
  {
    return ::get<T>(m_settings, "", key, def);
  }

  int count() const;
  QStringList keys() const;

private:
  std::unique_lock<std::recursive_mutex> m_lock;
  QSettings& m_settings;
  int m_count;
};

class ScopedWriteArray
{
public:
  static const auto NoSize = std::numeric_limits<std::size_t>::max();

  ScopedWriteArray(QSettings& s, const QString& section, std::size_t size = NoSize);
  ~ScopedWriteArray();

  ScopedWriteArray(const ScopedWriteArray&)            = delete;
  ScopedWriteArray& operator=(const ScopedWriteArray&) = delete;

  void next();

  template <class T>
  void set(const QString& key, const T& value)
  {
    const auto displayName = QString("%1/%2\\%3").arg(m_section).arg(m_i).arg(key);

    setImpl(m_settings, displayName, "", key, value);
  }

private:
  std::unique_lock<std::recursive_mutex> m_lock;
  QSettings& m_settings;
  QString m_section;
  int m_i;
};

QString widgetNameWithTopLevel(const QWidget* widget);
QString widgetName(const QMainWindow* w);
QString widgetName(const QHeaderView* w);
QString widgetName(const MOBase::ExpanderWidget* w);
QString widgetName(const QWidget* w);

template <class Widget>
QString geoSettingName(const Widget* widget)
{
  return widgetName(widget) + "_geometry";
}

template <class Widget>
QString stateSettingName(const Widget* widget)
{
  return widgetName(widget) + "_state";
}

template <class Widget>
QString visibilitySettingName(const Widget* widget)
{
  return widgetName(widget) + "_visibility";
}

QString dockSettingName(const QDockWidget* dock);
QString indexSettingName(const QWidget* widget);
QString checkedSettingName(const QAbstractButton* b);

void warnIfNotCheckable(const QAbstractButton* b);

bool setWindowsCredential(const QString& key, const QString& data);
QString getWindowsCredential(const QString& key);

#endif  // SETTINGSUTILITIES_H
