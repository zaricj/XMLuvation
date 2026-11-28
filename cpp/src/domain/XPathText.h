#pragma once
// Text-level rules for XPath expressions and CSV headers (port of domain/xpath_text.py).

#include "domain/Models.h"

#include <QHash>
#include <QString>
#include <QStringList>

#include <optional>

namespace xmluvation {

/// Split comma-separated XPath expressions, ignoring commas inside quotes, () and [].
/// Empty parts are dropped.
QStringList smartSplit(const QString &text);

/// True if the XPath selects string values (`.../text()` or `.../@attr`).
bool isValueXPath(const QString &xpath);

/// Common element path of several XPaths, so each anchor element becomes one CSV row.
/// `relative` maps each original XPath to the path evaluated relative to the anchor.
struct RowAnchor {
    QString anchor;
    QHash<QString, QString> relative;
};

/// Common leading path of value XPaths (only for simple paths without predicates).
std::optional<RowAnchor> findRowAnchor(const QStringList &xpaths);

/// Split the comma-separated header input into trimmed, non-empty headers.
QStringList parseHeaders(const QString &raw);

QStringList duplicateHeaders(const QStringList &headers);

/// Suggest a CSV header for `xpath` that is not already in `existing`.
QString generateHeader(const QString &xpath, const std::optional<BuildCriteria> &criteria,
                       const QStringList &existing);

} // namespace xmluvation
