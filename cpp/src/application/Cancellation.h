#pragma once
// Cancellation and progress reporting contract between use cases and their callers
// (port of application/cancellation.py).

#include "domain/Errors.h"

#include <QString>

#include <atomic>
#include <memory>

namespace xmluvation {

/// Thread-safe flag that a long-running use case polls. Copies share the same flag.
class CancellationToken {
public:
    CancellationToken() : m_flag(std::make_shared<std::atomic<bool>>(false)) {}

    /// A token that is cancelled when either it or `parent` is cancelled.
    static CancellationToken childOf(const CancellationToken &parent)
    {
        CancellationToken child;
        child.m_parent = parent.m_flag;
        child.m_grandparent = parent.m_parent;
        return child;
    }

    void cancel() const noexcept { m_flag->store(true, std::memory_order_relaxed); }
    bool cancelled() const noexcept
    {
        return m_flag->load(std::memory_order_relaxed)
            || (m_parent && m_parent->load(std::memory_order_relaxed))
            || (m_grandparent && m_grandparent->load(std::memory_order_relaxed));
    }
    void throwIfCancelled() const
    {
        if (cancelled())
            throw Cancelled();
    }

private:
    std::shared_ptr<std::atomic<bool>> m_flag;
    std::shared_ptr<std::atomic<bool>> m_parent;
    std::shared_ptr<std::atomic<bool>> m_grandparent;
};

/// Callbacks a use case may call from its worker thread.
class ProgressReporter {
public:
    virtual ~ProgressReporter() = default;
    virtual void progress(qint64 done, qint64 total, const QString &text = {}) = 0;
    virtual void message(const QString &text) = 0;
};

class NullReporter final : public ProgressReporter {
public:
    void progress(qint64, qint64, const QString & = {}) override {}
    void message(const QString &) override {}
};

} // namespace xmluvation
