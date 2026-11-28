#include "presentation/TaskRunner.h"

#include "domain/Errors.h"

#include <QLoggingCategory>
#include <QMetaObject>
#include <QRunnable>

#include <mutex>

Q_LOGGING_CATEGORY(lcTasks, "xmluvation.tasks")

namespace xmluvation {

namespace detail {

/// Shared between the runner (GUI thread) and its workers. Workers post closures to the
/// runner through it; the runner detaches itself on destruction, after which posts are
/// dropped, so a worker that outlives the window never touches a dead object.
struct TaskBridge {
    std::mutex mutex;
    TaskRunner *runner = nullptr;

    template <class Fn>
    void post(Fn fn)
    {
        std::lock_guard lock(mutex);
        if (runner)
            QMetaObject::invokeMethod(runner, std::move(fn), Qt::QueuedConnection);
    }
};

} // namespace detail

// --------------------------------------------------------------------------- TaskContext

TaskContext::TaskContext(int taskId, CancellationToken token, std::shared_ptr<detail::TaskBridge> bridge)
    : m_taskId(taskId), m_token(std::move(token)), m_bridge(std::move(bridge))
{
}

void TaskContext::progress(qint64 done, qint64 total, const QString &text)
{
    const auto now = std::chrono::steady_clock::now();
    if (done >= total || now - m_lastProgress >= kProgressInterval) {
        m_lastProgress = now;
        const int id = m_taskId;
        m_bridge->post([bridge = m_bridge.get(), id, done, total, text] {
            bridge->runner->deliverProgress(id, done, total, text);
        });
    }
}

void TaskContext::message(const QString &text)
{
    const int id = m_taskId;
    m_bridge->post([bridge = m_bridge.get(), id, text] { bridge->runner->deliverMessage(id, text); });
}

// --------------------------------------------------------------------------- TaskRunner

TaskRunner::TaskRunner(QObject *parent, int maxThreads)
    : QObject(parent), m_bridge(std::make_shared<detail::TaskBridge>())
{
    m_bridge->runner = this;
    if (maxThreads > 0)
        m_pool.setMaxThreadCount(maxThreads);
}

TaskRunner::~TaskRunner()
{
    cancelAll();
    {
        std::lock_guard lock(m_bridge->mutex);
        m_bridge->runner = nullptr;
    }
    // m_pool's destructor waits for running workers; they have been cancelled above.
}

TaskHandle TaskRunner::startAny(Work work, std::function<void(const std::any &)> onSuccess,
                                TaskCallbacks callbacks)
{
    const int id = m_nextId++;
    CancellationToken token;
    TaskHandle handle(id, token);
    m_tasks.insert(id, Entry{std::move(onSuccess), std::move(callbacks), handle});

    auto bridge = m_bridge;
    m_pool.start(QRunnable::create([id, token, bridge, work = std::move(work)]() mutable {
        TaskContext context(id, token, bridge);
        try {
            std::any result = work(context);
            bridge->post([b = bridge.get(), id, result = std::move(result)] { b->runner->deliverSuccess(id, result); });
        } catch (const Cancelled &) {
            bridge->post([b = bridge.get(), id] { b->runner->deliverCancelled(id); });
        } catch (const AppError &e) {
            qCInfo(lcTasks).noquote() << "Task" << id << "failed:" << e.message();
            bridge->post([b = bridge.get(), id, error = std::current_exception()] { b->runner->deliverError(id, error); });
        } catch (const std::exception &e) {
            qCCritical(lcTasks).noquote() << "Task" << id << "crashed:" << e.what();
            bridge->post([b = bridge.get(), id, error = std::current_exception()] { b->runner->deliverError(id, error); });
        } catch (...) {
            qCCritical(lcTasks) << "Task" << id << "crashed with an unknown exception";
            bridge->post([b = bridge.get(), id, error = std::current_exception()] { b->runner->deliverError(id, error); });
        }
    }));
    return handle;
}

void TaskRunner::cancelAll()
{
    for (const Entry &entry : std::as_const(m_tasks))
        entry.handle.cancel();
}

bool TaskRunner::shutdown(int timeoutMs)
{
    cancelAll();
    const bool finished = m_pool.waitForDone(timeoutMs);
    if (!finished)
        qCWarning(lcTasks) << m_pool.activeThreadCount() << "task(s) still running at shutdown";
    return finished;
}

void TaskRunner::deliverProgress(int id, qint64 done, qint64 total, const QString &text)
{
    const auto it = m_tasks.constFind(id);
    if (it != m_tasks.cend() && it->callbacks.onProgress)
        it->callbacks.onProgress(done, total, text);
}

void TaskRunner::deliverMessage(int id, const QString &text)
{
    const auto it = m_tasks.constFind(id);
    if (it != m_tasks.cend() && it->callbacks.onMessage)
        it->callbacks.onMessage(text);
}

void TaskRunner::deliverSuccess(int id, const std::any &value)
{
    finish(id, [&](Entry &e) {
        if (e.onSuccess)
            e.onSuccess(value);
    });
}

void TaskRunner::deliverError(int id, std::exception_ptr error)
{
    finish(id, [&](Entry &e) {
        if (e.callbacks.onError) {
            e.callbacks.onError(error);
            return;
        }
        try {
            std::rethrow_exception(error);
        } catch (const std::exception &ex) {
            qCCritical(lcTasks) << "Unhandled task error:" << ex.what();
        } catch (...) {
            qCCritical(lcTasks) << "Unhandled task error";
        }
    });
}

void TaskRunner::deliverCancelled(int id)
{
    finish(id, [](Entry &e) {
        if (e.callbacks.onCancelled)
            e.callbacks.onCancelled();
    });
}

void TaskRunner::finish(int id, const std::function<void(Entry &)> &deliver)
{
    auto it = m_tasks.find(id);
    if (it == m_tasks.end())
        return;
    Entry entry = std::move(*it);
    m_tasks.erase(it);
    struct Finally {
        Entry &e;
        ~Finally()
        {
            if (e.callbacks.onFinished)
                e.callbacks.onFinished();
        }
    } finally{entry};
    deliver(entry);
}

} // namespace xmluvation
