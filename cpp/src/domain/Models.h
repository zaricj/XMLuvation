#pragma once
// Domain value objects (port of domain/models.py).

#include <QString>
#include <QStringList>
#include <QList>
#include <QMetaType>

#include <cstdint>

namespace xmluvation {

/// Comparison used by the XPath builder for tag values and attribute values.
enum class Operator { Equals, Contains, StartsWith, Greater, Smaller };

/// Selections from the XPath builder. Empty strings mean "not selected".
struct BuildCriteria {
    QString tag;
    QString tagValue;
    QString attribute;
    QString attributeValue;
    Operator op = Operator::Equals;

    BuildCriteria normalized() const;
};

/// Values extracted from one XML file for one XPath column.
///
/// `isValueColumn` is true for XPaths that select strings (attributes or `text()`); those
/// produce one CSV cell per match. Other XPaths produce a single match count.
struct ColumnValues {
    QString header;
    bool isValueColumn = false;
    QStringList values;
    qint64 matchTotal = 0;
};

/// How the main export writes its CSV file. Defaults match the Python application
/// (comma, UTF-8 without BOM, CRLF).
struct CsvOptions {
    QChar delimiter = u',';
    bool bom = false;
};

/// Everything needed to run an XPath search over a folder and write a CSV file.
struct ExportSpec {
    QString folder;
    QStringList xpaths;
    QStringList headers;
    QString output;
    bool groupMatches = false;
    int maxWorkers = 1;
    CsvOptions csv;
};

struct FileError {
    QString fileName;
    QString message;
};

struct ExportResult {
    QString output;
    qint64 totalFiles = 0;
    qint64 processedFiles = 0;
    qint64 filesWithMatches = 0;
    qint64 totalMatches = 0;
    qint64 rowsWritten = 0;
    double elapsedSeconds = 0.0;
    bool cancelled = false;
    QList<FileError> errors;
};

/// A named set of XPath expressions with their CSV headers ("autofill").
struct XPathPreset {
    QString name;
    QStringList xpaths;
    QStringList headers;
};

} // namespace xmluvation

Q_DECLARE_METATYPE(xmluvation::ExportResult)
