#pragma once
// Side-by-side diff of two text files (port of widgets/diff_view.py).
//
// M1 placeholder: the XML/CSV compare tools that fill it arrive in milestone M5. The
// class exists now because XMLuvation.ui promotes a widget to it, and it already has
// the color properties the style sheets set (qproperty-removedLineColor, ...).
// Global namespace on purpose: style sheets select on the class name "DiffView".

#include <QColor>
#include <QWidget>

class DiffView : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QColor removedLineColor MEMBER m_removedLine)
    Q_PROPERTY(QColor removedTextColor MEMBER m_removedText)
    Q_PROPERTY(QColor addedLineColor MEMBER m_addedLine)
    Q_PROPERTY(QColor addedTextColor MEMBER m_addedText)
    Q_PROPERTY(QColor fillerColor MEMBER m_filler)
    Q_PROPERTY(QColor lineNumberColor MEMBER m_lineNumber)
public:
    explicit DiffView(QWidget *parent = nullptr);

private:
    QColor m_removedLine{0x5a, 0x1e, 0x24};
    QColor m_removedText{0x8a, 0x2c, 0x35};
    QColor m_addedLine{0x1e, 0x4a, 0x2c};
    QColor m_addedText{0x2c, 0x6e, 0x40};
    QColor m_filler{0x26, 0x29, 0x30};
    QColor m_lineNumber{0x6b, 0x71, 0x7c};
};
