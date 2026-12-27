#ifndef PLAYERMANAGER_H
#define PLAYERMANAGER_H

#include <QAbstractListModel>
#include <QAudioDevice>
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QObject>
#include <QScopedPointer>
#include <QTimer>

#include "cachemanager.h"
#include "configmanager.h"
#include "jellyfinclient.h"
#include "track.h"

class PlayerManager : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool playing READ playing NOTIFY playbackStateChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY currentTrackChanged)
    Q_PROPERTY(QString currentArtist READ currentArtist NOTIFY currentTrackChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool offline READ offline NOTIFY offlineChanged)
    Q_PROPERTY(bool bluetoothConnected READ bluetoothConnected WRITE setBluetoothConnected NOTIFY bluetoothConnectedChanged)
    Q_PROPERTY(bool cacheDisabled READ cacheDisabled NOTIFY cacheStateChanged)
    Q_PROPERTY(QString cacheWarning READ cacheWarning NOTIFY cacheStateChanged)
    Q_PROPERTY(int cachedAheadCount READ cachedAheadCount NOTIFY cacheStatsChanged)
    Q_PROPERTY(QString cachedAheadTime READ cachedAheadTime NOTIFY cacheStatsChanged)
    Q_PROPERTY(bool caching READ caching NOTIFY cacheStatsChanged)
    Q_PROPERTY(qint64 cacheSizeBytes READ cacheSizeBytes NOTIFY cacheStatsChanged)
    Q_PROPERTY(int queueCount READ queueCount NOTIFY queueChanged)
    Q_PROPERTY(bool shuffled READ shuffled NOTIFY shuffledChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY durationChanged)

public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        ArtistRole,
        AlbumRole,
        DurationRole,
        DurationTextRole,
        ItemIdRole,
        IsCurrentRole,
        IsCachedRole
    };

    explicit PlayerManager(QObject *parent = nullptr);
    ~PlayerManager() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool playing() const;
    int currentIndex() const;
    QString currentTitle() const;
    QString currentArtist() const;
    QString currentAlbum() const;
    QString statusText() const;
    bool busy() const;
    bool offline() const;
    bool bluetoothConnected() const;
    bool cacheDisabled() const;
    QString cacheWarning() const;
    int cachedAheadCount() const;
    QString cachedAheadTime() const;
    bool caching() const;
    qint64 cacheSizeBytes() const;
    int queueCount() const;
    bool shuffled() const;
    qint64 positionMs() const;
    qint64 durationMs() const;

    void setBluetoothConnected(bool connected);

    Q_INVOKABLE void refreshLibrary();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void playIndex(int index);
    Q_INVOKABLE void seek(qint64 positionMs);

    Q_INVOKABLE void addTracks(const QVariantList &tracks);
    Q_INVOKABLE void replaceQueue(const QVariantList &tracks);
    Q_INVOKABLE void toggleShuffle();
    Q_INVOKABLE void removeTracks(const QVariantList &itemIds);
    Q_INVOKABLE void playNext(const QVariantList &itemIds);
    Q_INVOKABLE void setCacheDownloadsPaused(bool paused);

signals:
    void playbackStateChanged();
    void currentIndexChanged();
    void currentTrackChanged();
    void statusTextChanged();
    void busyChanged();
    void offlineChanged();
    void bluetoothConnectedChanged();
    void cacheStateChanged();
    void cacheStatsChanged();
    void queueChanged();
    void shuffledChanged();
    void positionChanged();
    void durationChanged();

private:
    void setStatusText(const QString &text);
    void setBusy(bool busy);
    void setOffline(bool offline);
    bool loadCachedQueue(const QString &reason);
    void rebuildVisibleQueue(const QString &preferredTrackId, qint64 preferredPositionMs, bool autoplay);
    void purgeStaleCache();
    void checkOnlineStatus();
    QString currentTrackId() const;
    QString resumeTrackId() const;
    void setResumeTrack(const QString &trackId, qint64 positionMs = 0);
    void startPendingSeek(const QString &trackId, qint64 positionMs);
    void clearPendingSeek();
    void retryPendingSeek();
    void scheduleQueueSave();
    void savePlaybackState(bool force = false);
    void loadCurrentTrack(bool autoplay);
    void applyEq();
    void rebuildPlayer(bool preserveState, bool resumePlayback = true);
    QByteArray sinkForCurrentOutput() const;
    static QByteArray gstSinkForBands(const QVector<double> &bands);
    static QAudioDevice audioDeviceForSink(const QByteArray &sink);
    void updateCache();
    QString formatMs(qint64 ms) const;

    ConfigManager m_config;
    JellyfinClient m_client;
    CacheManager m_cache;
    QScopedPointer<QMediaPlayer> m_player;
    QScopedPointer<QAudioOutput> m_audioOutput;
    QByteArray m_currentSink;
    bool m_sinkFallback = false;
    QList<Track> m_queue;
    QList<Track> m_fullQueue;
    QList<Track> m_unshuffledQueue;
    bool m_shuffled = false;
    int m_currentIndex = -1;
    QString m_statusText;
    bool m_busy = false;
    bool m_offline = false;
    bool m_bluetoothConnected = false;

    // Authoritative resume state. It can refer to a track that is currently
    // hidden because it is uncached while offline.
    QString m_resumeTrackId;
    qint64 m_resumePositionMs = 0;

    qint64 m_pendingSeekMs = 0;
    QString m_pendingSeekTrackId;
    int m_pendingSeekRetries = 0;
    QTimer m_pendingSeekTimer;

    QTimer m_queueSaveTimer;
    QTimer m_savePositionTimer;
    qint64 m_lastSavedPositionMs = -1;
    QString m_lastSavedTrackId;
};

#endif
