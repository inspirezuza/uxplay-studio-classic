#pragma once

#include <QtGlobal>

class StreamHealthMonitor final {
public:
    enum class Health {
        Idle,
        WaitingForFrames,
        Live,
        Locked,
        DevicePaused,
        HostResuming,
        DeviceResuming,
        Stalled
    };

    static constexpr qint64 RecoveryNoticeTimeoutMs = 7000;

    void setMirroring(bool mirroring, qint64 nowMs);
    void frameReceived(qint64 nowMs);
    void sessionLocked(qint64 nowMs);
    void sessionResumed(qint64 nowMs);
    void devicePaused(qint64 nowMs);
    void deviceResumed(qint64 nowMs);

    Health health(qint64 nowMs) const;

private:
    bool m_mirroring = false;
    bool m_locked = false;
    bool m_devicePaused = false;
    bool m_hostResuming = false;
    bool m_deviceResuming = false;
    qint64 m_lastFrameMs = -1;
    qint64 m_resumeStartedMs = -1;
};
