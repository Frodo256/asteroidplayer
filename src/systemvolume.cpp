#include "systemvolume.h"

#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusVariant>
#include <QtGlobal>

namespace {
const char *VolumeService = "com.Meego.MainVolume2";
const char *VolumePath = "/com/meego/mainvolume2";
const char *VolumeInterface = "com.Meego.MainVolume2";
}

SystemVolume::SystemVolume(QObject *parent)
    : QObject(parent)
    , m_connection(QDBusConnection::sessionBus())
{
    const QString address = resolvePulseAudioBusAddress();
    if (!address.isEmpty()) {
        const QDBusConnection peer =
            QDBusConnection::connectToPeer(address, QString::fromLatin1(VolumeService));
        if (peer.isConnected())
            m_connection = peer;
    }

    m_interface = new QDBusInterface(QString::fromLatin1(VolumeService),
                                     QString::fromLatin1(VolumePath),
                                     QString::fromLatin1(VolumeInterface),
                                     m_connection, this);
    if (m_interface->isValid()) {
        updateFromSteps(m_interface->property("StepCount").toUInt(),
                        m_interface->property("CurrentStep").toUInt());
        m_connection.connect(QString::fromLatin1(VolumeService),
                             QString::fromLatin1(VolumePath),
                             QString::fromLatin1(VolumeInterface),
                             QStringLiteral("StepsUpdated"),
                             this, SLOT(onStepsUpdated(uint,uint)));
    }
}

int SystemVolume::volume() const
{
    return m_volume;
}

void SystemVolume::setVolume(int volume)
{
    const int clamped = qBound(0, volume, 100);
    const uint step = m_maxStep == 0 ? 0
                                     : static_cast<uint>(qRound(m_maxStep * clamped / 100.0));

    if (m_interface && m_interface->isValid() && step != m_currentStep)
        m_interface->setProperty("CurrentStep", QVariant::fromValue(step));

    m_currentStep = step;
    if (m_volume != clamped) {
        m_volume = clamped;
        emit volumeChanged();
    }
}

void SystemVolume::increaseVolume()
{
    setVolume(m_volume + 5);
}

void SystemVolume::decreaseVolume()
{
    setVolume(m_volume - 5);
}

void SystemVolume::onStepsUpdated(uint stepCount, uint currentStep)
{
    updateFromSteps(stepCount, currentStep);
}

QString SystemVolume::resolvePulseAudioBusAddress() const
{
    const QByteArray envAddress = qgetenv("PULSE_DBUS_SERVER");
    if (!envAddress.isEmpty())
        return QString::fromUtf8(envAddress);

    QDBusInterface lookup(QStringLiteral("org.pulseaudio.Server"),
                          QStringLiteral("/org/pulseaudio/server_lookup1"),
                          QStringLiteral("org.freedesktop.DBus.Properties"),
                          QDBusConnection::sessionBus());
    const QDBusReply<QDBusVariant> reply =
        lookup.call(QStringLiteral("Get"),
                    QStringLiteral("org.PulseAudio.ServerLookup1"),
                    QStringLiteral("Address"));
    if (reply.isValid())
        return reply.value().variant().toString();
    return QString();
}

void SystemVolume::updateFromSteps(uint stepCount, uint currentStep)
{
    m_maxStep = stepCount > 0 ? stepCount - 1 : 0;
    m_currentStep = m_maxStep == 0 ? 0 : qMin(currentStep, m_maxStep);
    const int percent = m_maxStep == 0 ? 0
                                       : static_cast<int>(qRound(100.0 * m_currentStep / m_maxStep));
    if (m_volume != percent) {
        m_volume = percent;
        emit volumeChanged();
    }
}
