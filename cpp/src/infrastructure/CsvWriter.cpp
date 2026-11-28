#include "infrastructure/CsvWriter.h"

#include "domain/Errors.h"

#include <QDir>
#include <QFileInfo>

namespace xmluvation {

namespace {

constexpr qsizetype kFlushThreshold = 1 << 20;

QByteArray encode(const QString &text, CsvDialect::Encoding encoding)
{
    if (encoding == CsvDialect::Encoding::Latin1) {
        // Python's latin-1 codec raises on unencodable characters; replacing with '?'
        // keeps the export running. Only derived files of Latin-1 sources use this.
        QByteArray bytes = text.toLatin1();
        return bytes;
    }
    return text.toUtf8();
}

bool needsQuotes(const QString &field, QChar delimiter)
{
    for (QChar ch : field)
        if (ch == delimiter || ch == u'"' || ch == u'\r' || ch == u'\n')
            return true;
    return false;
}

QString nativePath(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

} // namespace

void appendCsvRecord(QByteArray &out, const QStringList &fields, const CsvDialect &dialect)
{
    const QByteArray delimiter = encode(QString(dialect.delimiter), dialect.encoding);
    if (fields.size() == 1 && fields.front().isEmpty()) {
        out += "\"\"\r\n";
        return;
    }
    for (qsizetype i = 0; i < fields.size(); ++i) {
        if (i > 0)
            out += delimiter;
        const QString &field = fields[i];
        if (needsQuotes(field, dialect.delimiter)) {
            QString quoted = field;
            quoted.replace(u'"', QStringLiteral("\"\""));
            out += '"';
            out += encode(quoted, dialect.encoding);
            out += '"';
        } else {
            out += encode(field, dialect.encoding);
        }
    }
    out += "\r\n";
}

CsvWriter::CsvWriter(const QString &path, CsvDialect dialect)
    : m_file(path), m_dialect(dialect)
{
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath()))
        throw OutputFileError(QStringLiteral("Cannot write %1: cannot create the folder.")
                                  .arg(nativePath(path)));
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const auto error = m_file.error();
        const bool locked = error == QFileDevice::PermissionsError
            || (error == QFileDevice::OpenError && info.exists());
        if (locked)
            throw OutputFileError(
                QStringLiteral("Cannot write %1.\nIs the file open in another program (e.g. Excel)?")
                    .arg(nativePath(path)));
        throw OutputFileError(
            QStringLiteral("Cannot write %1: %2").arg(nativePath(path), m_file.errorString()));
    }
    m_buffer.reserve(kFlushThreshold + 64 * 1024);
    if (m_dialect.bom && m_dialect.encoding == CsvDialect::Encoding::Utf8)
        m_buffer += "\xEF\xBB\xBF";
}

CsvWriter::~CsvWriter()
{
    try {
        close();
    } catch (...) {
        // Destructors must not throw; callers that care call close() themselves.
    }
}

void CsvWriter::writeRow(const QStringList &fields)
{
    appendCsvRecord(m_buffer, fields, m_dialect);
    if (m_buffer.size() >= kFlushThreshold)
        flushBuffer();
}

void CsvWriter::flushBuffer()
{
    if (m_buffer.isEmpty() || m_failed)
        return;
    const qint64 written = m_file.write(m_buffer);
    if (written != m_buffer.size()) {
        m_failed = true;
        throw OutputFileError(QStringLiteral("Writing %1 failed: %2")
                                  .arg(nativePath(m_file.fileName()), m_file.errorString()));
    }
    m_buffer.clear();
}

void CsvWriter::close()
{
    if (!m_file.isOpen())
        return;
    flushBuffer();
    m_file.close();
    if (m_file.error() != QFileDevice::NoError && !m_failed) {
        m_failed = true;
        throw OutputFileError(QStringLiteral("Writing %1 failed: %2")
                                  .arg(nativePath(m_file.fileName()), m_file.errorString()));
    }
}

} // namespace xmluvation
