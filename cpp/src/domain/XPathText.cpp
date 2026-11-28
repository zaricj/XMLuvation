#include "domain/XPathText.h"

#include "domain/PyText.h"
#include "domain/XPathBuild.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <limits>
#include <utility>

namespace xmluvation {

QStringList smartSplit(const QString &text)
{
    QStringList result;
    QString current;
    bool inSingle = false;
    bool inDouble = false;
    int depth = 0;
    for (QChar ch : text) {
        if (ch == u'\'' && !inDouble)
            inSingle = !inSingle;
        else if (ch == u'"' && !inSingle)
            inDouble = !inDouble;
        if (!inSingle && !inDouble) {
            if (ch == u'(' || ch == u'[')
                ++depth;
            else if (ch == u')' || ch == u']')
                --depth;
        }
        if (ch == u',' && !inSingle && !inDouble && depth == 0) {
            result.append(py::strip(current));
            current.clear();
        } else {
            current.append(ch);
        }
    }
    if (!current.isEmpty())
        result.append(py::strip(current));
    result.removeIf([](const QString &part) { return part.isEmpty(); });
    return result;
}

bool isValueXPath(const QString &xpath)
{
    // Python: re.search(r"/text\(\)\s*$") or re.search(r"/@[\w:-]+\s*$") on the stripped text.
    static const QRegularExpression textRe(QStringLiteral(R"(/text\(\)\s*$)"),
                                           QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression attrRe(QStringLiteral(R"(/@[\w:-]+\s*$)"),
                                           QRegularExpression::UseUnicodePropertiesOption);
    const QString stripped = py::strip(xpath);
    return textRe.match(stripped).hasMatch() || attrRe.match(stripped).hasMatch();
}

std::optional<RowAnchor> findRowAnchor(const QStringList &xpaths)
{
    if (xpaths.size() < 2)
        return std::nullopt;
    for (const QString &x : xpaths)
        if (x.contains(u'['))
            return std::nullopt;

    QList<QStringList> parts;
    parts.reserve(xpaths.size());
    qsizetype shortest = std::numeric_limits<qsizetype>::max();
    for (const QString &x : xpaths) {
        parts.append(py::split(py::strip(x), u'/'));
        shortest = std::min(shortest, parts.back().size());
    }
    QStringList common;
    for (qsizetype i = 0; i < shortest; ++i) {
        const QString &segment = parts.front()[i];
        bool same = true;
        for (const QStringList &p : parts)
            same = same && p[i] == segment;
        if (!same)
            break;
        common.append(segment);
    }
    const QString anchor = common.join(u'/');
    QString strippedAnchor = anchor;
    while (strippedAnchor.startsWith(u'/'))
        strippedAnchor.remove(0, 1);
    while (strippedAnchor.endsWith(u'/'))
        strippedAnchor.chop(1);
    if (strippedAnchor.isEmpty())
        return std::nullopt;
    for (const QStringList &p : parts)
        if (p.size() <= common.size())
            return std::nullopt;

    RowAnchor result{anchor, {}};
    for (qsizetype i = 0; i < xpaths.size(); ++i) {
        const QString rel = parts[i].mid(common.size()).join(u'/');
        if (rel.isEmpty() || rel.startsWith(u'/'))
            return std::nullopt;
        result.relative.insert(xpaths[i], rel);
    }
    return result;
}

QStringList parseHeaders(const QString &raw)
{
    QStringList headers;
    for (const QString &part : py::split(raw, u',')) {
        const QString h = py::strip(part);
        if (!h.isEmpty())
            headers.append(h);
    }
    return headers;
}

QStringList duplicateHeaders(const QStringList &headers)
{
    QSet<QString> seen;
    QStringList duplicates;
    for (const QString &h : headers) {
        if (seen.contains(h) && !duplicates.contains(h))
            duplicates.append(h);
        seen.insert(h);
    }
    return duplicates;
}

namespace {

QString headerFromCriteria(const BuildCriteria &c)
{
    const bool v = !c.tagValue.isEmpty();
    const bool a = !c.attribute.isEmpty();
    const bool av = !c.attributeValue.isEmpty();
    if (!v && !a && !av)
        return c.tag;
    if (v && !a && !av)
        return c.tag + u' ' + c.tagValue;
    if (!v && a && !av)
        return c.tag + QStringLiteral(" @") + c.attribute;
    if (!v && a && av)
        return c.tag + u' ' + c.attribute + u' ' + c.attributeValue;
    if (v && a && !av)
        return c.tag + u' ' + c.tagValue + u' ' + c.attribute;
    if (v && a && av)
        return c.tag + u' ' + c.tagValue + u' ' + c.attribute + u' ' + c.attributeValue;
    return QStringLiteral("Header"); // attribute value without attribute
}

QString headerFromXPath(const QString &xpath)
{
    const QStringList segments = py::split(py::strip(xpath), u'/');
    if (segments.size() < 2)
        return QStringLiteral("Header");
    const QString header = py::strip(segments[segments.size() - 2] + u' ' + segments.back());
    return header.isEmpty() ? QStringLiteral("Header") : header;
}

QString collapseWhitespace(const QString &text)
{
    // " ".join(text.split()) with Python's whitespace set.
    QStringList words;
    QString word;
    for (char32_t c : text.toUcs4()) {
        if (py::isSpace(c)) {
            if (!word.isEmpty())
                words.append(std::exchange(word, {}));
        } else {
            word += QString::fromUcs4(&c, 1);
        }
    }
    if (!word.isEmpty())
        words.append(word);
    return words.join(u' ');
}

} // namespace

QString generateHeader(const QString &xpath, const std::optional<BuildCriteria> &criteria,
                       const QStringList &existing)
{
    QString base;
    if (criteria && !criteria->tag.isEmpty() && buildXPath(*criteria) == py::strip(xpath))
        base = headerFromCriteria(criteria->normalized());
    else
        base = headerFromXPath(xpath);
    // Headers are stored comma-separated, so a generated header must not contain commas.
    base = collapseWhitespace(QString(base).replace(u',', u' '));
    if (base.isEmpty())
        base = QStringLiteral("Header");
    QSet<QString> taken;
    for (const QString &h : existing)
        taken.insert(py::strip(h));
    QString header = base;
    for (int counter = 2; taken.contains(header); ++counter)
        header = QStringLiteral("%1 (%2)").arg(base).arg(counter);
    return header;
}

} // namespace xmluvation
