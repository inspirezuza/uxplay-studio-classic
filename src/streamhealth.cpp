#include "streamhealth.h"

void StreamHealthMonitor::setMirroring(bool mirroring, qint64) {
    if (m_mirroring == mirroring) {
        return;
    }
    m_mirroring = mirroring;
    m_locked = false;
    m_devicePaused = false;
    m_hostResuming = false;
    m_deviceResuming = false;
    m_lastFrameMs = -1;
    m_resumeStartedMs = -1;
}

void StreamHealthMonitor::frameReceived(qint64 nowMs) {
    if (!m_mirroring) {
        return;
    }
    m_lastFrameMs = nowMs;
    if (!m_locked && !m_devicePaused && (m_hostResuming || m_deviceResuming)) {
        m_hostResuming = false;
        m_deviceResuming = false;
        m_resumeStartedMs = -1;
    }
}

void StreamHealthMonitor::sessionLocked(qint64) {
    if (!m_mirroring) {
        return;
    }
    m_locked = true;
    m_hostResuming = false;
    m_deviceResuming = false;
    m_resumeStartedMs = -1;
}

void StreamHealthMonitor::sessionResumed(qint64) {
    if (!m_mirroring) {
        m_locked = false;
        m_hostResuming = false;
        return;
    }
    if (!m_locked) {
        return;
    }
    m_locked = false;
    m_hostResuming = true;
}

void StreamHealthMonitor::devicePaused(qint64) {
    if (!m_mirroring) {
        return;
    }
    m_devicePaused = true;
    m_hostResuming = false;
    m_deviceResuming = false;
    m_resumeStartedMs = -1;
}

void StreamHealthMonitor::deviceResumed(qint64 nowMs) {
    if (!m_mirroring) {
        return;
    }
    m_devicePaused = false;
    m_hostResuming = false;
    m_deviceResuming = true;
    m_resumeStartedMs = nowMs;
}

StreamHealthMonitor::Health StreamHealthMonitor::health(qint64 nowMs) const {
    if (!m_mirroring) {
        return Health::Idle;
    }
    if (m_locked) {
        return Health::Locked;
    }
    if (m_devicePaused) {
        return Health::DevicePaused;
    }
    if (m_hostResuming) {
        return Health::HostResuming;
    }
    if (m_deviceResuming) {
        return m_resumeStartedMs >= 0 &&
                       nowMs - m_resumeStartedMs > RecoveryNoticeTimeoutMs
            ? Health::Stalled
            : Health::DeviceResuming;
    }
    if (m_lastFrameMs < 0) {
        return Health::WaitingForFrames;
    }
    return Health::Live;
}
