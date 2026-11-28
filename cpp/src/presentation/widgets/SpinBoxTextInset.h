#pragma once
// Keep the number of every spin box inside its styled border (Qt 6.12 work-around;
// port of widgets/spin_box_inset.py).
//
// Qt 6.12 lays out the text field of a style-sheet-styled spin box at the box's left
// edge, ignoring the left border and padding. This application-wide event filter adds
// text margins of (theme inset - where Qt placed the editor), so a fixed Qt adds nothing.

#include <QObject>

class QAbstractSpinBox;
class QApplication;

namespace xmluvation {

class SpinBoxTextInset : public QObject {
    Q_OBJECT
public:
    /// The application's one instance, installed as an event filter on first use.
    static SpinBoxTextInset &forApp(QApplication &app);

    int inset() const { return m_inset; }
    /// Use `inset` px (the theme's left border + padding) for all spin boxes.
    void setInset(int inset);
    void apply(QAbstractSpinBox *spin) const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    using QObject::QObject;
    int m_inset = 0;
};

} // namespace xmluvation
