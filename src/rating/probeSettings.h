#pragma once

// probeSettings.h
// How a latency measurement contacts the servers, for each speed setting.
// Measured with Proton's 1,448 entry addresses: 128 at a time takes about
// 6.5 s and agrees with a slow run to within a millisecond; 512 at a time
// starts to read the servers as slower than they are.

#include "../appConfig.h"

struct ProbeSettings
{
    // The servers' VPN port, which answers on every entry address.
    static constexpr quint16 PORT = 443;

    int concurrency = BALANCED_CONCURRENCY;  // connections at once
    int tries = DEFAULT_TRIES;               // per address; the median is kept
    int timeoutMs = DEFAULT_TIMEOUT_MS;      // a try that takes longer is lost

    static ProbeSettings forSpeed(const AppConfig::MeasurementSpeed speed)
    {
        switch (speed)
        {
            case AppConfig::MeasurementSpeed::Fast:
                return {.concurrency = FAST_CONCURRENCY, .tries = DEFAULT_TRIES, .timeoutMs = DEFAULT_TIMEOUT_MS};

            case AppConfig::MeasurementSpeed::Thorough:
                return {.concurrency = THOROUGH_CONCURRENCY, .tries = THOROUGH_TRIES,
                        .timeoutMs = DEFAULT_TIMEOUT_MS};

            default:
                return {};
        }
    }

    static constexpr int FAST_CONCURRENCY     = 256;
    static constexpr int BALANCED_CONCURRENCY = 128;
    static constexpr int THOROUGH_CONCURRENCY = 32;
    static constexpr int DEFAULT_TRIES        = 3;
    static constexpr int THOROUGH_TRIES       = 5;
    static constexpr int DEFAULT_TIMEOUT_MS   = 1000;
};
