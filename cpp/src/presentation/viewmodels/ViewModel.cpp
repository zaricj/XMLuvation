#include "presentation/viewmodels/ViewModel.h"

#include "domain/Errors.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcViewModel, "xmluvation.viewmodel")

namespace xmluvation {

void ViewModel::info(const QString &title, const QString &message)
{
    Q_EMIT notify(Level::Info, title, message);
}

void ViewModel::warning(const QString &title, const QString &message)
{
    Q_EMIT notify(Level::Warning, title, message);
}

void ViewModel::critical(const QString &title, const QString &message)
{
    Q_EMIT notify(Level::Critical, title, message);
}

void ViewModel::reportError(std::exception_ptr error, const QString &fallbackTitle)
{
    try {
        std::rethrow_exception(error);
    } catch (const AppError &e) {
        if (e.isValidation())
            warning(e.title(), e.message());
        else
            critical(e.title(), e.message());
    } catch (const std::bad_alloc &) {
        qCCritical(lcViewModel).noquote() << fallbackTitle << ": out of memory";
        critical(fallbackTitle, QStringLiteral("MemoryError: not enough memory.\n\nDetails were written to the log file."));
    } catch (const std::exception &e) {
        qCCritical(lcViewModel).noquote() << fallbackTitle << ":" << e.what();
        critical(fallbackTitle, QStringLiteral("%1\n\nDetails were written to the log file.").arg(QString::fromUtf8(e.what())));
    } catch (...) {
        qCCritical(lcViewModel).noquote() << fallbackTitle << ": unknown exception";
        critical(fallbackTitle, QStringLiteral("Unknown error.\n\nDetails were written to the log file."));
    }
}

} // namespace xmluvation
