#include "streamhealth.h"

#include <QtTest>

class StreamHealthTest final : public QObject {
    Q_OBJECT

private slots:
    void keepsAStaticMirroredFrameHealthy() {
        StreamHealthMonitor monitor;
        monitor.setMirroring(true, 0);
        monitor.frameReceived(100);

        QCOMPARE(monitor.health(60000), StreamHealthMonitor::Health::Live);

        monitor.frameReceived(60001);
        QCOMPARE(monitor.health(60001), StreamHealthMonitor::Health::Live);
    }

    void lockAndUnlockOnlyChangeStatus() {
        StreamHealthMonitor monitor;
        monitor.setMirroring(true, 0);
        monitor.frameReceived(100);

        monitor.sessionResumed(150);
        QCOMPARE(monitor.health(150), StreamHealthMonitor::Health::Live);

        monitor.sessionLocked(200);
        QCOMPARE(monitor.health(200), StreamHealthMonitor::Health::Locked);
        monitor.sessionResumed(300);
        QCOMPARE(monitor.health(300), StreamHealthMonitor::Health::HostResuming);
        QCOMPARE(monitor.health(60000), StreamHealthMonitor::Health::HostResuming);
        monitor.frameReceived(60001);
        QCOMPARE(monitor.health(60001), StreamHealthMonitor::Health::Live);
    }

    void tracksIpadSleepAndCleanResume() {
        StreamHealthMonitor monitor;
        monitor.setMirroring(true, 0);
        monitor.frameReceived(100);

        monitor.devicePaused(200);
        QCOMPARE(monitor.health(200), StreamHealthMonitor::Health::DevicePaused);
        monitor.deviceResumed(300);
        QCOMPARE(monitor.health(300), StreamHealthMonitor::Health::DeviceResuming);
        monitor.frameReceived(400);
        QCOMPARE(monitor.health(400), StreamHealthMonitor::Health::Live);
    }

    void deviceResumeTimeoutOnlyReportsAStall() {
        StreamHealthMonitor monitor;
        monitor.setMirroring(true, 0);
        monitor.frameReceived(100);
        monitor.devicePaused(200);
        monitor.deviceResumed(300);

        QCOMPARE(monitor.health(300 + StreamHealthMonitor::RecoveryNoticeTimeoutMs),
                 StreamHealthMonitor::Health::DeviceResuming);
        QCOMPARE(monitor.health(301 + StreamHealthMonitor::RecoveryNoticeTimeoutMs),
                 StreamHealthMonitor::Health::Stalled);
    }

    void ignoresDeviceEventsWithoutAMirrorSession() {
        StreamHealthMonitor monitor;
        monitor.sessionLocked(100);
        monitor.sessionResumed(200);
        monitor.devicePaused(300);
        monitor.deviceResumed(400);
        QCOMPARE(monitor.health(500), StreamHealthMonitor::Health::Idle);
    }
};

QTEST_APPLESS_MAIN(StreamHealthTest)
#include "test_streamhealth.moc"
