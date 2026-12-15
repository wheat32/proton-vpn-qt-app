#pragma once

// throughputMeter.h
// Download speed over a fixed window. The clock starts at the first byte, so
// the wait for a fresh connection to carry traffic is not counted, and the
// first moments (the transfer speeding up) are left out as a warm-up.

#include <QtGlobal>

class ThroughputMeter
{
public:
    static constexpr qint64 DEFAULT_WARM_UP_MS = 1000;
    static constexpr qint64 DEFAULT_WINDOW_MS  = 3000;

    explicit ThroughputMeter(const qint64 warmUpMs = DEFAULT_WARM_UP_MS, const qint64 windowMs = DEFAULT_WINDOW_MS)
        : m_warmUpMs(warmUpMs), m_windowMs(windowMs)
    {
    }

    // `bytes` that arrived `elapsedMs` after the first byte. Counted only
    // inside the window.
    void add(const qint64 elapsedMs, const qint64 bytes)
    {
        if (elapsedMs < m_warmUpMs || elapsedMs >= m_warmUpMs + m_windowMs) return;
        m_counted += bytes;
    }

    // Whether the window is over `elapsedMs` after the first byte.
    [[nodiscard]] bool done(const qint64 elapsedMs) const
    {
        return elapsedMs >= m_warmUpMs + m_windowMs;
    }

    // Megabits per second over the window.
    [[nodiscard]] double mbps() const
    {
        return static_cast<double>(m_counted) * BITS_PER_BYTE / BITS_PER_MEGABIT
             / (static_cast<double>(m_windowMs) / MS_PER_SECOND);
    }

    [[nodiscard]] qint64 countedBytes() const { return m_counted; }

private:
    static constexpr double BITS_PER_BYTE    = 8.0;
    static constexpr double BITS_PER_MEGABIT = 1e6;
    static constexpr double MS_PER_SECOND    = 1000.0;

    qint64 m_warmUpMs;
    qint64 m_windowMs;
    qint64 m_counted = 0;
};
