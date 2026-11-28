#include "app/Logging.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QThread>

#include <cstdio>
#include <exception>
#include <mutex>

namespace xmluvation {

namespace {

constexpr qint64 kMaxBytes = 1'000'000;
constexpr int kBackups = 3;

std::mutex g_mutex;
QFile *g_file = nullptr;
QString g_path;
QString g_logFileForDialog;

const char *levelName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg: return "DEBUG  ";
    case QtInfoMsg: return "INFO   ";
    case QtWarningMsg: return "WARNING";
    case QtCriticalMsg: return "ERROR  ";
    case QtFatalMsg: return "CRITICAL";
    }
    return "INFO   ";
}

void rotate()
{
    g_file->close();
    QFile::remove(g_path + QStringLiteral(".%1").arg(kBackups));
    for (int i = kBackups - 1; i >= 1; --i)
        QFile::rename(g_path + QStringLiteral(".%1").arg(i), g_path + QStringLiteral(".%1").arg(i + 1));
    QFile::rename(g_path, g_path + QStringLiteral(".1"));
    if (!g_file->open(QIODevice::WriteOnly | QIODevice::Append))
        std::fputs("xmluvation: cannot reopen the log file after rotation\n", stderr);
}

void handler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    const QString threadName = QThread::currentThread()->objectName().isEmpty()
        ? (QThread::isMainThread() ? QStringLiteral("MainThread")
                                   : QStringLiteral("Thread-%1").arg(quintptr(QThread::currentThreadId())))
        : QThread::currentThread()->objectName();
    const QString line = QStringLiteral("%1 %2 %3 %4: %5\n")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss,zzz")),
                                  QString::fromLatin1(levelName(type)), threadName,
                                  QString::fromLatin1(context.category ? context.category : "default"), message);
    const QByteArray bytes = line.toUtf8();
    {
        std::lock_guard lock(g_mutex);
        if (g_file && g_file->isOpen()) {
            if (g_file->size() + bytes.size() > kMaxBytes)
                rotate();
            g_file->write(bytes);
            g_file->flush();
        }
    }
    std::fputs(bytes.constData(), stderr);
    if (type == QtFatalMsg)
        std::abort();
}

void onTerminate()
{
    QString what = QStringLiteral("unknown exception");
    if (auto error = std::current_exception()) {
        try {
            std::rethrow_exception(error);
        } catch (const std::exception &e) {
            what = QString::fromUtf8(e.what());
        } catch (...) {
        }
    }
    qCritical("Unhandled exception: %s", qPrintable(what));
    if (QCoreApplication::instance()) {
        const QString where = g_logFileForDialog.isEmpty()
            ? QString()
            : QStringLiteral("\n\nDetails were written to:\n%1").arg(QDir::toNativeSeparators(g_logFileForDialog));
        QMessageBox::critical(nullptr, QStringLiteral("Unexpected error"), what + where);
    }
    std::abort();
}

} // namespace

QString configureLogging()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QString dir = base.isEmpty() ? QCoreApplication::applicationDirPath() + QStringLiteral("/logs")
                                       : base + QStringLiteral("/logs");
    if (QDir().mkpath(dir)) {
        g_path = dir + QStringLiteral("/xmluvation-cpp.log");
        g_file = new QFile(g_path);
        if (!g_file->open(QIODevice::WriteOnly | QIODevice::Append)) {
            delete g_file;
            g_file = nullptr;
            g_path.clear();
        }
    }
    qSetMessagePattern(QString());
    qInstallMessageHandler(handler);
    return g_path;
}

void installTerminateHandler(const QString &logFile)
{
    g_logFileForDialog = logFile;
    std::set_terminate(onTerminate);
}

} // namespace xmluvation
