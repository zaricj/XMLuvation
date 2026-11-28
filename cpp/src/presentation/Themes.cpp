#include "presentation/Themes.h"

#include <QColor>
#include <QFile>
#include <QGuiApplication>
#include <QPalette>
#include <QStringList>

// Q_INIT_RESOURCE must be used outside any namespace.
static void initSharedResources()
{
    Q_INIT_RESOURCE(xmluvation_resources);
}

namespace xmluvation::themes {

namespace {
void ensureResources()
{
    static const bool done = (initSharedResources(), true);
    Q_UNUSED(done);
}
} // namespace

const QList<std::pair<QString, QString>> &all()
{
    static const QList<std::pair<QString, QString>> themes{
        {QStringLiteral("dark_theme_default"), QStringLiteral(":/styles/dark_theme.qss")},
        {QStringLiteral("light_theme_default"), QStringLiteral(":/styles/light_theme.qss")},
        {QStringLiteral("dark_theme_yellow"), QStringLiteral(":/styles/other/dark_theme_yellow.qss")},
        {QStringLiteral("dark_theme_peach"), QStringLiteral(":/styles/other/dark_theme_peach.qss")},
        {QStringLiteral("dark_theme_qlementine"), QStringLiteral(":/styles/other/dark_theme_qlementine.qss")},
        {QStringLiteral("dark_theme_metallic_spaceship"),
         QStringLiteral(":/styles/other/dark_theme_metallic_spaceship.qss")},
    };
    return themes;
}

bool contains(const QString &key)
{
    for (const auto &[k, path] : all())
        if (k == key)
            return true;
    return false;
}

bool isLight(const QString &key)
{
    return key == u"light_theme_default";
}

int spinBoxTextInset(const QString &key)
{
    // Keep in sync with the QSpinBox rules of the style sheets.
    return contains(key) ? 9 : 0;
}

QString label(const QString &key)
{
    // Python str.title() on "dark theme default".
    QStringList words = QString(key).replace(u'_', u' ').split(u' ');
    for (QString &word : words)
        if (!word.isEmpty())
            word = word.front().toUpper() + word.mid(1).toLower();
    return words.join(u' ');
}

std::optional<QString> loadStylesheet(const QString &key)
{
    ensureResources();
    for (const auto &[k, path] : all()) {
        if (k != key)
            continue;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return std::nullopt;
        return QString::fromUtf8(file.readAll());
    }
    return std::nullopt;
}

void applyIconPalette(QGuiApplication &app, const QString &key)
{
    // dark themes: light icons; light themes: near-black icons
    const QColor normal = isLight(key) ? QColor(u"#1c2027") : QColor(u"#e6e8ec");
    const QColor disabled = isLight(key) ? QColor(u"#a0a6b1") : QColor(u"#6b717c");
    QPalette palette = QGuiApplication::palette();
    for (auto group : {QPalette::Active, QPalette::Inactive})
        palette.setColor(group, QPalette::Text, normal);
    palette.setColor(QPalette::Disabled, QPalette::Text, disabled);
    app.setPalette(palette);
}

} // namespace xmluvation::themes
