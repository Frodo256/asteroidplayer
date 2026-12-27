#ifndef BTMEDIACONTROL_H
#define BTMEDIACONTROL_H

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QObject>
#include <QString>
#include <QVariantMap>

class PlayerManager;
class QDBusServiceWatcher;

// Exposes the player as an MPRIS 2.2 Player object on the system bus so BlueZ
// can bridge AVRCP playback commands from connected Bluetooth headsets.
class MprisPlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus NOTIFY playbackStatusChanged)
    Q_PROPERTY(QVariantMap Metadata READ metadata NOTIFY metadataChanged)
    Q_PROPERTY(qlonglong Position READ position NOTIFY positionChanged)
    Q_PROPERTY(bool CanGoNext READ canGoNext NOTIFY queueStateChanged)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious NOTIFY queueStateChanged)
    Q_PROPERTY(bool CanPlay READ canPlay NOTIFY queueStateChanged)
    Q_PROPERTY(bool CanPause READ canPause NOTIFY queueStateChanged)
    Q_PROPERTY(bool CanSeek READ canSeek NOTIFY queueStateChanged)
    Q_PROPERTY(bool CanControl READ canControl CONSTANT)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle NOTIFY shuffleChanged)
    Q_PROPERTY(QString LoopStatus READ loopStatus CONSTANT)
    Q_PROPERTY(double Rate READ rate CONSTANT)
    Q_PROPERTY(double MinimumRate READ rate CONSTANT)
    Q_PROPERTY(double MaximumRate READ rate CONSTANT)
    Q_PROPERTY(double Volume READ volume CONSTANT)

public:
    explicit MprisPlayerAdaptor(PlayerManager *player, QObject *parent = nullptr);

    QVariantMap initialProperties() const;
    void notifyProperties(const QStringList &names);

    QString playbackStatus() const;
    QVariantMap metadata() const;
    qlonglong position() const;
    bool canGoNext() const;
    bool canGoPrevious() const;
    bool canPlay() const;
    bool canPause() const;
    bool canSeek() const;
    bool canControl() const;
    bool shuffle() const;
    void setShuffle(bool shuffled);
    QString loopStatus() const;
    double rate() const;
    double volume() const;

signals:
    void playbackStatusChanged();
    void metadataChanged();
    void positionChanged();
    void queueStateChanged();
    void shuffleChanged();

public slots:
    void Play();
    void Pause();
    void Stop();
    void PlayPause();
    void Next();
    void Previous();
    void Seek(qlonglong Offset);
    void SetPosition(const QDBusObjectPath &TrackId, qlonglong Position);
    void OpenUri(const QString &Uri);
    void Release();

private:
    void emitSeeked(qlonglong positionUs);

    PlayerManager *m_player;
};

class BtMediaControl : public QObject
{
    Q_OBJECT

public:
    explicit BtMediaControl(PlayerManager *player, QObject *parent = nullptr);
    ~BtMediaControl() override;

private slots:
    void registerWithBluez();

private:
    void stopMprisProxy();
    void restoreMprisProxy();

    PlayerManager *m_player = nullptr;
    QDBusConnection m_connection;
    QObject *m_object = nullptr;
    MprisPlayerAdaptor *m_adaptor = nullptr;
    QDBusServiceWatcher *m_watcher = nullptr;
    QString m_adapterPath;
    bool m_registered = false;
    bool m_stoppedMprisProxy = false;
    int m_registrationAttempts = 0;
};

#endif // BTMEDIACONTROL_H
