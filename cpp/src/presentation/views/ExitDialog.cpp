#include "presentation/views/ExitDialog.h"

#include "ui_ExitDialogBox.h"

namespace xmluvation {

ExitDialog::ExitDialog(QWidget *parent) : QDialog(parent), m_ui(std::make_unique<Ui::ExitAppDialog>())
{
    m_ui->setupUi(this);
}

ExitDialog::~ExitDialog() = default;

bool ExitDialog::dontAskAgain() const
{
    return m_ui->check_box_dont_ask_again->isChecked();
}

} // namespace xmluvation
