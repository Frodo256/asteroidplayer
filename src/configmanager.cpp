#include "configmanager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStringList>
#include <QtGlobal>

namespace {
QString trimmedSlash(const QString &url)
{
    QString u = url.trimmed();
    while (u.endsWith(QLatin1Char('/')))
        u.chop(1);
    return u;
}
}

ConfigManager::ConfigManager(QObject *parent)
    : QObject(parent)
{
    m_eqBands.fill(0.0, EqBandCount);
    m_speakerEqBands.fill(0.0, EqBandCount);
    m_bluetoothEqBands.fill(0.0, EqBandCount);
    load();
}

QString ConfigManager::serverUrl() const { return m_serverUrl; }
QString ConfigManager::apiToken() const { return m_apiToken; }
QVector<double> ConfigManager::eqBands() const { return m_eqBands; }
QVector<double> ConfigManager::speakerEqBands() const { return m_speakerEqBands; }
QVector<double> ConfigManager::bluetoothEqBands() const { return m_bluetoothEqBands; }
QString ConfigManager::configPath() const { return m_configPath; }

QVector<double> ConfigManager::parseEqBands(const QSettings &settings, const QStringList &keys, const QVector<double> &fallback) const
{
    QVector<double> bands = fallback;
    if (bands.size() != EqBandCount)
        bands = QVector<double>(EqBandCount, 0.0);

    for (const QString &key : keys) {
        const QVariantList bandList = settings.value(key).toList();
        if (!bandList.isEmpty()) {
            for (int i = 0; i < EqBandCount && i < bandList.size(); ++i)
                bands[i] = clampEqValue(bandList.at(i).toDouble());
            return bands;
        }

        const QString bandString = settings.value(key).toString();
        if (bandString.trimmed().isEmpty())
            continue;

        const QStringList parts = bandString.split(QRegularExpression(QStringLiteral(R"([,;\s]+)")), Qt::SkipEmptyParts);
        if (parts.isEmpty())
            continue;

        for (int i = 0; i < EqBandCount && i < parts.size(); ++i) {
            bool ok = false;
            const double v = parts.at(i).toDouble(&ok);
            if (ok)
                bands[i] = clampEqValue(v);
        }
        return bands;
    }

    // Backward-compatible per-band keys: Equalizer/Band0..Band10
    for (int i = 0; i < EqBandCount; ++i) {
        for (const QString &base : keys) {
            if (!base.endsWith(QStringLiteral("Bands")) && !base.endsWith(QStringLiteral("bands")))
                continue;
            const QString prefix = base.left(base.size() - 5); // remove "Bands"
            const QString perBandKey = prefix + QStringLiteral("Band%1").arg(i);
            if (settings.contains(perBandKey))
                bands[i] = clampEqValue(settings.value(perBandKey).toDouble());
        }
    }
    return bands;
}

double ConfigManager::clampEqValue(double value)
{
    if (value > 15.0)
        return 15.0;
    if (value < -15.0)
        return -15.0;
    return value;
}

QString ConfigManager::resolveConfigPath() const
{
    const QString configDir = QDir::homePath() + QStringLiteral("/.config/asteroidplayer");
    const QString iniPath = configDir + QStringLiteral("/config.ini");
    if (QFileInfo::exists(iniPath))
        return iniPath;

    QDir dir(configDir);
    if (dir.exists()) {
        const QStringList entries = dir.entryList({QStringLiteral("*.ini"), QStringLiteral("*.conf")},
                                                  QDir::Files, QDir::Name);
        if (!entries.isEmpty())
            return dir.absoluteFilePath(entries.first());
    }
    return iniPath;
}

void ConfigManager::load()
{
    m_configPath = resolveConfigPath();

    const QFileInfo fi(m_configPath);
    QDir().mkpath(fi.absolutePath());
    if (!fi.exists()) {
        QSaveFile f(m_configPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            const QByteArray tmpl =
                "[Server]\n"
                "Url=http://your-jellyfin-server:8096\n"
                "ApiToken=YOUR_API_TOKEN\n"
                "\n"
                "[Equalizer]\n"
                "# 10 bands in dB, range -15 to +15. Values outside range are clamped.\n"
                "# Legacy fallback used when a device-specific EQ is not set.\n"
                "# Band targets (GStreamer equalizer-10bands):\n"
                "# 1=29Hz  2=59Hz  3=119Hz  4=237Hz  5=474Hz  6=947Hz\n"
                "# 7=1889Hz  8=3770Hz  9=7523Hz  10=15011Hz\n"
                "Bands=0,0,0,0,0,0,0,0,0,0\n"
                "\n"
                "[Equalizer.Speaker]\n"
                "# EQ for the integrated speaker (no Bluetooth audio device connected).\n"
                "Bands=0,0,0,0,0,0,0,0,0,0\n"
                "\n"
                "[Equalizer.Bluetooth]\n"
                "# EQ for Bluetooth audio output.\n"
                "Bands=0,0,0,0,0,0,0,0,0,0\n";
            f.write(tmpl);
            f.commit();
        }
    }

    QSettings settings(m_configPath, QSettings::IniFormat);

    m_serverUrl = trimmedSlash(settings.value(QStringLiteral("Server/Url"),
                                              settings.value(QStringLiteral("Server/url"),
                                                             settings.value(QStringLiteral("server/url")))).toString());
    m_apiToken = settings.value(QStringLiteral("Server/ApiToken"),
                                settings.value(QStringLiteral("Server/apiToken"),
                                               settings.value(QStringLiteral("server/apiToken")))).toString().trimmed();

    const QVector<double> zero(EqBandCount, 0.0);
    m_eqBands = parseEqBands(settings,
                             {QStringLiteral("Equalizer/Bands"),
                              QStringLiteral("Equalizer/bands")},
                             zero);
    m_speakerEqBands = parseEqBands(settings,
                                    {QStringLiteral("Equalizer.Speaker/Bands"),
                                     QStringLiteral("Equalizer/SpeakerBands"),
                                     QStringLiteral("Equalizer/speakerBands"),
                                     QStringLiteral("Equalizer.Speaker/bands")},
                                    m_eqBands);
    m_bluetoothEqBands = parseEqBands(settings,
                                      {QStringLiteral("Equalizer.Bluetooth/Bands"),
                                       QStringLiteral("Equalizer/BluetoothBands"),
                                       QStringLiteral("Equalizer/bluetoothBands"),
                                       QStringLiteral("Equalizer.Bluetooth/bands")},
                                      m_eqBands);
}
