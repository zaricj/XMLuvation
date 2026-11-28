#include "presentation/views/MainWindow.h"

#include "domain/Models.h"
#include "presentation/TaskRunner.h"
#include "presentation/Themes.h"
#include "presentation/viewmodels/ExportViewModel.h"
#include "presentation/viewmodels/SettingsViewModel.h"
#include "presentation/viewmodels/XPathWorkspaceViewModel.h"
#include "presentation/views/Common.h"
#include "presentation/views/ExitDialog.h"
#include "presentation/widgets/Icons.h"
#include "presentation/widgets/SpinBoxTextInset.h"

#include "ui_XMLuvation.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QGuiApplication>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QScreen>
#include <QShortcut>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>

namespace xmluvation {

namespace {

const QString kXPathHelpUrl = QStringLiteral("https://www.w3schools.com/xml/xpath_syntax.asp");

// Sidebar pages (order of list_widget_navigation / stacked_pages) and the output tab each uses.
enum Page { PageExtract = 0, PageXmlTools = 1, PageCsvTools = 2, PageTable = 3 };

int outputTabForPage(int page)
{
    switch (page) {
    case PageExtract: return 0;
    case PageCsvTools: return 1;
    case PageXmlTools: return 2;
    default: return -1;
    }
}

const QString kGroupOnHelp = QStringLiteral(R"(
        | Header 1 | Header 2      |
        |------------------|-------------------|
        | Data...       | Match 1; Match 2; Match 3 |)");
const QString kGroupOffHelp = QStringLiteral(R"(
        | Header 1 | Header 2      |
        |------------------|-------------------|
        | Data...       | Match 1         |
        | Data...       | Match 2         |
        | Data...       | Match 3         |)");

} // namespace

MainWindow::MainWindow(MainViewModels vms, TaskRunner &runner, const QString &title, QWidget *parent)
    : QMainWindow(parent), m_ui(std::make_unique<Ui::MainWindow>()), m_vms(vms), m_runner(runner)
{
    m_ui->setupUi(this);
    setWindowTitle(title);

    setupWidgets();
    setupNavigation();
    setupExportOptions();
    bindWorkspace();
    bindExport();
    bindMenus();
    bindContextMenus();
    bindMessages();
    markUnportedPages();
    applySettings();
    restoreWindowState();
}

MainWindow::~MainWindow() = default;

// ------------------------------------------------------------------ setup

void MainWindow::setupWidgets()
{
    auto &ui = *m_ui;
    for (QWidget *w : {static_cast<QWidget *>(ui.button_find_next), static_cast<QWidget *>(ui.button_find_previous),
                       static_cast<QWidget *>(ui.button_abort_csv_export), static_cast<QWidget *>(ui.progressbar_main),
                       static_cast<QWidget *>(ui.label_file_processing),
                       static_cast<QWidget *>(ui.line_edit_xml_output_find_text)})
        w->hide();
    ui.frame_conversion_result->hide();
    ui.label_hex_error->hide();
    for (QWidget *w : {static_cast<QWidget *>(ui.list_widget_main_xpath_expressions),
                       static_cast<QWidget *>(ui.text_edit_xml_output), static_cast<QWidget *>(ui.text_edit_program_output),
                       static_cast<QWidget *>(ui.text_edit_csv_output), static_cast<QWidget *>(ui.text_edit_xml_tools_output)})
        w->setContextMenuPolicy(Qt::CustomContextMenu);

    auto *findShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_F), this);
    connect(findShortcut, &QShortcut::activated, this, &MainWindow::toggleFind);
    connect(ui.line_edit_xml_output_find_text, &QLineEdit::returnPressed, this, [this] {
        find(QGuiApplication::keyboardModifiers().testFlag(Qt::ShiftModifier));
    });
    ui.splitter_extract->setStretchFactor(0, 3);
    ui.splitter_extract->setStretchFactor(1, 2);
    resizeDocks({ui.dock_output}, {170}, Qt::Vertical);
}

void MainWindow::setupNavigation()
{
    auto &ui = *m_ui;
    // No Windows theme icon looks like a table or markup, so those are drawn in code. The
    // theme icons are wrapped so they keep their color on the selected item.
    QListWidget *nav = ui.list_widget_navigation;
    nav->item(PageTable)->setIcon(icons::table());
    nav->item(PageXmlTools)->setIcon(icons::code());
    for (int page : {int(PageExtract), int(PageCsvTools)})
        nav->item(page)->setIcon(icons::steady(nav->item(page)->icon()));
    connect(nav, &QListWidget::currentRowChanged, this, &MainWindow::showPage);
    for (int page : {int(PageExtract), int(PageXmlTools), int(PageCsvTools), int(PageTable)}) {
        auto *shortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+%1").arg(page + 1)), this);
        connect(shortcut, &QShortcut::activated, this, [nav, page] { nav->setCurrentRow(page); });
    }
    QAction *outputToggle = ui.dock_output->toggleViewAction();
    outputToggle->setText(QStringLiteral("Output panel"));
    outputToggle->setShortcut(QKeySequence(QStringLiteral("Ctrl+J")));
    ui.view_menu->addAction(outputToggle);
    QAction *clear = ui.view_menu->addAction(QStringLiteral("Clear output"));
    connect(clear, &QAction::triggered, this, &MainWindow::clearOutput);
    nav->setCurrentRow(PageExtract);
}

void MainWindow::setupExportOptions()
{
    // New in the C++ port: delimiter and BOM of the export CSV, as a "CSV format" row of
    // the Export card's form, below "Options" (that row has no room left).
    auto &ui = *m_ui;
    QWidget *card = ui.label_options->parentWidget();
    auto *label = new QLabel(QStringLiteral("CSV format"), card);
    label->setObjectName(QStringLiteral("label_export_csv_format"));
    label->setProperty("role", ui.label_options->property("role"));
    m_delimiterCombo = new QComboBox(card);
    m_delimiterCombo->setObjectName(QStringLiteral("combobox_export_delimiter"));
    m_delimiterCombo->addItem(QStringLiteral("Comma ( , )"), QStringLiteral(","));
    m_delimiterCombo->addItem(QStringLiteral("Semicolon ( ; )"), QStringLiteral(";"));
    m_delimiterCombo->addItem(QStringLiteral("Tab"), QStringLiteral("\t"));
    m_delimiterCombo->addItem(QStringLiteral("Pipe ( | )"), QStringLiteral("|"));
    m_delimiterCombo->setToolTip(QStringLiteral("Character that separates the columns of the CSV file."));
    label->setBuddy(m_delimiterCombo);

    m_bomCheck = new QCheckBox(QStringLiteral("Write UTF-8 BOM (for Excel)"), card);
    m_bomCheck->setObjectName(QStringLiteral("checkbox_export_bom"));
    m_bomCheck->setToolTip(QStringLiteral(
        "Start the file with a byte order mark, so Excel opens it as UTF-8 (umlauts display correctly)."));

    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    row->addWidget(m_delimiterCombo);
    row->addWidget(m_bomCheck);
    row->addStretch(1);
    int optionsRow = -1;
    QFormLayout::ItemRole role{};
    ui.layout_export_form->getWidgetPosition(ui.label_options, &optionsRow, &role);
    ui.layout_export_form->insertRow(optionsRow >= 0 ? optionsRow + 1 : -1, label, row);

    connect(m_delimiterCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        const QString value = m_delimiterCombo->currentData().toString();
        if (value.size() == 1)
            m_vms.settings->setExportCsvDelimiter(value.front());
    });
    connect(m_bomCheck, &QCheckBox::toggled, this, [this](bool on) { m_vms.settings->setExportCsvBom(on); });
}

void MainWindow::showPage(int page)
{
    if (page < 0)
        return;
    m_ui->stacked_pages->setCurrentIndex(page);
    if (const int tab = outputTabForPage(page); tab >= 0)
        m_ui->tab_widget_output->setCurrentIndex(tab);
}

void MainWindow::clearOutput()
{
    m_ui->text_edit_program_output->clear();
    m_ui->text_edit_csv_output->clear();
    m_ui->text_edit_xml_tools_output->clear();
}

void MainWindow::applySettings()
{
    auto &ui = *m_ui;
    SettingsViewModel &settings = *m_vms.settings;
    {
        const QSignalBlocker block(ui.checkbox_group_matches);
        ui.checkbox_group_matches->setChecked(settings.groupMatches());
    }
    {
        const QSignalBlocker block(m_delimiterCombo);
        const int index = m_delimiterCombo->findData(QString(settings.exportCsvDelimiter()));
        m_delimiterCombo->setCurrentIndex(index >= 0 ? index : 0);
    }
    {
        const QSignalBlocker block(m_bomCheck);
        m_bomCheck->setChecked(settings.exportCsvBom());
    }
    ui.prompt_on_exit_action->setChecked(settings.promptOnExit());
    applyTheme(settings.theme());
}

void MainWindow::applyTheme(const QString &key)
{
    const std::optional<QString> stylesheet = themes::loadStylesheet(key);
    if (!stylesheet) {
        QMessageBox::critical(this, QStringLiteral("Theme load error"),
                              QStringLiteral("Failed to load theme: %1").arg(key));
        return;
    }
    auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
    if (!app)
        return;
    themes::applyIconPalette(*app, key);
    // Before the style sheet: re-polishing applies the new theme's inset.
    SpinBoxTextInset::forApp(*app).setInset(themes::spinBoxTextInset(key));
    app->setStyleSheet(*stylesheet);
}

// ------------------------------------------------------------------ XPath workspace

void MainWindow::bindWorkspace()
{
    auto &ui = *m_ui;
    XPathWorkspaceViewModel *workspace = m_vms.workspace;

    auto criteria = [this] {
        auto &u = *m_ui;
        Operator op = Operator::Equals;
        if (u.radio_button_contains->isChecked())
            op = Operator::Contains;
        else if (u.radio_button_starts_with->isChecked())
            op = Operator::StartsWith;
        else if (u.radio_button_greater->isChecked())
            op = Operator::Greater;
        else if (u.radio_button_smaller->isChecked())
            op = Operator::Smaller;
        return BuildCriteria{u.combobox_tag_names->currentText(), u.combobox_tag_values->currentText(),
                             u.combobox_attribute_names->currentText(), u.combobox_attribute_values->currentText(), op};
    };

    connect(ui.button_browse_xml_folder, &QPushButton::clicked, this, [this] {
        browseFolderInto(this, QStringLiteral("Select directory that contains XML files"),
                         m_ui->line_edit_xml_folder_path_input);
    });
    connect(ui.button_build_xpath, &QPushButton::clicked, this, [workspace, criteria] {
        workspace->buildExpression(criteria());
    });
    connect(ui.button_add_xpath_to_list, &QPushButton::clicked, this, [this, workspace, criteria] {
        workspace->addExpressions(m_ui->line_edit_xpath_builder->text(), criteria());
    });
    connect(ui.button_find_next, &QPushButton::clicked, this, [this] { find(false); });
    connect(ui.button_find_previous, &QPushButton::clicked, this, [this] { find(true); });

    connect(workspace, &XPathWorkspaceViewModel::expressionsChanged, this, &MainWindow::showExpressions);
    connect(workspace, &XPathWorkspaceViewModel::headersTextChanged, ui.line_edit_csv_headers_input, &QLineEdit::setText);
    connect(workspace, &XPathWorkspaceViewModel::expressionInputChanged, ui.line_edit_xpath_builder, &QLineEdit::setText);
    connect(workspace, &XPathWorkspaceViewModel::recentChanged, this, &MainWindow::showRecent);
    connect(ui.line_edit_csv_headers_input, &QLineEdit::textChanged, workspace, &XPathWorkspaceViewModel::setHeadersText);
    showRecent(workspace->recent());
}

void MainWindow::showExpressions(const QStringList &expressions)
{
    m_ui->list_widget_main_xpath_expressions->clear();
    m_ui->list_widget_main_xpath_expressions->addItems(expressions);
}

void MainWindow::showRecent(const QStringList &expressions)
{
    QMenu *menu = m_ui->recent_xpath_expressions_menu;
    menu->clear();
    for (const QString &expression : expressions) {
        QAction *action = menu->addAction(expression);
        connect(action, &QAction::triggered, this, [this, expression] { m_vms.workspace->useRecent(expression); });
    }
}

void MainWindow::toggleFind()
{
    auto &ui = *m_ui;
    const bool show = ui.line_edit_xml_output_find_text->isHidden();
    ui.line_edit_xml_output_find_text->setVisible(show);
    ui.button_find_next->setVisible(show);
    ui.button_find_previous->setVisible(show);
    if (show)
        ui.line_edit_xml_output_find_text->setFocus();
    else
        ui.line_edit_xml_output_find_text->clear();
}

void MainWindow::find(bool backward)
{
    const QString text = m_ui->line_edit_xml_output_find_text->text();
    if (text.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Find text input is empty"),
                                 QStringLiteral("No text has been entered for search criteria."));
        return;
    }
    m_ui->text_edit_xml_output->find(text, backward ? QTextDocument::FindBackward : QTextDocument::FindFlags());
}

// ------------------------------------------------------------------ export

void MainWindow::bindExport()
{
    auto &ui = *m_ui;
    ExportViewModel *exporter = m_vms.exporter;
    connect(ui.button_browse_csv, &QPushButton::clicked, this, [this] {
        browseSaveFileInto(this, QStringLiteral("Save as"), m_ui->line_edit_csv_output_path,
                           QStringLiteral("CSV File (*.csv)"),
                           QStringLiteral("Evaluation_%1.csv")
                               .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy.MM.dd_HHmm"))));
    });
    connect(ui.button_start_csv_export, &QPushButton::clicked, this, [this, exporter] {
        auto &u = *m_ui;
        CsvOptions csv;
        const QString delimiter = m_delimiterCombo->currentData().toString();
        csv.delimiter = delimiter.size() == 1 ? delimiter.front() : QChar(u',');
        csv.bom = m_bomCheck->isChecked();
        exporter->start(u.line_edit_xml_folder_path_input->text(), u.line_edit_csv_output_path->text(),
                        u.line_edit_csv_headers_input->text(), m_vms.workspace->expressions(),
                        u.checkbox_group_matches->isChecked(), csv);
    });
    connect(ui.button_abort_csv_export, &QPushButton::clicked, exporter, &ExportViewModel::cancel);
    connect(ui.button_pass_csv_to_converter, &QLabel::linkActivated, this, &MainWindow::passCsvToConverter);
    connect(ui.line_edit_xml_folder_path_input, &QLineEdit::textChanged, exporter, &ExportViewModel::folderChanged);
    connect(ui.checkbox_group_matches, &QCheckBox::toggled, this, &MainWindow::groupMatchesToggled);

    connect(exporter, &ExportViewModel::runningChanged, this, &MainWindow::setExporting);
    connect(exporter, &ExportViewModel::progressChanged, ui.progressbar_main, &QProgressBar::setValue);
    connect(exporter, &ExportViewModel::statusChanged, ui.label_file_processing, &QLabel::setText);
    connect(exporter, &ExportViewModel::folderCountChanged, ui.statusbar_xml_files_count, &QLabel::setText);
}

void MainWindow::setExporting(bool exporting)
{
    auto &ui = *m_ui;
    ui.button_start_csv_export->setVisible(!exporting);
    ui.button_abort_csv_export->setVisible(exporting);
    ui.progressbar_main->setVisible(exporting);
    ui.label_file_processing->setVisible(exporting);
    for (QWidget *w : {static_cast<QWidget *>(ui.button_browse_xml_folder), static_cast<QWidget *>(ui.button_read_xml),
                       static_cast<QWidget *>(ui.button_build_xpath), static_cast<QWidget *>(ui.button_add_xpath_to_list),
                       static_cast<QWidget *>(ui.button_browse_csv),
                       static_cast<QWidget *>(ui.button_browse_csv_conversion_path_input),
                       static_cast<QWidget *>(ui.button_start_csv_export), static_cast<QWidget *>(m_delimiterCombo),
                       static_cast<QWidget *>(m_bomCheck), static_cast<QWidget *>(ui.checkbox_group_matches)})
        w->setDisabled(exporting);
    ui.line_edit_xml_folder_path_input->setReadOnly(exporting);
    ui.line_edit_csv_output_path->setReadOnly(exporting);
}

void MainWindow::groupMatchesToggled(bool checked)
{
    m_vms.settings->setGroupMatches(checked);
    if (checked)
        m_ui->text_edit_program_output->setText(
            QStringLiteral("Group Matches is enabled. All matches for each XPath expression will be grouped "
                           "together in the CSV output.\n")
            + kGroupOnHelp);
    else
        m_ui->text_edit_program_output->setText(
            QStringLiteral("Group Matches is disabled. Each match will be listed separately in the CSV output.\n")
            + kGroupOffHelp);
}

void MainWindow::passCsvToConverter()
{
    auto &ui = *m_ui;
    if (ui.line_edit_csv_output_path->text().isEmpty()) {
        QMessageBox::information(this, QStringLiteral("CSV output not set"),
                                 QStringLiteral("No CSV output for exporting has been set.\n"
                                                "Cannot copy path to CSV converter input field."));
        return;
    }
    ui.line_edit_csv_conversion_path_input->setText(ui.line_edit_csv_output_path->text());
    ui.list_widget_navigation->setCurrentRow(PageCsvTools);
}

// ------------------------------------------------------------------ menus

void MainWindow::bindMenus()
{
    auto &ui = *m_ui;
    connect(ui.exit_action, &QAction::triggered, this, &QWidget::close);
    connect(ui.open_input_action, &QAction::triggered, this,
            [this] { openFolder(m_ui->line_edit_xml_folder_path_input->text()); });
    connect(ui.open_output_action, &QAction::triggered, this, [this] {
        openParentFolder(m_ui->line_edit_csv_output_path->text(),
                         QStringLiteral("Missing output path: Could not open output directory, please set a valid "
                                        "output path first."));
    });
    connect(ui.open_csv_conversion_input_action, &QAction::triggered, this, [this] {
        openParentFolder(m_ui->line_edit_csv_conversion_path_input->text(),
                         QStringLiteral("Missing input path: Could not open CSV conversion input directory, please "
                                        "set a valid input path first."));
    });
    connect(ui.clear_recent_xpath_expressions_action, &QAction::triggered, this, [this] {
        if (askYesNo(this, QStringLiteral("Clear Recent XPath Expressions?"),
                     QStringLiteral("Are you sure you want to clear all recent XPath expressions?")))
            m_vms.workspace->clearRecent();
    });
    connect(ui.xpath_help_action, &QAction::triggered, this,
            [] { QDesktopServices::openUrl(QUrl(kXPathHelpUrl)); });
    connect(ui.prompt_on_exit_action, &QAction::toggled, this,
            [this](bool on) { m_vms.settings->setPromptOnExit(on); });

    auto *previewLimit = new QAction(QStringLiteral("XML Preview Size Limit..."), this);
    previewLimit->setStatusTip(QStringLiteral("Largest XML file whose full text is shown in the XML output"));
    connect(previewLimit, &QAction::triggered, this, &MainWindow::askPreviewLimit);
    ui.settings_menu->addSeparator();
    ui.settings_menu->addAction(previewLimit);

    buildThemeMenu();
    connect(m_vms.settings, &SettingsViewModel::themeChanged, this, &MainWindow::applyTheme);
}

void MainWindow::buildThemeMenu()
{
    QMenu *menu = m_ui->theme_menu;
    menu->clear();
    for (const auto &[key, path] : themes::all()) {
        QAction *action = menu->addAction(themes::label(key));
        connect(action, &QAction::triggered, this, [this, key] { m_vms.settings->setTheme(key); });
        if (key == u"light_theme_default")
            menu->addSeparator();
    }
}

void MainWindow::openFolder(const QString &folder)
{
    if (!openPath(folder))
        m_ui->text_edit_program_output->setText(
            QStringLiteral("Invalid or missing path: Could not open directory: %1").arg(folder));
}

void MainWindow::openParentFolder(const QString &filePath, const QString &missingMessage)
{
    if (filePath.isEmpty()) {
        m_ui->text_edit_program_output->setText(missingMessage);
        return;
    }
    openFolder(QFileInfo(filePath).absolutePath());
}

void MainWindow::askPreviewLimit()
{
    bool ok = false;
    const int value = QInputDialog::getInt(
        this, QStringLiteral("XML Preview Size Limit"),
        QStringLiteral("Show the full, formatted text of XML files up to this size (MB).\n"
                       "Larger files show only their beginning; tag and attribute lists\n"
                       "always cover the whole file."),
        m_vms.settings->previewLimitMb(), 1, kMaxPreviewLimitMb, 1, &ok);
    if (ok)
        m_vms.settings->setPreviewLimitMb(value);
}

// ------------------------------------------------------------------ context menus

void MainWindow::runMenu(QWidget *widget, const QPoint &pos,
                         const QList<std::pair<QString, std::function<void()>>> &entries)
{
    QMenu menu(this);
    QHash<QAction *, std::function<void()>> actions;
    for (const auto &[text, fn] : entries) {
        if (text.isEmpty())
            menu.addSeparator();
        else
            actions.insert(menu.addAction(text), fn);
    }
    QAction *chosen = menu.exec(widget->mapToGlobal(pos));
    if (chosen && actions.contains(chosen))
        actions.value(chosen)();
}

void MainWindow::bindContextMenus()
{
    auto &ui = *m_ui;
    connect(ui.list_widget_main_xpath_expressions, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QListWidget *list = m_ui->list_widget_main_xpath_expressions;
        runMenu(list, pos,
                {{QStringLiteral("Remove Selected"), [this, list] { m_vms.workspace->removeAt(list->currentRow()); }},
                 {QStringLiteral("Remove All"), [this] { m_vms.workspace->removeAll(); }}});
    });
    connect(ui.text_edit_xml_output, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QPlainTextEdit *edit = m_ui->text_edit_xml_output;
        runMenu(edit, pos,
                {{QStringLiteral("Copy"), [edit] { edit->copy(); }},
                 {QStringLiteral("Select All"), [edit] { edit->selectAll(); }},
                 {QString(), {}},
                 {QStringLiteral("Find\tCtrl+F"), [this] { toggleFind(); }}});
    });
    for (QTextEdit *edit : {ui.text_edit_program_output, ui.text_edit_csv_output, ui.text_edit_xml_tools_output}) {
        connect(edit, &QWidget::customContextMenuRequested, this, [this, edit](const QPoint &pos) {
            runMenu(edit, pos,
                    {{QStringLiteral("Copy"), [edit] { edit->copy(); }},
                     {QStringLiteral("Select All"), [edit] { edit->selectAll(); }},
                     {QString(), {}},
                     {QStringLiteral("Clear"), [edit] { edit->clear(); }}});
        });
    }
}

// ------------------------------------------------------------------ messages

void MainWindow::bindMessages()
{
    QTextEdit *output = m_ui->text_edit_program_output;
    for (ViewModel *vm : {static_cast<ViewModel *>(m_vms.settings), static_cast<ViewModel *>(m_vms.workspace),
                          static_cast<ViewModel *>(m_vms.exporter)}) {
        connectNotifications(this, vm);
        connect(vm, &ViewModel::logAppended, output, &QTextEdit::append);
        connect(vm, &ViewModel::logReplaced, output, &QTextEdit::setText);
    }
}

void MainWindow::markUnportedPages()
{
    // Features of later milestones: keep the layout identical, but say plainly that the
    // C++ build does not run them yet instead of silently doing nothing.
    auto &ui = *m_ui;
    const QString notPorted = QStringLiteral("Not available in the C++ build yet.");
    for (QMenu *menu : {ui.paths_menu, ui.menu_autofill}) {
        menu->clear();
        menu->addAction(notPorted)->setEnabled(false);
    }
    for (QAction *action : {ui.open_paths_manager, ui.open_pre_built_xpaths_manager_action}) {
        action->setEnabled(false);
        action->setStatusTip(notPorted);
    }
    ui.button_read_xml->setToolTip(notPorted + QStringLiteral(" (XML inspector: milestone M2)"));
    ui.button_read_xml->setEnabled(false);
    ui.text_edit_csv_output->setPlainText(
        QStringLiteral("CSV tools are not available in the C++ build yet (milestone M4)."));
    ui.text_edit_xml_tools_output->setPlainText(
        QStringLiteral("XML tools are not available in the C++ build yet (milestone M5)."));
}

// ------------------------------------------------------------------ window state / exit

void MainWindow::restoreWindowState()
{
    const QByteArray geometry = m_vms.settings->windowGeometry();
    const QByteArray state = m_vms.settings->windowState();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);
    if (!state.isEmpty())
        restoreState(state);
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    const QRect available = screen->availableGeometry();
    const QRect frame = frameGeometry();
    if (!available.contains(frame)) {
        resize(std::min(frame.width(), available.width()), std::min(frame.height(), available.height()));
        move(std::max(available.left(), std::min(frame.left(), available.right() - width())),
             std::max(available.top(), std::min(frame.top(), available.bottom() - height())));
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_ui->prompt_on_exit_action->isChecked()) {
        ExitDialog dialog(this);
        if (dialog.exec() == QDialog::Rejected) {
            event->ignore();
            return;
        }
        if (dialog.dontAskAgain())
            m_ui->prompt_on_exit_action->setChecked(false);
    }
    m_vms.settings->saveWindowState(saveGeometry(), saveState());
    m_runner.shutdown();
    QMainWindow::closeEvent(event);
}

} // namespace xmluvation
