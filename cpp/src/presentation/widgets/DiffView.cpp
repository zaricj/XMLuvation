#include "presentation/widgets/DiffView.h"

#include <QLabel>
#include <QVBoxLayout>

DiffView::DiffView(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *label = new QLabel(QStringLiteral("Side-by-side comparison is not available in this build yet."), this);
    label->setAlignment(Qt::AlignCenter);
    label->setProperty("role", QStringLiteral("hint"));
    layout->addWidget(label);
}
