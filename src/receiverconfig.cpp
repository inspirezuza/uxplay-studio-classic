#include "receiverconfig.h"

#include "appidentity.h"

#include <QByteArray>
#include <QRegularExpression>
#include <QSettings>
#include <cstring>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dpapi.h>
#endif

namespace {
constexpr auto ProtectedPinPrefix = "dpapi:";

QString protectPin(const QString &pin) {
#ifdef Q_OS_WIN
    const QByteArray input = pin.toUtf8();
    DATA_BLOB plain {
        static_cast<DWORD>(input.size()),
        reinterpret_cast<BYTE *>(const_cast<char *>(input.constData()))
    };
    DATA_BLOB encrypted {};
    if (CryptProtectData(&plain, L"UxPlay Studio Classic AirPlay PIN", nullptr, nullptr,
                         nullptr, CRYPTPROTECT_UI_FORBIDDEN, &encrypted)) {
        const QByteArray bytes(reinterpret_cast<const char *>(encrypted.pbData),
                               static_cast<qsizetype>(encrypted.cbData));
        LocalFree(encrypted.pbData);
        return QString::fromLatin1(ProtectedPinPrefix) + QString::fromLatin1(bytes.toBase64());
    }
#endif
    return {};
}

QString unprotectPin(const QString &stored) {
    if (!stored.startsWith(QString::fromLatin1(ProtectedPinPrefix))) {
        return stored;
    }
#ifdef Q_OS_WIN
    const QByteArray encryptedBytes = QByteArray::fromBase64(
        stored.sliced(static_cast<qsizetype>(strlen(ProtectedPinPrefix))).toLatin1());
    DATA_BLOB encrypted {
        static_cast<DWORD>(encryptedBytes.size()),
        reinterpret_cast<BYTE *>(const_cast<char *>(encryptedBytes.constData()))
    };
    DATA_BLOB plain {};
    if (CryptUnprotectData(&encrypted, nullptr, nullptr, nullptr, nullptr,
                           CRYPTPROTECT_UI_FORBIDDEN, &plain)) {
        const QString pin = QString::fromUtf8(reinterpret_cast<const char *>(plain.pbData),
                                              static_cast<qsizetype>(plain.cbData));
        LocalFree(plain.pbData);
        return pin;
    }
#endif
    return {};
}

void migrateLegacySettings(QSettings &settings) {
    if (settings.value(QStringLiteral("migration/classicIdentityV1"), false).toBool()) {
        return;
    }
    if (!settings.contains(QStringLiteral("receiver/name"))) {
        QSettings legacy(QStringLiteral("inspirezuza"),
                         QStringLiteral(UXPLAY_CLASSIC_LEGACY_APPLICATION_NAME));
        const QStringList keys {
            QStringLiteral("receiver/name"),
            QStringLiteral("receiver/quality"),
            QStringLiteral("receiver/bluetoothDiscovery"),
            QStringLiteral("security/pinEnabled"),
            QStringLiteral("security/pin"),
            QStringLiteral("app/autostart"),
            QStringLiteral("app/notifications")
        };
        for (const QString &key : keys) {
            if (legacy.contains(key)) {
                settings.setValue(key, legacy.value(key));
            }
        }
    }
    settings.setValue(QStringLiteral("migration/classicIdentityV1"), true);
    settings.sync();
}
}

QString ReceiverConfig::validationError() const {
    const QString name = receiverName.trimmed();
    if (name.isEmpty()) {
        return QStringLiteral("Receiver name cannot be empty.");
    }
    if (name.size() > 48) {
        return QStringLiteral("Receiver name must be 48 characters or fewer.");
    }
    if (pinEnabled && !QRegularExpression(QStringLiteral("^[0-9]{4}$")).match(pin).hasMatch()) {
        return QStringLiteral("AirPlay PIN must contain exactly four digits.");
    }
    return {};
}

QStringList ReceiverConfig::uxplayArguments(const QString &bleStatusPath) const {
    QStringList args {
        QStringLiteral("-n"), receiverName.trimmed(),
        QStringLiteral("-nh"),
        QStringLiteral("-vd"), QStringLiteral("decodebin"),
        QStringLiteral("-vc"), QStringLiteral("d3d11convert"),
        QStringLiteral("-vs"), QStringLiteral("d3d11videosink"),
        QStringLiteral("-nofreeze")
    };

    switch (quality) {
    case QualityProfile::Efficient720p30:
        args << QStringLiteral("-s") << QStringLiteral("1280x720@30")
             << QStringLiteral("-fps") << QStringLiteral("30");
        break;
    case QualityProfile::LowLatency1080p60:
        args << QStringLiteral("-s") << QStringLiteral("1920x1080@60")
             << QStringLiteral("-fps") << QStringLiteral("60")
             << QStringLiteral("-vsync") << QStringLiteral("no");
        break;
    case QualityProfile::UltraLowLatency720p30:
        args << QStringLiteral("-s") << QStringLiteral("1280x720@30")
             << QStringLiteral("-fps") << QStringLiteral("30")
             << QStringLiteral("-vsync") << QStringLiteral("no");
        break;
    case QualityProfile::Balanced1080p60:
        args << QStringLiteral("-s") << QStringLiteral("1920x1080@60")
             << QStringLiteral("-fps") << QStringLiteral("60");
        break;
    }

    if (pinEnabled) {
        args << QStringLiteral("-pin") << pin;
    }
    if (bluetoothDiscovery && !bleStatusPath.isEmpty()) {
        args << QStringLiteral("-ble") << bleStatusPath;
    }
    return args;
}

QStringList ReceiverConfig::diagnosticArguments() const {
    QStringList args = uxplayArguments();
    const qsizetype pinIndex = args.indexOf(QStringLiteral("-pin"));
    if (pinIndex >= 0 && pinIndex + 1 < args.size()) {
        args[pinIndex + 1] = QStringLiteral("<redacted>");
    }
    return args;
}

QString ReceiverConfig::qualityLabel() const {
    switch (quality) {
    case QualityProfile::Balanced1080p60: return QStringLiteral("Balanced · 1080p 60 FPS");
    case QualityProfile::Efficient720p30: return QStringLiteral("Efficient · 720p 30 FPS");
    case QualityProfile::LowLatency1080p60: return QStringLiteral("Low latency · 1080p 60 FPS");
    case QualityProfile::UltraLowLatency720p30: return QStringLiteral("Ultra low latency · 720p 30 FPS");
    }
    return QStringLiteral("Low latency · 1080p 60 FPS");
}

bool ReceiverConfig::usesLowLatencyPipeline() const {
    return quality == QualityProfile::LowLatency1080p60
        || quality == QualityProfile::UltraLowLatency720p30;
}

ReceiverConfig SettingsStore::load() {
    QSettings settings;
    migrateLegacySettings(settings);
    ReceiverConfig config;
    config.receiverName = settings.value(QStringLiteral("receiver/name"), config.receiverName).toString();
    const int storedQuality = settings.value(
        QStringLiteral("receiver/quality"), static_cast<int>(config.quality)).toInt();
    if (storedQuality >= static_cast<int>(QualityProfile::Balanced1080p60)
        && storedQuality <= static_cast<int>(QualityProfile::UltraLowLatency720p30)) {
        config.quality = static_cast<QualityProfile>(storedQuality);
    }
    config.pinEnabled = settings.value(QStringLiteral("security/pinEnabled"), false).toBool();
    const QString storedPin = settings.value(QStringLiteral("security/pin"), config.pin).toString();
    const QString restoredPin = unprotectPin(storedPin);
    if (QRegularExpression(QStringLiteral("^[0-9]{4}$")).match(restoredPin).hasMatch()) {
        config.pin = restoredPin;
        if (!storedPin.startsWith(QString::fromLatin1(ProtectedPinPrefix))) {
            const QString protectedPin = protectPin(config.pin);
            if (!protectedPin.isEmpty()) {
                settings.setValue(QStringLiteral("security/pin"), protectedPin);
                settings.sync();
            }
        }
    }
    config.bluetoothDiscovery = settings.value(QStringLiteral("receiver/bluetoothDiscovery"), true).toBool();
    config.autostart = settings.value(QStringLiteral("app/autostart"), false).toBool();
    config.notifications = settings.value(QStringLiteral("app/notifications"), true).toBool();
    return config;
}

bool SettingsStore::save(const ReceiverConfig &config) {
    QSettings settings;
    settings.setValue(QStringLiteral("receiver/name"), config.receiverName.trimmed());
    settings.setValue(QStringLiteral("receiver/quality"), static_cast<int>(config.quality));
    settings.setValue(QStringLiteral("security/pinEnabled"), config.pinEnabled);
    const QString protectedPin = protectPin(config.pin);
    if (!protectedPin.isEmpty()) {
        settings.setValue(QStringLiteral("security/pin"), protectedPin);
    } else {
        settings.remove(QStringLiteral("security/pin"));
    }
    settings.setValue(QStringLiteral("receiver/bluetoothDiscovery"), config.bluetoothDiscovery);
    settings.setValue(QStringLiteral("app/autostart"), config.autostart);
    settings.setValue(QStringLiteral("app/notifications"), config.notifications);
    settings.sync();
    return settings.status() == QSettings::NoError;
}
