#ifndef CACHEMANAGER_H
#define CACHEMANAGER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTimer>

#include "jellyfinclient.h"
#include "track.h"

class QNetworkReply;

class CacheManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool cacheDisabled READ cacheDisabled NOTIFY cacheStateChanged)
    Q_PROPERTY(QString cacheWarning READ cacheWarning NOTIFY cacheStateChanged)
    Q_PROPERTY(int cachedAheadCount READ cachedAheadCount NOTIFY cacheStatsChanged)
    Q_PROPERTY(qint64 cachedAheadMs READ cachedAheadMs NOTIFY cacheStatsChanged)
    Q_PROPERTY(bool caching READ caching NOTIFY cacheStatsChanged)
    Q_PROPERTY(qint64 cacheSizeBytes READ cacheSizeBytes NOTIFY cacheStatsChanged)

public:
    struct PersistedQueue {
        QList<Track> tracks;
        QList<Track> unshuffledTracks;
        QString currentTrackId;
        qint64 positionMs = 0;
        bool shuffled = false;

        bool isEmpty() const { return tracks.isEmpty(); }
    };

    explicit CacheManager(JellyfinClient *client, QObject *parent = nullptr);

    bool cacheDisabled() const;
    QString cacheWarning() const;
    int cachedAheadCount() const;
    qint64 cachedAheadMs() const;
    bool caching() const;
    qint64 cacheSizeBytes() const;

    QString cachedFilePath(const QString &itemId) const;
    bool hasCachedFile(const QString &itemId) const;

    void updateQueue(const QList<Track> &visibleQueue, int currentIndex,
                     const QList<Track> &fullQueue);

    // Delete cached audio that no longer belongs to the active queue.
    // Downloads still in flight are kept.
    void purgeStaleFiles(const QSet<QString> &keepIds);

    void setDownloadsPaused(bool paused);
    bool downloadsPaused() const;

    void clear();

    // Persist track metadata so cached files remain a usable queue offline.
    void savePersistedQueue(const QList<Track> &queue,
                            const QString &currentTrackId,
                            qint64 positionMs = 0,
                            bool shuffled = false,
                            const QList<Track> &unshuffledQueue = QList<Track>());
    PersistedQueue loadPersistedQueue() const;

signals:
    void cacheStateChanged();
    void cacheStatsChanged();
    void trackCached(const QString &itemId, const QString &filePath);

private:
    struct CacheEntry {
        QString path;
        qint64 size = 0;
        qint64 lastAccess = 0;
    };

    QString cacheDirPath() const;
    QString configDirPath() const;
    QString persistedQueuePath() const;
    qint64 computeCacheLimitBytes(bool &disabled, QString &warning) const;
    void refreshCacheState();
    qint64 currentCacheSize() const;
    void scanExisting();
    qint64 estimateTrackBytes(const Track &t) const;
    qint64 cachedOrInflightSize() const;
    void enforceLimit(const QSet<QString> &protectedIds);
    void evictForSpace(qint64 neededBytes, const QSet<QString> &protectedIds,
                       bool allowAheadEviction);
    QSet<QString> protectedWindow() const;
    void prefetchAhead();
    void startDownload(const QString &itemId);
    void onDownloadFinished(QNetworkReply *reply, const QString &itemId, const QString &tmpPath);
    void updateStats();

    JellyfinClient *m_client = nullptr;
    QList<Track> m_queue;
    int m_currentIndex = -1;
    QHash<QString, CacheEntry> m_entries;
    QSet<QString> m_inFlight;
    QHash<QString, QPointer<QNetworkReply>> m_replies;
    QSet<QString> m_failedIds; // failed in this prefetch session; retried on queue change
    QSet<QString> m_keepIds; // ids belonging to the current (full) queue
    QTimer m_failedRetryTimer;
    bool m_cacheDisabled = false;
    bool m_downloadsPaused = false;
    QString m_cacheWarning;
    int m_cachedAheadCount = 0;
    qint64 m_cachedAheadMs = 0;
    qint64 m_cacheSizeBytes = 0;
    bool m_caching = false;
    qint64 m_cacheLimitBytes = 0;
};

#endif
