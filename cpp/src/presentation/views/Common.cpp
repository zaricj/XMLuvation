#include "presentation/views/Common.h"

#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>
#include <QMessageBox>
#include <QUrl>

namespace xmluvation {

void showMessage(QWidget *parent, Level level, const QString &title, const QString &message)
{
    switch (level) {
    case Level::Critical:
        QMessageBox::critical(parent, title, message);
        break;
    case Level::Warning:
        QMessageBox::warning(parent, title, message);
        break;
    case Level::Info:
        QMessageBox::information(parent, title, message);
        break;
    }
}

void connectNotifications(QWidget *view, ViewModel *vm)
{
    QObject::connect(vm, &ViewModel::notify, view,
                     [view](Level level, const QString &title, const QString &message) {
                         showMessage(view, level, title, message);
                     });
}

bool askYesNo(QWidget *parent, const QString &title, const QString &question)
{
    return QMessageBox::question(parent, title, question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        == QMessageBox::Yes;
}

void browseFolderInto(QWidget *parent, const QString &caption, QLineEdit *target)
{
    const QString folder = QFileDialog::getExistingDirectory(parent, caption, target->text().trimmed());
    if (!folder.isEmpty())
        target->setText(folder);
}

void browseOpenFileInto(QWidget *parent, const QString &caption, QLineEdit *target, const QString &filter)
{
    const QString file = QFileDialog::getOpenFileName(parent, caption, QString(), filter);
    if (!file.isEmpty())
        target->setText(file);
}

void browseSaveFileInto(QWidget *parent, const QString &caption, QLineEdit *target, const QString &filter,
                        const QString &placeholder)
{
    const QString file = QFileDialog::getSaveFileName(parent, caption, placeholder, filter);
    if (!file.isEmpty())
        target->setText(file);
}

bool openPath(const QString &path)
{
    const QString text = path.trimmed();
    if (text.isEmpty() || !QFileInfo::exists(text))
        return false;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(text));
}

} // namespace xmluvation
