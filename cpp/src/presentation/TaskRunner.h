#pragma once
// Run use cases off the GUI thread and deliver their results on the GUI thread
// (port of presentation/tasks.py).
//
//     runner->start<ExportResult>(
//         [spec](TaskContext &ctx) { return runExport(spec, ctx, ctx.token()); },
//         [this](const ExportResult &r) { ... },            // on success (GUI thread)
//         {.onError = ..., .onProgress = ..., .onFinished = ...});
//
// The callable receives a TaskContext, which is a ProgressReporter and carries the
// task's cancellation token. All callbacks run on the thread that owns the runner (the
// GUI thread): the worker only posts queued calls to it. Worker code never touches widgets.

#include "application/Cancellation.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QThreadPool>

#include <any>
#include <chrono>
#include <exception>
#include <functional>
#include <memory>

namespace xmluvation {

namespace detail {
struct TaskBridge;
}

/// Minimum interval between progress updates sent to the GUI thread.
inline constexpr std::chrono::milliseconds kProgressInterval{50};

class TaskContext final : public ProgressReporter {
public:
    TaskContext(int taskId, CancellationToken token, std::shared_ptr<detail::TaskBridge> bridge);

    int taskId() const noexcept { return m_taskId; }
    const CancellationToken &token() const noexcept { return m_token; }

    void progress(qint64 done, qint64 total, const QString &text = {}) override;
    void message(const QString &text) override;

private:
    int m_taskId;
    CancellationToken m_token;
    std::shared_ptr<detail::TaskBridge> m_bridge;
    std::chrono::steady_clock::time_point m_lastProgress{};
};

struct TaskCallbacks {
    std::function<void(std::exception_ptr)> onError;
    std::function<void(qint64, qint64, const QString &)> onProgress;
    std::function<void(const QString &)> onMessage;
    std::function<void()> onCancelled;
    /// Always called last, after success, error or cancellation.
    std::function<void()> onFinished;
};

class TaskHandle {
public:
    TaskHandle() = default;
    TaskHandle(int id, CancellationToken token) : m_id(id), m_token(std::move(token)) {}

    int id() const noexcept { return m_id; }
    bool isValid() const noexcept { return m_id != 0; }
    void cancel() const { m_token.cancel(); }

private:
    int m_id = 0;
    CancellationToken m_token;
};

/// Owns a thread pool, tracks running tasks, and supports cancellation and shutdown.
class TaskRunner : public QObject {
    Q_OBJECT
public:
    explicit TaskRunner(QObject *parent = nullptr, int maxThreads = 0);
    ~TaskRunner() override;

    using Work = std::function<std::any(TaskContext &)>;

    /// Type-erased start: `onSuccess` receives what `work` returned.
    TaskHandle startAny(Work work, std::function<void(const std::any &)> onSuccess,
                        TaskCallbacks callbacks = {});

    /// Typed convenience wrapper. `R` is the result type of `work`.
    template <class R, class Fn>
    TaskHandle start(Fn work, std::function<void(const R &)> onSuccess, TaskCallbacks callbacks = {})
    {
        return startAny(
            [work = std::move(work)](TaskContext &ctx) mutable -> std::any { return std::any(R(work(ctx))); },
            [onSuccess = std::move(onSuccess)](const std::any &value) {
                if (onSuccess)
                    onSuccess(std::any_cast<const R &>(value));
            },
            std::move(callbacks));
    }

    int activeCount() const { return int(m_tasks.size()); }
    void cancelAll();
    /// Cancel everything and wait (bounded) for workers. True if all finished.
    bool shutdown(int timeoutMs = 5000);

private:
    friend struct detail::TaskBridge;
    friend class TaskContext;
    struct Entry {
        std::function<void(const std::any &)> onSuccess;
        TaskCallbacks callbacks;
        TaskHandle handle;
    };

    void deliverProgress(int id, qint64 done, qint64 total, const QString &text);
    void deliverMessage(int id, const QString &text);
    void deliverSuccess(int id, const std::any &value);
    void deliverError(int id, std::exception_ptr error);
    void deliverCancelled(int id);
    void finish(int id, const std::function<void(Entry &)> &deliver);

    QThreadPool m_pool;
    std::shared_ptr<detail::TaskBridge> m_bridge;
    QHash<int, Entry> m_tasks;
    int m_nextId = 1;
};

} // namespace xmluvation
