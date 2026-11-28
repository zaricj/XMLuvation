// UI smoke and end-to-end test of the main window (port of parts of tests/ui/test_main_window.py).
//
// * The shared XMLuvation.ui loads, every theme applies without Qt style warnings.
// * The Extract page drives a full export through its widgets and the CSV equals the
//   golden file; the new delimiter/BOM options are persisted.
// Set XMLUVATION_SCREENSHOT_DIR to save a screenshot per theme.

#include "infrastructure/SettingsStore.h"
#include "presentation/TaskRunner.h"
#include "presentation/Themes.h"
#include "presentation/viewmodels/ExportViewModel.h"
#include "presentation/viewmodels/SettingsViewModel.h"
#include "presentation/viewmodels/XPathWorkspaceViewModel.h"
#include "presentation/views/MainWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>
#include <mutex>

using namespace xmluvation;
using namespace Qt::StringLiterals;

namespace {

std::mutex g_mutex;
QStringList g_warnings;
QtMessageHandler g_previous = nullptr;

void collectWarnings(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    // Messages of the headless "offscreen" platform itself, not of the application.
    const bool platformNoise = message.contains(u"propagateSizeHints"_s) || message.startsWith(u"QFontDatabase:"_s);
    // Known gap shared with the Python app: dark_theme_qlementine.qss refers to images
    // that are not in the repository. Only these exact files are tolerated.
    const bool knownMissingAsset = message.contains(u"':/images/close.svg'"_s)
        || message.contains(u"':/images/undock.svg'"_s);
    if ((type == QtWarningMsg || type == QtCriticalMsg) && !platformNoise && !knownMissingAsset) {
        std::lock_guard lock(g_mutex);
        g_warnings.append(message);
    }
    if (g_previous)
        g_previous(type, context, message);
}

QStringList takeWarnings()
{
    std::lock_guard lock(g_mutex);
    return std::exchange(g_warnings, {});
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/// Records and closes any modal dialog, so an unexpected message box fails the test
/// with its text instead of blocking until the watchdog kills the process.
class ModalGuard : public QObject {
public:
    ModalGuard()
    {
        connect(&m_timer, &QTimer::timeout, this, [this] {
            if (QWidget *modal = QApplication::activeModalWidget()) {
                QString text = modal->windowTitle();
                if (auto *box = qobject_cast<QMessageBox *>(modal))
                    text += u": "_s + box->text();
                dialogs.append(text);
                modal->close();
            }
        });
        m_timer.start(100);
    }
    QStringList dialogs;

private:
    QTimer m_timer;
};

struct Fixture {
    ModalGuard modals;
    QTemporaryDir dir;
    std::unique_ptr<QSettings> qsettings;
    std::unique_ptr<SettingsStore> settings;
    std::unique_ptr<TaskRunner> runner;
    std::unique_ptr<SettingsViewModel> settingsVm;
    std::unique_ptr<XPathWorkspaceViewModel> workspaceVm;
    std::unique_ptr<ExportViewModel> exportVm;
    std::unique_ptr<MainWindow> window;

    Fixture()
    {
        qsettings = std::make_unique<QSettings>(dir.filePath(u"settings.ini"_s), QSettings::IniFormat);
        qsettings->setValue(u"prompt_on_exit"_s, false);
        settings = std::make_unique<SettingsStore>(qsettings.get());
        runner = std::make_unique<TaskRunner>();
        settingsVm = std::make_unique<SettingsViewModel>(*settings);
        workspaceVm = std::make_unique<XPathWorkspaceViewModel>(*settings);
        exportVm = std::make_unique<ExportViewModel>(*runner);
        window = std::make_unique<MainWindow>(MainViewModels{settingsVm.get(), workspaceVm.get(), exportVm.get()},
                                              *runner, u"XMLuvation test"_s);
        window->resize(1400, 900);
    }

    template <class T>
    T *child(const char *name) const
    {
        T *w = window->findChild<T *>(QString::fromLatin1(name));
        if (!w)
            qFatal("widget %s not found", name);
        return w;
    }
};

} // namespace

class TestMainWindow : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() { g_previous = qInstallMessageHandler(collectWarnings); }
    void cleanupTestCase() { qInstallMessageHandler(g_previous); }

    void everyThemeAppliesWithoutWarnings()
    {
        Fixture f;
        QVERIFY2(f.modals.dialogs.isEmpty(), qPrintable(f.modals.dialogs.join(u" | "_s)));
        QVERIFY(QFile::exists(u":/styles/dark_theme.qss"_s)); // resources of the static library are linked
        f.window->show();
        QVERIFY(QTest::qWaitForWindowExposed(f.window.get()));
        takeWarnings();
        const QString shots = qEnvironmentVariable("XMLUVATION_SCREENSHOT_DIR");
        for (const auto &[key, path] : themes::all()) {
            f.settingsVm->setTheme(key);
            QApplication::processEvents();
            QTest::qWait(150); // let the modal guard see a dialog, if any
            QVERIFY2(f.modals.dialogs.isEmpty(), qPrintable(key + u": "_s + f.modals.dialogs.join(u" | "_s)));
            const QStringList warnings = takeWarnings();
            QVERIFY2(warnings.isEmpty(), qPrintable(key + u": "_s + warnings.join(u" | "_s)));
            if (!shots.isEmpty())
                QVERIFY(f.window->grab().save(shots + u'/' + key + u".png"_s));
        }
        if (!shots.isEmpty()) {
            // The export options row (with the new delimiter/BOM controls).
            f.settingsVm->setTheme(themes::all().front().first);
            auto *group = f.child<QCheckBox>("checkbox_group_matches");
            for (QWidget *w = group->parentWidget(); w; w = w->parentWidget())
                if (auto *area = qobject_cast<QScrollArea *>(w)) {
                    area->ensureWidgetVisible(group);
                    break;
                }
            QApplication::processEvents();
            QVERIFY(f.window->grab().save(shots + u"/export_options.png"_s));
        }
    }

    void extractPageRunsAnExportEndToEnd()
    {
        Fixture f;
        f.window->show();
        QVERIFY(QTest::qWaitForWindowExposed(f.window.get()));

        const QJsonObject c = QJsonDocument::fromJson(readAll(QStringLiteral(XMLUVATION_PY_TESTS_DIR "/golden/cases.json")))
                                  .object()
                                  .value(u"export"_s)
                                  .toObject()
                                  .value(u"anchored_units"_s)
                                  .toObject();
        const QString out = f.dir.filePath(u"result.csv"_s);
        f.child<QLineEdit>("line_edit_xml_folder_path_input")
            ->setText(QStringLiteral(XMLUVATION_PY_TESTS_DIR "/fixtures/profiles"));
        f.child<QLineEdit>("line_edit_csv_output_path")->setText(out);

        // Add both XPaths in one go (comma separated), like a user pasting them.
        QStringList xpaths;
        for (const QJsonValue &v : c.value(u"xpaths"_s).toArray())
            xpaths.append(v.toString());
        f.child<QLineEdit>("line_edit_xpath_builder")->setText(xpaths.join(u", "_s));
        QTest::mouseClick(f.child<QPushButton>("button_add_xpath_to_list"), Qt::LeftButton);
        QCOMPARE(f.child<QListWidget>("list_widget_main_xpath_expressions")->count(), 2);
        QCOMPARE(f.workspaceVm->recent().size(), 2);
        // Generated headers are replaced with the golden ones.
        QStringList headers;
        for (const QJsonValue &v : c.value(u"headers"_s).toArray())
            headers.append(v.toString());
        f.child<QLineEdit>("line_edit_csv_headers_input")->setText(headers.join(u", "_s));

        auto *group = f.child<QCheckBox>("checkbox_group_matches");
        group->setChecked(false);
        auto *start = f.child<QPushButton>("button_start_csv_export");
        QSignalSpy running(f.exportVm.get(), &ExportViewModel::runningChanged);
        QTest::mouseClick(start, Qt::LeftButton);
        QTRY_COMPARE_WITH_TIMEOUT(running.size(), 2, 10000); // started, finished
        QCOMPARE(running.at(0).at(0).toBool(), true);
        QCOMPARE(running.at(1).at(0).toBool(), false);
        QVERIFY(start->isVisible());
        QCOMPARE(readAll(out), readAll(QStringLiteral(XMLUVATION_PY_TESTS_DIR "/golden/anchored_units__group_false.csv")));

        // The folder count in the status bar is filled (debounced, background task).
        auto *count = f.child<QLabel>("statusbar_xml_files_count");
        QTRY_COMPARE_WITH_TIMEOUT(count->text(), u"Found 4 XML Files"_s, 5000);
    }

    void exportOptionsArePersisted()
    {
        Fixture f;
        auto *delimiter = f.child<QComboBox>("combobox_export_delimiter");
        auto *bom = f.child<QCheckBox>("checkbox_export_bom");
        QCOMPARE(delimiter->currentData().toString(), u","_s);
        QVERIFY(!bom->isChecked());
        delimiter->setCurrentIndex(delimiter->findData(u";"_s));
        bom->setChecked(true);
        QCOMPARE(f.settings->exportCsvDelimiter(), QChar(u';'));
        QVERIFY(f.settings->exportCsvBom());
    }
};

QTEST_MAIN(TestMainWindow)
#include "tst_mainwindow.moc"
