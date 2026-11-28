#pragma once
// Common ViewModel signals and error-to-notification mapping (port of viewmodels/base.py).

#include <QObject>
#include <QString>

#include <exception>

namespace xmluvation {

enum class Level { Info, Warning, Critical };

/// `notify(level, title, message)` asks the view for a message box.
/// `logAppended` / `logReplaced` target the window's program-output pane.
class ViewModel : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    void info(const QString &title, const QString &message);
    void warning(const QString &title, const QString &message);
    void critical(const QString &title, const QString &message);

    /// Validation problems become warnings; other failures become critical messages.
    void reportError(std::exception_ptr error, const QString &fallbackTitle = QStringLiteral("Unexpected error"));

Q_SIGNALS:
    void notify(xmluvation::Level level, const QString &title, const QString &message);
    void logAppended(const QString &text);
    void logReplaced(const QString &text);
};

} // namespace xmluvation
