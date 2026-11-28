#pragma once
// Small view helpers: message boxes, file dialogs, opening files and folders
// (port of views/common.py).

#include "presentation/viewmodels/ViewModel.h"

#include <QString>

class QLineEdit;
class QWidget;

namespace xmluvation {

void showMessage(QWidget *parent, Level level, const QString &title, const QString &message);
void connectNotifications(QWidget *view, ViewModel *vm);
bool askYesNo(QWidget *parent, const QString &title, const QString &question);
void browseFolderInto(QWidget *parent, const QString &caption, QLineEdit *target);
void browseOpenFileInto(QWidget *parent, const QString &caption, QLineEdit *target, const QString &filter);
void browseSaveFileInto(QWidget *parent, const QString &caption, QLineEdit *target, const QString &filter,
                        const QString &placeholder = {});
/// Open a file or folder with the system's default application. False if it does not exist.
bool openPath(const QString &path);

} // namespace xmluvation
