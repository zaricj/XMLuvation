#pragma once
// Main window: binds the Designer UI to the ViewModels. No business logic lives here
// (port of views/main_window.py).
//
// Ported in M1: navigation, themes, settings, window state, exit prompt, and the whole
// Extract page (XPath list, headers, recent expressions, export with progress/cancel).
// Pages of later milestones are shown but report that they are not ported yet.

#include <QMainWindow>

#include <functional>
#include <memory>

class QCheckBox;
class QComboBox;
class QMenu;
class QPoint;
class QWidget;

namespace Ui {
class MainWindow;
}

namespace xmluvation {

class ExportViewModel;
class SettingsViewModel;
class TaskRunner;
class XPathWorkspaceViewModel;

struct MainViewModels {
    SettingsViewModel *settings;
    XPathWorkspaceViewModel *workspace;
    ExportViewModel *exporter;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(MainViewModels vms, TaskRunner &runner, const QString &title, QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void setupWidgets();
    void setupNavigation();
    void setupExportOptions();
    void bindWorkspace();
    void bindExport();
    void bindMenus();
    void bindContextMenus();
    void bindMessages();
    void markUnportedPages();
    void applySettings();
    void restoreWindowState();

    void showPage(int page);
    void clearOutput();
    void applyTheme(const QString &key);
    void buildThemeMenu();
    void showExpressions(const QStringList &expressions);
    void showRecent(const QStringList &expressions);
    void toggleFind();
    void find(bool backward);
    void setExporting(bool exporting);
    void groupMatchesToggled(bool checked);
    void passCsvToConverter();
    void openFolder(const QString &folder);
    void openParentFolder(const QString &filePath, const QString &missingMessage);
    void askPreviewLimit();
    void runMenu(QWidget *widget, const QPoint &pos,
                 const QList<std::pair<QString, std::function<void()>>> &entries);

    std::unique_ptr<Ui::MainWindow> m_ui;
    MainViewModels m_vms;
    TaskRunner &m_runner;
    QComboBox *m_delimiterCombo = nullptr;
    QCheckBox *m_bomCheck = nullptr;
};

} // namespace xmluvation
