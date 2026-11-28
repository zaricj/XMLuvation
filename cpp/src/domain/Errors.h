#pragma once
// Domain and application error types (port of domain/errors.py).
//
// Each error carries a short title for a dialog caption and a user-facing message.
// Technical details belong in the log, not in these messages.

#include <QString>

#include <exception>
#include <string>

namespace xmluvation {

/// Base class for expected, user-actionable failures.
class AppError : public std::exception {
public:
    enum class Kind { Generic, Validation, InvalidXPath, XmlParse, OutputFile, CsvRead };

    explicit AppError(QString message, QString title = {}, Kind kind = Kind::Generic)
        : m_message(std::move(message)),
          m_title(title.isEmpty() ? defaultTitle(kind) : std::move(title)),
          m_kind(kind),
          m_what(m_message.toStdString())
    {
    }

    const QString &message() const noexcept { return m_message; }
    const QString &title() const noexcept { return m_title; }
    Kind kind() const noexcept { return m_kind; }
    /// Validation problems are shown as warnings, everything else as critical errors.
    bool isValidation() const noexcept
    {
        return m_kind == Kind::Validation || m_kind == Kind::InvalidXPath;
    }
    const char *what() const noexcept override { return m_what.c_str(); }

    static QString defaultTitle(Kind kind)
    {
        switch (kind) {
        case Kind::Validation: return QStringLiteral("Invalid input");
        case Kind::InvalidXPath: return QStringLiteral("XPathSyntaxError");
        case Kind::XmlParse: return QStringLiteral("Could not parse XML file");
        case Kind::OutputFile: return QStringLiteral("Cannot write output file");
        case Kind::CsvRead: return QStringLiteral("CSV Reading Error");
        case Kind::Generic: break;
        }
        return QStringLiteral("Error");
    }

private:
    QString m_message;
    QString m_title;
    Kind m_kind;
    std::string m_what;
};

inline AppError ValidationError(const QString &message, const QString &title = {})
{
    return AppError(message, title, AppError::Kind::Validation);
}

inline AppError InvalidXPathError(const QString &expression, const QString &detail)
{
    return AppError(QStringLiteral("XPath syntax error: %1\n\nExpression: %2").arg(detail, expression),
                    {}, AppError::Kind::InvalidXPath);
}

inline AppError XmlParseError(const QString &message, const QString &title = {})
{
    return AppError(message, title, AppError::Kind::XmlParse);
}

inline AppError OutputFileError(const QString &message, const QString &title = {})
{
    return AppError(message, title, AppError::Kind::OutputFile);
}

inline AppError CsvReadError(const QString &message, const QString &title = {})
{
    return AppError(message, title, AppError::Kind::CsvRead);
}

/// Thrown inside a running task when the user requested cancellation.
class Cancelled : public std::exception {
public:
    const char *what() const noexcept override { return "cancelled"; }
};

} // namespace xmluvation
