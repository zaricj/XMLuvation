#pragma once
// Theme registry (port of presentation/themes.py). Style sheets are compiled into the
// Qt resources (":/styles/...") from the Python application's resource folder.

#include <QList>
#include <QString>

#include <optional>
#include <utility>

class QGuiApplication;

namespace xmluvation::themes {

/// (key persisted in settings, resource path), in theme-menu order.
const QList<std::pair<QString, QString>> &all();

bool contains(const QString &key);
bool isLight(const QString &key);

/// Left border + padding of a spin box in the theme, in px (see SpinBoxTextInset).
int spinBoxTextInset(const QString &key);

/// "dark_theme_default" -> "Dark Theme Default".
QString label(const QString &key);

/// The theme's style sheet, or nullopt if the resource cannot be read.
std::optional<QString> loadStylesheet(const QString &key);

/// Icons follow the application palette's Text color, which style sheets do not change.
void applyIconPalette(QGuiApplication &app, const QString &key);

} // namespace xmluvation::themes
