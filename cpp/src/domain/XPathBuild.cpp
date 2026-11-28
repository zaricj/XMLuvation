#include "domain/XPathBuild.h"

#include "domain/PyText.h"

#include <QLocale>
#include <QStringList>

#include <cmath>

namespace xmluvation {

BuildCriteria BuildCriteria::normalized() const
{
    return {py::strip(tag), py::strip(tagValue), py::strip(attribute), py::strip(attributeValue), op};
}

QString xpathLiteral(const QString &value)
{
    if (!value.contains(u'\''))
        return u'\'' + value + u'\'';
    if (!value.contains(u'"'))
        return u'"' + value + u'"';
    const QStringList parts = py::split(value, u'\'');
    QStringList pieces;
    for (qsizetype i = 0; i < parts.size(); ++i) {
        if (!parts[i].isEmpty())
            pieces.append(u'\'' + parts[i] + u'\'');
        if (i < parts.size() - 1)
            pieces.append(QStringLiteral("\"'\""));
    }
    return QStringLiteral("concat(%1)").arg(pieces.join(QStringLiteral(", ")));
}

namespace {

bool isNumber(const QString &value)
{
    // Python: math.isfinite(float(value)). float() accepts surrounding whitespace.
    bool ok = false;
    const double d = QLocale::c().toDouble(py::strip(value), &ok);
    return ok && std::isfinite(d);
}

QString comparisonOperand(const QString &value)
{
    // Numbers stay unquoted so XPath compares numerically (the legacy behaviour);
    // anything else is quoted so it cannot be misread as a path expression.
    return isNumber(value) ? value : xpathLiteral(value);
}

QString predicate(const QString &subject, const QString &value, Operator op)
{
    switch (op) {
    case Operator::Contains:
        return QStringLiteral("contains(%1, %2)").arg(subject, xpathLiteral(value));
    case Operator::StartsWith:
        return QStringLiteral("starts-with(%1, %2)").arg(subject, xpathLiteral(value));
    case Operator::Greater:
        return QStringLiteral("%1 > %2").arg(subject, comparisonOperand(value));
    case Operator::Smaller:
        return QStringLiteral("%1 < %2").arg(subject, comparisonOperand(value));
    case Operator::Equals:
        break;
    }
    return QStringLiteral("%1=%2").arg(subject, xpathLiteral(value));
}

} // namespace

QString buildXPath(const BuildCriteria &criteria)
{
    const BuildCriteria c = criteria.normalized();
    if (c.tag.isEmpty())
        return {};

    QStringList predicates;
    if (!c.tagValue.isEmpty())
        predicates.append(predicate(QStringLiteral("text()"), c.tagValue, c.op));
    if (!c.attribute.isEmpty()) {
        if (!c.attributeValue.isEmpty())
            predicates.append(predicate(u'@' + c.attribute, c.attributeValue, c.op));
        else
            predicates.append(u'@' + c.attribute);
    }

    QString xpath = QStringLiteral("//") + c.tag;
    if (!predicates.isEmpty())
        xpath += u'[' + predicates.join(QStringLiteral(" and ")) + u']';

    if (!c.attribute.isEmpty() && c.attributeValue.isEmpty() && c.tagValue.isEmpty())
        xpath += QStringLiteral("/@") + c.attribute;
    else if (c.attribute.isEmpty() && c.tagValue.isEmpty())
        xpath += QStringLiteral("/text()");
    return xpath;
}

} // namespace xmluvation
