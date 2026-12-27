#include "btmediacontrol.h"

#include "playermanager.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDebug>
#include <QStringList>
#include <QTimer>
#include <QVariant>

#include <algorithm>

namespace {
const char *kPlayerObjectPath = "/org/asteroid/player/MediaPlayer2";
const char *kPlayerInterface = "org.mpris.MediaPlayer2.Player";
const char *kPropertiesInterface = "org.freedesktop.DBus.Properties";
const char *kBluezService = "org.bluez";
const char *kMedia1Interface = "org.bluez.Media1";
const char *kSystemdService = "org.freedesktop.systemd1";
const char *kSystemdPath = "/org/freedesktop/systemd1";
const char *kSystemdManagerInterface = "org.freedesktop.systemd1.Manager";
const char *kSystemdUnitInterface = "org.freedesktop.systemd1.Unit";
const char *kSystemdPropertiesInterface = "org.freedesktop.DBus.Properties";
const char *kMprisProxyUnit = "mpris-proxy.service";

using InterfaceMap = QMap<QString, QVariantMap>;
using ManagedObjects = QMap<QDBusObjectPath, InterfaceMap>;
} // namespace

Q_DECLARE_METATYPE(InterfaceMap)
Q_DECLARE_METATYPE(ManagedObjects)

MprisPlayerAdaptor::MprisPlayerAdaptor(PlayerManager *player, QObject *parent)
    : QDBusAbstractAdaptor(parent)
    , m_player(player)
{
}

QVariantMap MprisPlayerAdaptor::initialProperties() const
{
    QVariantMap props;
    props.insert(QStringLiteral("Identity"), QStringLiteral("AsteroidPlayer"));
    props.insert(QStringLiteral("PlaybackStatus"), playbackStatus());
    props.insert(QStringLiteral("Metadata"), metadata());
    props.insert(QStringLiteral("Position"), QVariant::fromValue<qlonglong>(position()));
    props.insert(QStringLiteral("CanGoNext"), canGoNext());
    props.insert(QStringLiteral("CanGoPrevious"), canGoPrevious());
    props.insert(QStringLiteral("CanPlay"), canPlay());
    props.insert(QStringLiteral("CanPause"), canPause());
    props.insert(QStringLiteral("CanSeek"), canSeek());
    props.insert(QStringLiteral("CanControl"), canControl());
    props.insert(QStringLiteral("Shuffle"), shuffle());
    props.insert(QStringLiteral("LoopStatus"), loopStatus());
    props.insert(QStringLiteral("Rate"), rate());
    props.insert(QStringLiteral("MinimumRate"), rate());
    props.insert(QStringLiteral("MaximumRate"), rate());
    props.insert(QStringLiteral("Volume"), volume());
    return props;
}

void MprisPlayerAdaptor::notifyProperties(const QStringList &names)
{
    // Qt's QDBusAbstractAdaptor does not emit PropertiesChanged for NOTIFY
    // signals; BlueZ (and other MPRIS clients) rely on it to track state.
    QVariantMap changed;
    for (const QString &name : names) {
        if (name == QStringLiteral("PlaybackStatus"))
            changed.insert(name, playbackStatus());
        else if (name == QStringLiteral("Metadata"))
            changed.insert(name, metadata());
        else if (name == QStringLiteral("Position"))
            changed.insert(name, QVariant::fromValue<qlonglong>(position()));
        else if (name == QStringLiteral("CanGoNext"))
            changed.insert(name, canGoNext());
        else if (name == QStringLiteral("CanGoPrevious"))
            changed.insert(name, canGoPrevious());
        else if (name == QStringLiteral("CanPlay"))
            changed.insert(name, canPlay());
        else if (name == QStringLiteral("CanPause"))
            changed.insert(name, canPause());
        else if (name == QStringLiteral("CanSeek"))
            changed.insert(name, canSeek());
        else if (name == QStringLiteral("Shuffle"))
            changed.insert(name, shuffle());
    }
    if (changed.isEmpty())
        return;

    QDBusMessage msg = QDBusMessage::createSignal(
        QString::fromLatin1(kPlayerObjectPath),
        QString::fromLatin1(kPropertiesInterface),
        QStringLiteral("PropertiesChanged"));
    msg << QString::fromLatin1(kPlayerInterface) << changed << QStringList();
    QDBusConnection::systemBus().send(msg);
}

void MprisPlayerAdaptor::emitSeeked(qlonglong positionUs)
{
    QDBusMessage msg = QDBusMessage::createSignal(
        QString::fromLatin1(kPlayerObjectPath),
        QString::fromLatin1(kPlayerInterface),
        QStringLiteral("Seeked"));
    msg << positionUs;
    QDBusConnection::systemBus().send(msg);
}

QString MprisPlayerAdaptor::playbackStatus() const
{
    if (!m_player || m_player->queueCount() <= 0)
        return QStringLiteral("Stopped");
    return m_player->playing() ? QStringLiteral("Playing") : QStringLiteral("Paused");
}

QVariantMap MprisPlayerAdaptor::metadata() const
{
    QVariantMap meta;
    if (!m_player || m_player->queueCount() <= 0 || m_player->currentIndex() < 0)
        return meta;

    const QString trackPath =
        QStringLiteral("/org/asteroid/player/track/%1").arg(m_player->currentIndex());
    meta.insert(QStringLiteral("mpris:trackid"),
                QVariant::fromValue(QDBusObjectPath(trackPath)));
    meta.insert(QStringLiteral("xesam:title"), m_player->currentTitle());
    const QString artist = m_player->currentArtist();
    meta.insert(QStringLiteral("xesam:artist"),
                artist.isEmpty() ? QStringList() : QStringList{artist});
    const QString album = m_player->currentAlbum();
    if (!album.isEmpty())
        meta.insert(QStringLiteral("xesam:album"), album);
    meta.insert(QStringLiteral("mpris:length"),
                QVariant::fromValue<qlonglong>(m_player->durationMs() * 1000));
    return meta;
}

qlonglong MprisPlayerAdaptor::position() const
{
    return m_player ? m_player->positionMs() * 1000 : 0;
}

bool MprisPlayerAdaptor::canGoNext() const
{
    return m_player && m_player->currentIndex() >= 0
           && m_player->currentIndex() + 1 < m_player->queueCount();
}

bool MprisPlayerAdaptor::canGoPrevious() const
{
    return m_player && (m_player->currentIndex() > 0 || m_player->positionMs() > 3000);
}

bool MprisPlayerAdaptor::canPlay() const
{
    return m_player && m_player->queueCount() > 0;
}

bool MprisPlayerAdaptor::canPause() const
{
    return canPlay();
}

bool MprisPlayerAdaptor::canSeek() const
{
    return m_player && m_player->queueCount() > 0;
}

bool MprisPlayerAdaptor::canControl() const
{
    return true;
}

bool MprisPlayerAdaptor::shuffle() const
{
    return m_player && m_player->shuffled();
}

void MprisPlayerAdaptor::setShuffle(bool shuffled)
{
    if (m_player && m_player->shuffled() != shuffled)
        m_player->toggleShuffle();
}

QString MprisPlayerAdaptor::loopStatus() const
{
    return QStringLiteral("None");
}

double MprisPlayerAdaptor::rate() const
{
    return 1.0;
}

double MprisPlayerAdaptor::volume() const
{
    return 1.0;
}

void MprisPlayerAdaptor::Play()
{
    if (m_player)
        m_player->play();
}

void MprisPlayerAdaptor::Pause()
{
    if (m_player)
        m_player->pause();
}

void MprisPlayerAdaptor::Stop()
{
    // PlayerManager has no stop that preserves the resume position; pause is
    // the closest equivalent for AVRCP Stop.
    if (m_player)
        m_player->pause();
}

void MprisPlayerAdaptor::PlayPause()
{
    if (m_player)
        m_player->togglePlayPause();
}

void MprisPlayerAdaptor::Next()
{
    if (m_player)
        m_player->next();
}

void MprisPlayerAdaptor::Previous()
{
    if (m_player)
        m_player->previous();
}

void MprisPlayerAdaptor::Seek(qlonglong Offset)
{
    if (!m_player)
        return;
    qint64 target = m_player->positionMs() + Offset / 1000;
    if (target < 0)
        target = 0;
    if (m_player->durationMs() > 0 && target > m_player->durationMs())
        target = m_player->durationMs();
    m_player->seek(target);
    emitSeeked(target * 1000);
}

void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &TrackId, qlonglong Position)
{
    Q_UNUSED(TrackId);
    if (!m_player)
        return;
    qint64 target = Position / 1000;
    if (target < 0)
        target = 0;
    if (m_player->durationMs() > 0 && target > m_player->durationMs())
        target = m_player->durationMs();
    m_player->seek(target);
    emitSeeked(target * 1000);
}

void MprisPlayerAdaptor::OpenUri(const QString &Uri)
{
    Q_UNUSED(Uri);
}

void MprisPlayerAdaptor::Release()
{
    // BlueZ calls Release when unregistering the player.
    qDebug() << "BtMediaControl: Release called by BlueZ";
}

BtMediaControl::BtMediaControl(PlayerManager *player, QObject *parent)
    : QObject(parent)
    , m_player(player)
    , m_connection(QDBusConnection::systemBus())
{
    if (!m_player) {
        qWarning() << "BtMediaControl: PlayerManager not found";
        return;
    }
    if (!m_connection.isConnected()) {
        qWarning() << "BtMediaControl: system D-Bus unavailable";
        return;
    }

    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ManagedObjects>();

    m_object = new QObject(this);
    m_adaptor = new MprisPlayerAdaptor(m_player, m_object);
    if (!m_connection.registerObject(QString::fromLatin1(kPlayerObjectPath), m_object,
                                     QDBusConnection::ExportAdaptors)) {
        qWarning() << "BtMediaControl: failed to register MPRIS object";
        return;
    }

    const QStringList kQueueProps{
        QStringLiteral("PlaybackStatus"), QStringLiteral("Metadata"),
        QStringLiteral("CanGoNext"), QStringLiteral("CanGoPrevious"),
        QStringLiteral("CanPlay"), QStringLiteral("CanPause"),
        QStringLiteral("CanSeek")};

    connect(m_player, &PlayerManager::playbackStateChanged, this, [this]() {
        m_adaptor->notifyProperties({QStringLiteral("PlaybackStatus")});
    });
    connect(m_player, &PlayerManager::currentTrackChanged, this, [this, kQueueProps]() {
        m_adaptor->notifyProperties(kQueueProps);
    });
    connect(m_player, &PlayerManager::durationChanged, this, [this, kQueueProps]() {
        m_adaptor->notifyProperties(kQueueProps);
    });
    connect(m_player, &PlayerManager::currentIndexChanged, this, [this, kQueueProps]() {
        m_adaptor->notifyProperties(kQueueProps);
    });
    connect(m_player, &PlayerManager::queueChanged, this, [this, kQueueProps]() {
        m_adaptor->notifyProperties(kQueueProps);
    });
    connect(m_player, &PlayerManager::shuffledChanged, this, [this]() {
        m_adaptor->notifyProperties({QStringLiteral("Shuffle")});
    });

    m_watcher = new QDBusServiceWatcher(QString::fromLatin1(kBluezService), m_connection,
                                       QDBusServiceWatcher::WatchForRegistration
                                           | QDBusServiceWatcher::WatchForUnregistration,
                                       this);
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered,
            this, &BtMediaControl::registerWithBluez);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered,
            this, [this](const QString &) {
                m_registered = false;
                m_adapterPath.clear();
                m_registrationAttempts = 0;
            });

    // AsteroidOS's mpris-proxy registers its own player with BlueZ for the
    // watch-as-CT use case. BlueZ assigns the first registered player to
    // incoming AVRCP passthrough commands, so stop the proxy while this app is
    // active to receive headset playback buttons.
    stopMprisProxy();
    registerWithBluez();
}

BtMediaControl::~BtMediaControl()
{
    restoreMprisProxy();
    if (m_registered && !m_adapterPath.isEmpty()) {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QString::fromLatin1(kBluezService), m_adapterPath,
            QString::fromLatin1(kMedia1Interface), QStringLiteral("UnregisterPlayer"));
        msg << QVariant::fromValue(QDBusObjectPath(QString::fromLatin1(kPlayerObjectPath)));
        m_connection.call(msg, QDBus::NoBlock);
    }
    if (m_object)
        m_connection.unregisterObject(QString::fromLatin1(kPlayerObjectPath));
}

void BtMediaControl::registerWithBluez()
{
    if (!m_adaptor) {
        qWarning() << "BtMediaControl: m_adaptor is null";
        return;
    }

    auto retry = [this]() {
        if (++m_registrationAttempts <= 5)
            QTimer::singleShot(3000, this, &BtMediaControl::registerWithBluez);
    };

    QDBusInterface manager(QString::fromLatin1(kBluezService), QStringLiteral("/"),
                           QStringLiteral("org.freedesktop.DBus.ObjectManager"), m_connection);
    if (!manager.isValid()) {
        retry();
        return;
    }
    const QDBusReply<ManagedObjects> objects = manager.call(QStringLiteral("GetManagedObjects"));
    if (!objects.isValid()) {
        qWarning() << "BtMediaControl: GetManagedObjects failed:" << objects.error().message();
        retry();
        return;
    }

    QString adapterPath;
    for (auto it = objects.value().constBegin(); it != objects.value().constEnd(); ++it) {
        if (it.value().contains(QStringLiteral("org.bluez.Adapter1"))) {
            adapterPath = it.key().path();
            break;
        }
    }
    if (adapterPath.isEmpty()) {
        qWarning() << "BtMediaControl: no BlueZ adapter found";
        retry();
        return;
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kBluezService), adapterPath,
        QString::fromLatin1(kMedia1Interface), QStringLiteral("RegisterPlayer"));
    msg << QVariant::fromValue(QDBusObjectPath(QString::fromLatin1(kPlayerObjectPath)))
        << QVariant::fromValue(m_adaptor->initialProperties());
    const QDBusMessage result = m_connection.call(msg);
    if (result.type() == QDBusMessage::ReplyMessage) {
        m_adapterPath = adapterPath;
        m_registered = true;
        m_registrationAttempts = 0;
        qDebug() << "BtMediaControl: registered with BlueZ at" << m_adapterPath;
    } else {
        m_registered = false;
        qWarning() << "BtMediaControl: RegisterPlayer failed:" << result.errorMessage();
        retry();
    }
}

void BtMediaControl::stopMprisProxy()
{
    const QDBusConnection session = QDBusConnection::sessionBus();
    if (!session.isConnected())
        return;

    QDBusInterface manager(QString::fromLatin1(kSystemdService),
                           QString::fromLatin1(kSystemdPath),
                           QString::fromLatin1(kSystemdManagerInterface), session);
    if (!manager.isValid()) {
        qWarning() << "BtMediaControl: systemd user manager unavailable";
        return;
    }

    const QString unit = QString::fromLatin1(kMprisProxyUnit);
    const QDBusReply<QDBusObjectPath> unitPath = manager.call(QStringLiteral("GetUnit"), unit);
    if (!unitPath.isValid())
        return;

    QDBusInterface properties(QString::fromLatin1(kSystemdService),
                              unitPath.value().path(),
                              QString::fromLatin1(kSystemdPropertiesInterface), session);
    const QDBusReply<QVariant> activeState =
        properties.call(QStringLiteral("Get"),
                        QString::fromLatin1(kSystemdUnitInterface),
                        QStringLiteral("ActiveState"));
    if (!activeState.isValid() || activeState.value().toString() != QStringLiteral("active"))
        return;

    const QDBusMessage result = manager.call(QStringLiteral("StopUnit"),
                                             unit, QStringLiteral("replace"));
    if (result.type() == QDBusMessage::ReplyMessage) {
        m_stoppedMprisProxy = true;
        qDebug() << "BtMediaControl: stopped" << unit;
    } else {
        qWarning() << "BtMediaControl: failed to stop" << unit << result.errorMessage();
    }
}

void BtMediaControl::restoreMprisProxy()
{
    if (!m_stoppedMprisProxy)
        return;
    m_stoppedMprisProxy = false;

    QDBusInterface manager(QString::fromLatin1(kSystemdService),
                           QString::fromLatin1(kSystemdPath),
                           QString::fromLatin1(kSystemdManagerInterface),
                           QDBusConnection::sessionBus());
    if (!manager.isValid())
        return;

    const QDBusMessage result = manager.call(QStringLiteral("StartUnit"),
                                             QString::fromLatin1(kMprisProxyUnit),
                                             QStringLiteral("replace"));
    if (result.type() != QDBusMessage::ReplyMessage)
        qWarning() << "BtMediaControl: failed to restart" << kMprisProxyUnit
                   << result.errorMessage();
}
