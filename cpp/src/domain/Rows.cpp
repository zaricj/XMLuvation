#include "domain/Rows.h"

#include <QHash>

#include <algorithm>

namespace xmluvation {

QString columnName(const QString &header, bool isValueColumn)
{
    return isValueColumn ? header : header + kMatchCountSuffix;
}

QStringList csvColumns(const QStringList &headers, const QList<bool> &valueFlags)
{
    Q_ASSERT(headers.size() == valueFlags.size());
    QStringList columns{kFilenameColumn};
    for (qsizetype i = 0; i < headers.size(); ++i) {
        const QString name = columnName(headers[i], valueFlags[i]);
        if (!columns.contains(name))
            columns.append(name);
    }
    return columns;
}

BuiltRows buildRows(const QString &fileStem, const QList<ColumnValues> &columns,
                    bool groupMatches, const QStringList &csvColumnNames)
{
    BuiltRows out;
    qint64 totalMatches = 0;
    qsizetype maxRows = 1;
    for (const ColumnValues &column : columns) {
        if (column.isValueColumn) {
            if (!column.values.isEmpty()) {
                totalMatches += column.matchTotal;
                maxRows = std::max(maxRows, column.values.size());
            }
        } else {
            totalMatches += column.matchTotal;
        }
    }
    if (totalMatches <= 0)
        return out;

    QHash<QString, qsizetype> indexOf;
    for (qsizetype i = 0; i < csvColumnNames.size(); ++i)
        indexOf.insert(csvColumnNames[i], i);
    QList<qsizetype> target;
    target.reserve(columns.size());
    for (const ColumnValues &column : columns)
        target.append(indexOf.value(columnName(column.header, column.isValueColumn), -1));

    const qsizetype rowCount = groupMatches ? 1 : maxRows;
    out.rows.reserve(rowCount);
    for (qsizetype rowIndex = 0; rowIndex < rowCount; ++rowIndex) {
        Row row(csvColumnNames.size());
        row[0] = fileStem;
        bool hasContent = false;
        for (qsizetype c = 0; c < columns.size(); ++c) {
            const ColumnValues &column = columns[c];
            QString cell;
            if (column.isValueColumn) {
                if (groupMatches) {
                    QStringList nonEmpty;
                    for (const QString &v : column.values)
                        if (!v.isEmpty())
                            nonEmpty.append(v);
                    cell = nonEmpty.join(QStringLiteral("; "));
                    hasContent = hasContent || !nonEmpty.isEmpty();
                } else if (rowIndex < column.values.size()) {
                    cell = column.values[rowIndex];
                    hasContent = hasContent || !cell.isEmpty();
                }
            } else {
                const bool firstRow = rowIndex == 0 && column.matchTotal > 0;
                if (firstRow)
                    cell = QString::number(column.matchTotal);
                hasContent = hasContent || firstRow;
            }
            if (target[c] >= 0)
                row[target[c]] = cell;
        }
        if (hasContent || groupMatches)
            out.rows.append(std::move(row));
    }
    out.totalMatches = totalMatches;
    return out;
}

} // namespace xmluvation
