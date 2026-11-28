// Composition root: creates the QApplication, services and ViewModels and wires them
// together (port of app/bootstrap.py).

#include "app/AppInfo.h"
#include "app/Logging.h"
#include "infrastructure/SettingsStore.h"
#include "infrastructure/XmlEngine.h"
#include "presentation/TaskRunner.h"
#include "presentation/viewmodels/ExportViewModel.h"
#include "presentation/viewmodels/SettingsViewModel.h"
#include "presentation/viewmodels/XPathWorkspaceViewModel.h"
#include "presentation/views/MainWindow.h"

#include <QApplication>
#include <QDir>
#include <QLoggingCategory>
#include <QThread>

Q_LOGGING_CATEGORY(lcApp, "xmluvation")

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(xmluvation::kAppName);
    QApplication::setOrganizationName(xmluvation::kOrganization);
    QApplication::setApplicationVersion(xmluvation::kAppVersion);
    QThread::currentThread()->setObjectName(QStringLiteral("MainThread"));

    const QString logFile = xmluvation::configureLogging();
    xmluvation::installTerminateHandler(logFile);
    qCInfo(lcApp).noquote() << "Starting" << xmluvation::kAppName << xmluvation::kAppVersion << "(C++ / Qt"
                            << qVersion() << ")";

    xmluvation::initXmlLibrary(); // before any worker thread uses libxml2

    xmluvation::SettingsStore settings;
    xmluvation::TaskRunner runner;
    xmluvation::SettingsViewModel settingsVm(settings);
    xmluvation::XPathWorkspaceViewModel workspaceVm(settings);
    xmluvation::ExportViewModel exportVm(runner);

    xmluvation::MainWindow window({&settingsVm, &workspaceVm, &exportVm}, runner,
                                  QStringLiteral("%1 v%2").arg(xmluvation::kAppName, xmluvation::kAppVersion));
    window.show();
    const int code = QApplication::exec();
    runner.shutdown();
    return code;
}
