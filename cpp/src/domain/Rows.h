#pragma once
// Turn per-file XPath results into CSV rows (port of domain/rows.py).
//
// Rows are positional: `Row[i]` is the cell of `columns[i]` as returned by csvColumns().
// A value is placed by column *name* (later columns of the same name overwrite earlier
// ones, exactly like the Python dict rows), so cells can never shift between columns.

#include "domain/Models.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace xmluvation {

inline const QString kFilenameColumn = QStringLiteral("Filename");
inline const QString kMatchCountSuffix = QStringLiteral(" Match Count");

using Row = QStringList;

/// CSV column name: value XPaths use the header, other XPaths report a match count.
QString columnName(const QString &header, bool isValueColumn);

/// "Filename" followed by one column per header (duplicate names collapse into one).
QStringList csvColumns(const QStringList &headers, const QList<bool> &valueFlags);

struct BuiltRows {
    QList<Row> rows;
    qint64 totalMatches = 0;
};

/// Build CSV rows for one file.
///
/// * Grouped: one row per file, multiple matches joined with "; ".
/// * Ungrouped: one row per match index; shorter columns are padded with "".
/// * Count columns only fill the first row.
/// * Files without any match produce no rows.
BuiltRows buildRows(const QString &fileStem, const QList<ColumnValues> &columns,
                    bool groupMatches, const QStringList &csvColumnNames);

} // namespace xmluvation
