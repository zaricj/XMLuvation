#pragma once
// "Do you really want to quit?" with a "don't ask again" option (port of views/exit_dialog.py).

#include <QDialog>

#include <memory>

namespace Ui {
class ExitAppDialog;
}

namespace xmluvation {

class ExitDialog : public QDialog {
    Q_OBJECT
public:
    explicit ExitDialog(QWidget *parent = nullptr);
    ~ExitDialog() override;

    bool dontAskAgain() const;

private:
    std::unique_ptr<Ui::ExitAppDialog> m_ui;
};

} // namespace xmluvation
