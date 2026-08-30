#include "networkdiagnostics.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QOperatingSystemVersion>
#include <QSysInfo>
#include <QTextStream>
#include <QtGlobal>
#include <gst/gst.h>
#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include <winsvc.h>
#endif

QString NetworkDiagnostics::primaryAddress() {
    struct Candidate {
        int score;
        QString address;
    };
    QList<Candidate> candidates;
    for (const QNetworkInterface &networkInterface : QNetworkInterface::allInterfaces()) {
        const auto flags = networkInterface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) ||
            !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack) ||
            flags.testFlag(QNetworkInterface::IsPointToPoint)) {
            continue;
        }
        int score = 0;
        if (networkInterface.type() == QNetworkInterface::Wifi) score += 200;
        if (networkInterface.type() == QNetworkInterface::Ethernet) score += 100;
        const QString label = networkInterface.humanReadableName().toLower() + QLatin1Char(' ') +
                              networkInterface.name().toLower();
        const QStringList virtualMarkers {
            QStringLiteral("virtual"), QStringLiteral("vethernet"),
            QStringLiteral("hyper-v"), QStringLiteral("wsl"),
            QStringLiteral("docker"), QStringLiteral("vmware"),
            QStringLiteral("virtualbox"), QStringLiteral("tailscale"),
            QStringLiteral("zerotier"), QStringLiteral("tunnel"),
            QStringLiteral("vpn")
        };
        for (const QString &marker : virtualMarkers) {
            if (label.contains(marker)) score -= 500;
        }
        for (const QNetworkAddressEntry &entry : networkInterface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.ip().isLoopback()) {
                const quint32 ip = entry.ip().toIPv4Address();
                int addressScore = score;
                if ((ip & 0xff000000U) == 0x0a000000U ||
                    (ip & 0xfff00000U) == 0xac100000U ||
                    (ip & 0xffff0000U) == 0xc0a80000U) {
                    addressScore += 20;
                }
                candidates.append({addressScore, entry.ip().toString()});
            }
        }
    }
    if (!candidates.isEmpty()) {
        std::sort(candidates.begin(), candidates.end(),
                  [](const Candidate &left, const Candidate &right) {
                      return left.score > right.score;
                  });
        return candidates.constFirst().address;
    }
    return QStringLiteral("No active IPv4 address");
}

bool NetworkDiagnostics::bonjourServiceAvailable() {
#ifdef Q_OS_WIN
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) {
        return false;
    }
    SC_HANDLE service = OpenServiceW(manager, L"Bonjour Service", SERVICE_QUERY_STATUS);
    if (!service) {
        CloseServiceHandle(manager);
        return false;
    }
    SERVICE_STATUS status {};
    const bool running = QueryServiceStatus(service, &status) &&
                         status.dwCurrentState == SERVICE_RUNNING;
    CloseServiceHandle(service);
    CloseServiceHandle(manager);
    return running;
#else
    return true;
#endif
}

QString NetworkDiagnostics::report(const ReceiverConfig &config, quintptr videoWindow) {
    QString output;
    QTextStream stream(&output);
    stream << "UxPlay Studio Classic diagnostics\n";
    stream << "Generated: " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n\n";
    stream << "Application\n";
    stream << "  Version: " << QCoreApplication::applicationVersion() << "\n";
    stream << "  Qt: " << qVersion() << "\n";
    stream << "  GStreamer: " << gst_version_string() << "\n";
    stream << "  OS: " << QSysInfo::prettyProductName() << "\n";
    stream << "  Architecture: " << QSysInfo::currentCpuArchitecture() << "\n\n";
    stream << "Receiver\n";
    stream << "  Name: " << config.receiverName << "\n";
    stream << "  Quality: " << config.qualityLabel() << "\n";
    stream << "  Renderer: d3d11videosink (embedded)\n";
    stream << "  Decoder: Automatic; hardware preferred with software fallback\n";
    stream << "  Frame backlog: "
           << (config.usesLowLatencyPipeline() ? "Bounded to 2 decoded frames; stale frames drop"
                                               : "Timestamp-synchronized")
           << "\n";
    stream << "  Native video handle: 0x" << QString::number(videoWindow, 16) << "\n";
    stream << "  Access control: " << (config.pinEnabled ? "4-digit PIN" : "Open") << "\n";
    stream << "  Bluetooth discovery: " << (config.bluetoothDiscovery ? "Enabled" : "Disabled") << "\n\n";
    stream << "Discovery\n";
    stream << "  Bonjour Service: " << (bonjourServiceAvailable() ? "Running" : "Unavailable") << "\n";
    stream << "  Primary IPv4: " << primaryAddress() << "\n";

    for (const QNetworkInterface &networkInterface : QNetworkInterface::allInterfaces()) {
        if (!networkInterface.flags().testFlag(QNetworkInterface::IsUp) ||
            networkInterface.flags().testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        stream << "  Interface: " << networkInterface.humanReadableName() << "\n";
        for (const QNetworkAddressEntry &entry : networkInterface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                stream << "    " << entry.ip().toString() << " / "
                       << entry.netmask().toString() << "\n";
            }
        }
    }

    stream << "\nEngine arguments\n  " << config.diagnosticArguments().join(' ') << "\n";
    return output;
}
