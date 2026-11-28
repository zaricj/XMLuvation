// TaskRunner: callbacks on the GUI thread, cancellation, error delivery, shutdown
// (port of tests/ui/test_tasks.py).

#include "domain/Errors.h"
#include "presentation/TaskRunner.h"

#include <QThread>
#include <QtTest>

#include <atomic>

using namespace xmluvation;
using namespace Qt::StringLiterals;

class TestTaskRunner : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void successRunsOnGuiThread()
    {
        TaskRunner runner;
        QThread *gui = QThread::currentThread();
        QThread *worker = nullptr;
        QThread *callback = nullptr;
        int value = 0;
        bool finished = false;
        runner.start<int>(
            [&](TaskContext &) {
                worker = QThread::currentThread();
                return 42;
            },
            [&](const int &v) {
                value = v;
                callback = QThread::currentThread();
            },
            {.onFinished = [&] { finished = true; }});
        QTRY_VERIFY(finished);
        QCOMPARE(value, 42);
        QVERIFY(worker != gui);
        QCOMPARE(callback, gui);
        QCOMPARE(runner.activeCount(), 0);
    }

    void errorIsDelivered()
    {
        TaskRunner runner;
        QString title;
        bool finished = false;
        runner.start<int>([](TaskContext &) -> int { throw ValidationError(u"bad"_s, u"Bad input"_s); }, {},
                          {.onError =
                               [&](std::exception_ptr e) {
                                   try {
                                       std::rethrow_exception(e);
                                   } catch (const AppError &err) {
                                       title = err.title();
                                   }
                               },
                           .onFinished = [&] { finished = true; }});
        QTRY_VERIFY(finished);
        QCOMPARE(title, u"Bad input"_s);
    }

    void cancellationIsCooperative()
    {
        TaskRunner runner;
        std::atomic<bool> started{false};
        bool cancelled = false;
        bool succeeded = false;
        bool finished = false;
        TaskHandle handle = runner.start<int>(
            [&](TaskContext &ctx) -> int {
                started = true;
                while (true) {
                    ctx.token().throwIfCancelled();
                    QThread::msleep(5);
                }
            },
            [&](const int &) { succeeded = true; },
            {.onCancelled = [&] { cancelled = true; }, .onFinished = [&] { finished = true; }});
        QTRY_VERIFY(started.load());
        handle.cancel();
        QTRY_VERIFY(finished);
        QVERIFY(cancelled);
        QVERIFY(!succeeded);
    }

    void progressIsThrottledButFinalUpdateArrives()
    {
        TaskRunner runner;
        int updates = 0;
        qint64 last = -1;
        bool finished = false;
        runner.start<int>(
            [](TaskContext &ctx) {
                for (int i = 1; i <= 10000; ++i)
                    ctx.progress(i, 10000);
                return 0;
            },
            {},
            {.onProgress =
                 [&](qint64 done, qint64, const QString &) {
                     ++updates;
                     last = done;
                 },
             .onFinished = [&] { finished = true; }});
        QTRY_VERIFY(finished);
        QCOMPARE(last, 10000);
        QVERIFY2(updates < 1000, qPrintable(QString::number(updates)));
    }

    void shutdownCancelsAndWaits()
    {
        TaskRunner runner;
        std::atomic<bool> started{false};
        std::atomic<bool> stopped{false};
        runner.start<int>(
            [&](TaskContext &ctx) -> int {
                started = true;
                while (!ctx.token().cancelled())
                    QThread::msleep(5);
                stopped = true;
                return 0;
            },
            {});
        QTRY_VERIFY(started.load());
        QVERIFY(runner.shutdown(5000));
        QVERIFY(stopped.load());
    }

    void destroyingRunnerWithPendingResultsIsSafe()
    {
        bool delivered = false;
        {
            TaskRunner runner;
            runner.start<int>([](TaskContext &) { return 1; }, [&](const int &) { delivered = true; });
            QVERIFY(runner.shutdown(5000)); // the result is posted but not yet delivered
        }
        QCoreApplication::processEvents(); // posted events of the dead runner are dropped
        QVERIFY(!delivered);
    }
};

QTEST_GUILESS_MAIN(TestTaskRunner)
#include "tst_taskrunner.moc"
