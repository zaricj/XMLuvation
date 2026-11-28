#include "presentation/widgets/SpinBoxTextInset.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QEvent>
#include <QLineEdit>

#include <algorithm>

namespace xmluvation {

namespace {
const QString kEditorName = QStringLiteral("qt_spinbox_lineedit");
const QString kObjectName = QStringLiteral("spin_box_text_inset");
} // namespace

SpinBoxTextInset &SpinBoxTextInset::forApp(QApplication &app)
{
    if (auto *existing = app.findChild<SpinBoxTextInset *>(kObjectName, Qt::FindDirectChildrenOnly))
        return *existing;
    auto *instance = new SpinBoxTextInset(&app);
    instance->setObjectName(kObjectName);
    app.installEventFilter(instance);
    return *instance;
}

void SpinBoxTextInset::setInset(int inset)
{
    m_inset = std::max(0, inset);
    for (QWidget *widget : QApplication::allWidgets())
        if (auto *spin = qobject_cast<QAbstractSpinBox *>(widget))
            apply(spin);
}

void SpinBoxTextInset::apply(QAbstractSpinBox *spin) const
{
    auto *editor = spin->findChild<QLineEdit *>(kEditorName);
    if (!editor)
        return;
    const int margin = std::max(0, m_inset - editor->x());
    if (editor->textMargins().left() != margin)
        editor->setTextMargins(margin, 0, margin, 0);
}

bool SpinBoxTextInset::eventFilter(QObject *watched, QEvent *event)
{
    const auto kind = event->type();
    if (kind == QEvent::Polish) {
        if (auto *spin = qobject_cast<QAbstractSpinBox *>(watched))
            apply(spin);
    } else if (kind == QEvent::Move || kind == QEvent::Resize) {
        if (auto *edit = qobject_cast<QLineEdit *>(watched); edit && edit->objectName() == kEditorName)
            if (auto *spin = qobject_cast<QAbstractSpinBox *>(edit->parent()))
                apply(spin);
    }
    return false;
}

} // namespace xmluvation
