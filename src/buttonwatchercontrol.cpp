#include "buttonwatchercontrol.h"

#include "playermanager.h"

#include <QDBusError>
#include <QDBusServiceWatcher>
#include <QDebug>
#include <QString>

namespace {
const char *kService = "org.asteroidos.ButtonWatcher";
const char *kPath = "/org/asteroidos/ButtonWatcher";
const char *kInterface = "org.asteroidos.ButtonWatcher";
} // namespace

ButtonWatcherControl::ButtonWatcherControl(PlayerManager *player, QObject *parent)
    : QObject(parent)
    , m_player(player)
    , m_connection(QDBusConnection::systemBus())
{
    if (!m_player) {
        qWarning() << "ButtonWatcherControl: PlayerManager not found";
        return;
    }
    if (!m_connection.isConnected()) {
        qWarning() << "ButtonWatcherControl: system D-Bus unavailable";
        return;
    }

    // D-Bus resolves a well-known sender in a match rule to the current owner,
    // so re-subscribe whenever buttonwatcher starts or is restarted.
    m_serviceWatcher = new QDBusServiceWatcher(QString::fromLatin1(kService), m_connection,
                                               QDBusServiceWatcher::WatchForRegistration
                                                   | QDBusServiceWatcher::WatchForUnregistration,
                                               this);
    connect(m_serviceWatcher, &QDBusServiceWatcher::serviceRegistered,
            this, &ButtonWatcherControl::connectSignals);
    connect(m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered,
            this, &ButtonWatcherControl::disconnectSignals);

    connectSignals();
}

ButtonWatcherControl::~ButtonWatcherControl()
{
    disconnectSignals();
}

void ButtonWatcherControl::connectSignals()
{
    if (!m_serviceWatcher || m_connected)
        return;

    const QString service = QString::fromLatin1(kService);
    const QString path = QString::fromLatin1(kPath);
    const QString iface = QString::fromLatin1(kInterface);

    const bool single = m_connection.connect(service, path, iface, QStringLiteral("SinglePress"),
                                             this, SLOT(onSinglePress()));
    const bool doublePress =
        m_connection.connect(service, path, iface, QStringLiteral("DoublePress"),
                             this, SLOT(onDoublePress()));
    const bool longPress = m_connection.connect(service, path, iface, QStringLiteral("LongPress"),
                                                this, SLOT(onLongPress()));
    m_connected = single || doublePress || longPress;
    if (!single || !doublePress || !longPress) {
        qWarning() << "ButtonWatcherControl: failed to subscribe to" << service
                   << m_connection.lastError().message();
        disconnectSignals();
        return;
    }

    qDebug() << "ButtonWatcherControl: connected to" << service;
}

void ButtonWatcherControl::disconnectSignals()
{
    if (!m_connected)
        return;

    const QString service = QString::fromLatin1(kService);
    const QString path = QString::fromLatin1(kPath);
    const QString iface = QString::fromLatin1(kInterface);

    m_connection.disconnect(service, path, iface, QStringLiteral("SinglePress"),
                            this, SLOT(onSinglePress()));
    m_connection.disconnect(service, path, iface, QStringLiteral("DoublePress"),
                            this, SLOT(onDoublePress()));
    m_connection.disconnect(service, path, iface, QStringLiteral("LongPress"),
                            this, SLOT(onLongPress()));
    m_connected = false;
}

void ButtonWatcherControl::onSinglePress()
{
    if (m_player)
        m_player->togglePlayPause();
}

void ButtonWatcherControl::onDoublePress()
{
    if (m_player)
        m_player->previous();
}

void ButtonWatcherControl::onLongPress()
{
    if (m_player)
        m_player->next();
}
