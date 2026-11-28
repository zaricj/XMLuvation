#pragma once
// Streaming RFC 4180 CSV writer with the exact quoting of Python's csv module
// (QUOTE_MINIMAL, doublequote=True, lineterminator="\r\n").
//
// A field is quoted when it contains the delimiter, '"', '\r' or '\n'; '"' is doubled.
// Like Python, a record that consists of one empty field is written as `""` so that it
// cannot be mistaken for an empty line.

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QStringList>

#include <memory>

namespace xmluvation {

struct CsvDialect {
    QChar delimiter = u',';
    enum class Encoding { Utf8, Latin1 } encoding = Encoding::Utf8;
    bool bom = false; ///< UTF-8 BOM at the start of the file (ignored for Latin-1)
};

/// Append one CSV record (with CRLF) to `out`. Exposed for tests and for writers that
/// manage their own device.
void appendCsvRecord(QByteArray &out, const QStringList &fields, const CsvDialect &dialect);

class CsvWriter {
public:
    /// Opens `path` for writing (truncating). Throws OutputFileError on failure.
    CsvWriter(const QString &path, CsvDialect dialect);
    ~CsvWriter();
    CsvWriter(const CsvWriter &) = delete;
    CsvWriter &operator=(const CsvWriter &) = delete;

    /// Buffered: data reaches the file in ~1 MiB blocks. Throws OutputFileError.
    void writeRow(const QStringList &fields);
    /// Flush and close. Throws OutputFileError. Called by the destructor (without throwing).
    void close();

private:
    void flushBuffer();

    QFile m_file;
    CsvDialect m_dialect;
    QByteArray m_buffer;
    bool m_failed = false;
};

} // namespace xmluvation
