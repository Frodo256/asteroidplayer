#include "cachemanager.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSaveFile>
#include <QStorageInfo>

#include <algorithm>

namespace {
constexpr qint64 MB = 1024 * 1024;
constexpr qint64 MaxCacheBytes = 500 * MB;
constexpr qint64 ReserveBytes = 100 * MB;
constexpr int PreviousTracksBuffer = 5;
}

CacheManager::CacheManager(JellyfinClient *client, QObject *parent)
    : QObject(parent)
    , m_client(client)
{
    // Older versions stored queue.json inside the audio cache, where a
    // low-storage clear() could delete it before the queue was restored.
    // Migrate it to the config directory before any cache clearing happens.
    const QString legacyQueuePath = cacheDirPath() + QStringLiteral("/queue.json");
    if (!QFileInfo::exists(persistedQueuePath()) && QFileInfo::exists(legacyQueuePath)) {
        QDir().mkpath(configDirPath());
        if (!QFile::rename(legacyQueuePath, persistedQueuePath()))
            QFile::copy(legacyQueuePath, persistedQueuePath());
    }

    m_failedRetryTimer.setSingleShot(true);
    connect(&m_failedRetryTimer, &QTimer::timeout, this, [this]() {
        m_failedIds.clear();
        prefetchAhead();
    });

    QDir().mkpath(cacheDirPath());
    scanExisting();
    refreshCacheState();
    if (m_cacheDisabled)
        clear();
    updateStats();
}

bool CacheManager::cacheDisabled() const { return m_cacheDisabled; }
QString CacheManager::cacheWarning() const { return m_cacheWarning; }
int CacheManager::cachedAheadCount() const { return m_cachedAheadCount; }
qint64 CacheManager::cachedAheadMs() const { return m_cachedAheadMs; }
bool CacheManager::caching() const { return m_caching; }
qint64 CacheManager::cacheSizeBytes() const { return m_cacheSizeBytes; }

QString CacheManager::cacheDirPath() const
{
    return QDir::homePath() + QStringLiteral("/AudioCache");
}

QString CacheManager::configDirPath() const
{
    return QDir::homePath() + QStringLiteral("/.config/asteroidplayer");
}

QString CacheManager::persistedQueuePath() const
{
    return configDirPath() + QStringLiteral("/queue.json");
}

static QJsonArray tracksToJson(const QList<Track> &tracks)
{
    QJsonArray arr;
    for (const Track &t : tracks) {
        if (!t.isValid())
            continue;
        QJsonObject item;
        item.insert(QStringLiteral("id"), t.id);
        item.insert(QStringLiteral("name"), t.name);
        item.insert(QStringLiteral("artist"), t.artist);
        item.insert(QStringLiteral("album"), t.album);
        item.insert(QStringLiteral("durationMs"), t.durationMs);
        arr.append(item);
    }
    return arr;
}

static QList<Track> tracksFromJson(const QJsonArray &items)
{
    QList<Track> out;
    for (const QJsonValue &value : items) {
        const QJsonObject item = value.toObject();
        Track t;
        t.id = item.value(QStringLiteral("id")).toString();
        t.name = item.value(QStringLiteral("name")).toString();
        t.artist = item.value(QStringLiteral("artist")).toString();
        t.album = item.value(QStringLiteral("album")).toString();
        t.durationMs = static_cast<qint64>(item.value(QStringLiteral("durationMs")).toDouble());
        if (t.isValid())
            out.append(t);
    }
    return out;
}

void CacheManager::savePersistedQueue(const QList<Track> &queue,
                                      const QString &currentTrackId,
                                      qint64 positionMs,
                                      bool shuffled,
                                      const QList<Track> &unshuffledQueue)
{
    QDir().mkpath(configDirPath());

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("format"), m_client ? m_client->cacheExtension() : QStringLiteral("mp3"));
    root.insert(QStringLiteral("currentTrackId"), currentTrackId);
    root.insert(QStringLiteral("positionMs"), static_cast<double>(qMax<qint64>(0, positionMs)));
    root.insert(QStringLiteral("shuffled"), shuffled);
    root.insert(QStringLiteral("tracks"), tracksToJson(queue));
    if (shuffled && !unshuffledQueue.isEmpty())
        root.insert(QStringLiteral("unshuffledTracks"), tracksToJson(unshuffledQueue));

    QSaveFile file(persistedQueuePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

CacheManager::PersistedQueue CacheManager::loadPersistedQueue() const
{
    PersistedQueue result;

    QFile file(persistedQueuePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return result;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return result;
    const QJsonObject root = doc.object();
    // Older V1.1 files have no version field; accept them and rewrite with a
    // version on the next save. Reject only explicitly unknown versions.
    const QJsonValue version = root.value(QStringLiteral("version"));
    if (!version.isUndefined() && version.toInt(0) != 1)
        return result; // unsupported queue format

    // "format" is informational: cached files are re-scanned on startup using
    // the format this build can actually play.
    result.tracks = tracksFromJson(root.value(QStringLiteral("tracks")).toArray());
    result.unshuffledTracks = tracksFromJson(root.value(QStringLiteral("unshuffledTracks")).toArray());
    result.shuffled = root.value(QStringLiteral("shuffled")).toBool(false);
    result.positionMs = static_cast<qint64>(root.value(QStringLiteral("positionMs")).toDouble(0));
    const QString currentTrackId = root.value(QStringLiteral("currentTrackId")).toString();

    if (result.tracks.isEmpty())
        return PersistedQueue();

    bool currentFound = false;
    for (const Track &t : result.tracks) {
        if (t.id == currentTrackId) {
            currentFound = true;
            break;
        }
    }
    result.currentTrackId = currentFound ? currentTrackId : result.tracks.first().id;
    if (result.unshuffledTracks.isEmpty())
        result.unshuffledTracks = result.tracks;
    if (!result.shuffled)
        result.unshuffledTracks.clear();
    return result;
}

void CacheManager::scanExisting()
{
    m_entries.clear();
    QDir dir(cacheDirPath());
    if (!dir.exists())
        return;

    const QString expectedSuffix = m_client ? m_client->cacheExtension() : QStringLiteral("mp3");
    const QStringList audioSuffixes = {
        QStringLiteral("opus"), QStringLiteral("ogg"), QStringLiteral("mp3"),
        QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("flac")
    };

    const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &fi : files) {
        const QString suffix = fi.suffix();
        if (suffix == QLatin1String("part")) {
            QFile::remove(fi.absoluteFilePath());
            continue;
        }
        if (suffix != expectedSuffix) {
            if (audioSuffixes.contains(suffix))
                QFile::remove(fi.absoluteFilePath());
            continue;
        }
        const QString id = fi.completeBaseName();
        if (id.isEmpty())
            continue;
        CacheEntry e;
        e.path = fi.absoluteFilePath();
        e.size = fi.size();
        e.lastAccess = fi.lastModified().toMSecsSinceEpoch();
        m_entries.insert(id, e);
    }
}

qint64 CacheManager::computeCacheLimitBytes(bool &disabled, QString &warning) const
{
    QStorageInfo storage(cacheDirPath());
    if (!storage.isValid() || !storage.isReady()) {
        disabled = false;
        warning.clear();
        return MaxCacheBytes;
    }
    const qint64 realFree = storage.bytesAvailable();
    // The low-storage guard uses actual free space, as specified. For the size
    // limit, bytesAvailable() already counts cache files as used; add them back
    // so the limit does not shrink by exactly the amount we cache (which would
    // stop prefetch from ever stabilising on large queues).
    const qint64 available = realFree + currentCacheSize();
    if (realFree < ReserveBytes) {
        disabled = true;
        warning = QStringLiteral("Low storage: cache disabled (<100 MB free)");
        return 0;
    }
    disabled = false;
    warning.clear();
    const qint64 limitByFree = available - ReserveBytes;
    return qMin(MaxCacheBytes, qMax<qint64>(0, limitByFree));
}

void CacheManager::refreshCacheState()
{
    bool disabled = false;
    QString warning;
    m_cacheLimitBytes = computeCacheLimitBytes(disabled, warning);
    if (disabled != m_cacheDisabled || warning != m_cacheWarning) {
        m_cacheDisabled = disabled;
        m_cacheWarning = warning;
        emit cacheStateChanged();
    }
}

qint64 CacheManager::currentCacheSize() const
{
    qint64 total = 0;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        total += it.value().size;
    return total;
}

qint64 CacheManager::estimateTrackBytes(const Track &t) const
{
    // 128 kbit/s, plus a small container overhead.
    if (t.durationMs > 0)
        return (128000LL / 8LL) * (t.durationMs / 1000LL) + 256 * 1024;
    return 4 * MB;
}

qint64 CacheManager::cachedOrInflightSize() const
{
    qint64 total = currentCacheSize();
    // Reserve space for downloads already in flight (best-effort estimate).
    for (auto it = m_inFlight.constBegin(); it != m_inFlight.constEnd(); ++it) {
        if (hasCachedFile(*it))
            continue;
        for (const Track &t : m_queue) {
            if (t.id == *it) {
                total += estimateTrackBytes(t);
                break;
            }
        }
    }
    return total;
}

QString CacheManager::cachedFilePath(const QString &itemId) const
{
    auto it = m_entries.constFind(itemId);
    if (it != m_entries.constEnd() && QFileInfo::exists(it.value().path))
        return it.value().path;
    return QString();
}

bool CacheManager::hasCachedFile(const QString &itemId) const
{
    return !cachedFilePath(itemId).isEmpty();
}

void CacheManager::clear()
{
    QDir dir(cacheDirPath());
    if (dir.exists()) {
        // Only remove cache files. Metadata such as queue.json lives in the
        // config directory now, but keep any other non-audio file safe too.
        const QStringList cacheSuffixes = {
            QStringLiteral("opus"), QStringLiteral("ogg"), QStringLiteral("mp3"),
            QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("flac"),
            QStringLiteral("part")
        };
        const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : files) {
            if (cacheSuffixes.contains(fi.suffix(), Qt::CaseInsensitive))
                QFile::remove(fi.absoluteFilePath());
        }
    }
    for (auto it = m_replies.begin(); it != m_replies.end(); ++it) {
        if (it.value())
            it.value()->abort();
    }
    m_replies.clear();
    m_entries.clear();
    m_inFlight.clear();
    m_failedIds.clear();
    m_failedRetryTimer.stop();
    updateStats();
}

void CacheManager::purgeStaleFiles(const QSet<QString> &keepIds)
{
    m_keepIds = keepIds;
    QDir dir(cacheDirPath());
    if (!dir.exists())
        return;

    const QStringList audioSuffixes = {
        QStringLiteral("opus"), QStringLiteral("ogg"), QStringLiteral("mp3"),
        QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("flac")
    };

    bool removed = false;
    const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo &fi : files) {
        QString name = fi.fileName();
        const bool isPart = name.endsWith(QLatin1String(".part"));
        if (isPart)
            name.chop(5); // length of ".part"
        if (!audioSuffixes.contains(QFileInfo(name).suffix(), Qt::CaseInsensitive))
            continue; // keep queue.json and other non-audio files
        const QString id = QFileInfo(name).completeBaseName();
        if (id.isEmpty() || keepIds.contains(id) || m_inFlight.contains(id))
            continue;
        if (QFile::remove(fi.absoluteFilePath())) {
            if (!isPart)
                m_entries.remove(id);
            removed = true;
        }
    }

    if (removed)
        updateStats();
}

void CacheManager::updateQueue(const QList<Track> &visibleQueue, int currentIndex,
                               const QList<Track> &fullQueue)
{
    // The full queue is authoritative for download membership. It must be set
    // before prefetchAhead() runs, otherwise newly added tracks are rejected
    // by the m_keepIds guard in startDownload().
    QSet<QString> newKeepIds;
    for (const Track &t : fullQueue)
        newKeepIds.insert(t.id);

    // Only a real queue/track change resets the failure list. updateQueue() is
    // also called after every successful download, and clearing there would
    // make a persistently broken track be retried after every single track.
    if (currentIndex != m_currentIndex || newKeepIds != m_keepIds) {
        m_keepIds = newKeepIds;
        m_failedIds.clear();
        m_failedRetryTimer.stop();
    }

    m_queue = visibleQueue;
    m_currentIndex = currentIndex;

    refreshCacheState();
    if (m_cacheDisabled) {
        clear();
        return;
    }

    // Protect only the current track + a small buffer behind it. Tracks far
    // behind the current position are eligible for eviction when space is
    // needed for tracks ahead (or to wrap around to the start of the queue).
    enforceLimit(protectedWindow());
    prefetchAhead();
    updateStats();
}

QSet<QString> CacheManager::protectedWindow() const
{
    QSet<QString> ids;
    if (m_currentIndex < 0 || m_queue.isEmpty())
        return ids;
    // Keep the current track and a 5-track buffer behind it, even when the
    // cache has to make room for tracks ahead.
    const int start = qMax(0, m_currentIndex - PreviousTracksBuffer);
    const int end = qMin(m_currentIndex, m_queue.size() - 1);
    for (int i = start; i <= end; ++i)
        ids.insert(m_queue.at(i).id);
    return ids;
}

void CacheManager::enforceLimit(const QSet<QString> &protectedIds)
{
    evictForSpace(0, protectedIds, false);
}

void CacheManager::evictForSpace(qint64 neededBytes, const QSet<QString> &protectedIds,
                                 bool allowAheadEviction)
{
    qint64 size = cachedOrInflightSize();
    if (size + neededBytes <= m_cacheLimitBytes)
        return;

    // Eviction priority (lowest value goes first):
    //  0 - files no longer in the queue
    //  1 - tracks behind current, farthest behind first
    //  2 - tracks ahead of current, farthest ahead first (fallback only)
    QHash<QString, int> indexById;
    indexById.reserve(m_queue.size());
    for (int i = 0; i < m_queue.size(); ++i)
        indexById.insert(m_queue.at(i).id, i);

    QHash<QString, int> priority;
    for (const QString &id : m_entries.keys()) {
        const int idx = indexById.value(id, -1);
        if (idx < 0)
            priority.insert(id, 0);
        else if (idx < m_currentIndex)
            priority.insert(id, 1 + idx); // farthest behind first
        else if (allowAheadEviction)
            priority.insert(id, 2 * m_queue.size() + 2 - idx); // farthest ahead first
        else
            priority.insert(id, 3 * m_queue.size() + idx);
    }

    QList<QString> ids = priority.keys();
    std::sort(ids.begin(), ids.end(), [this, &priority](const QString &a, const QString &b) {
        if (priority.value(a) != priority.value(b))
            return priority.value(a) < priority.value(b);
        return m_entries.value(a).lastAccess < m_entries.value(b).lastAccess;
    });

    for (const QString &id : ids) {
        if (size + neededBytes <= m_cacheLimitBytes)
            break;
        if (protectedIds.contains(id))
            continue;
        if (!allowAheadEviction && indexById.value(id, -1) > m_currentIndex)
            continue;
        const CacheEntry e = m_entries.value(id);
        QFile::remove(e.path);
        size -= e.size;
        m_entries.remove(id);
    }
}

void CacheManager::setDownloadsPaused(bool paused)
{
    if (m_downloadsPaused == paused)
        return;
    m_downloadsPaused = paused;
    if (m_downloadsPaused) {
        for (auto it = m_replies.begin(); it != m_replies.end(); ++it) {
            if (it.value())
                it.value()->abort();
        }
        // Replies are removed in onDownloadFinished(); keep the in-flight set in
        // sync now so prefetchAhead() can restart them when resumed.
        m_inFlight.clear();
        m_replies.clear();
        updateStats();
        return;
    }
    prefetchAhead();
    updateStats();
}

bool CacheManager::downloadsPaused() const
{
    return m_downloadsPaused;
}

void CacheManager::prefetchAhead()
{
    if (m_downloadsPaused || m_cacheDisabled || !m_client || !m_client->isConfigured())
        return;
    if (m_queue.isEmpty() || m_currentIndex < 0 || m_currentIndex >= m_queue.size())
        return;

    // Only one download at a time: avoids competing with playback on the watch.
    if (!m_inFlight.isEmpty())
        return;

    // Priority:
    // 1) current track
    // 2) tracks ahead of current
    // 3) tracks before current (wrap around to the start of the queue)
    QList<int> candidates;
    candidates.append(m_currentIndex);
    for (int i = m_currentIndex + 1; i < m_queue.size(); ++i)
        candidates.append(i);
    for (int i = 0; i < m_currentIndex; ++i)
        candidates.append(i);

    for (int idx : candidates) {
        const Track &t = m_queue.at(idx);
        if (hasCachedFile(t.id) || m_inFlight.contains(t.id) || m_failedIds.contains(t.id))
            continue;

        const qint64 needed = estimateTrackBytes(t);
        if (cachedOrInflightSize() + needed > m_cacheLimitBytes) {
            // Always keep the current track and its 5-track buffer behind it.
            QSet<QString> protectedIds = protectedWindow();

            if (idx > m_currentIndex) {
                // Ahead tracks have priority over wrap-around tracks: protect
                // the cached ones closer to the current track.
                for (int i = m_currentIndex + 1; i < idx; ++i) {
                    const QString id = m_queue.at(i).id;
                    if (hasCachedFile(id) || m_inFlight.contains(id))
                        protectedIds.insert(id);
                }
            } else {
                // Filling from the start of the queue: never evict cached
                // tracks ahead of the current one.
                for (int i = m_currentIndex + 1; i < m_queue.size(); ++i) {
                    const QString id = m_queue.at(i).id;
                    if (hasCachedFile(id) || m_inFlight.contains(id))
                        protectedIds.insert(id);
                }
            }

            // Normally we evict tracks behind current. With a current track
            // near the start of a very long queue there may be none left; in
            // that case evict the farthest cached tracks ahead instead.
            evictForSpace(needed, protectedIds, true);
            if (cachedOrInflightSize() + needed > m_cacheLimitBytes)
                continue; // cannot fit without touching protected tracks
        }

        startDownload(t.id);
        break;
    }
}

void CacheManager::startDownload(const QString &itemId)
{
    if (m_downloadsPaused || m_cacheDisabled || itemId.isEmpty() || m_inFlight.contains(itemId) || hasCachedFile(itemId))
        return;
    // A download from a queue that has since been replaced must not be written.
    if (!m_keepIds.isEmpty() && !m_keepIds.contains(itemId))
        return;
    QNetworkReply *reply = m_client->downloadTrack(itemId, this);
    if (!reply)
        return;
    m_inFlight.insert(itemId);
    m_replies.insert(itemId, reply);
    updateStats();
    QDir().mkpath(cacheDirPath());
    const QString tmpPath = cacheDirPath() + QStringLiteral("/") + itemId + QStringLiteral(".") +
                            m_client->cacheExtension() + QStringLiteral(".part");
    connect(reply, &QNetworkReply::finished, this, [this, reply, itemId, tmpPath]() {
        onDownloadFinished(reply, itemId, tmpPath);
    });
}

void CacheManager::onDownloadFinished(QNetworkReply *reply, const QString &itemId, const QString &tmpPath)
{
    reply->deleteLater();
    m_inFlight.remove(itemId);
    m_replies.remove(itemId);

    // Always keep the prefetch chain alive: a single failed track used to stop
    // all further caching until the next queue/track change.
    auto fail = [this, itemId, tmpPath]() {
        QFile::remove(tmpPath);
        // Aborts caused by pause-for-scrub are intentional; retry them at once
        // when downloads resume instead of skipping this prefetch pass.
        if (!m_downloadsPaused) {
            m_failedIds.insert(itemId);
            m_failedRetryTimer.start(15000);
        }
        updateStats();
        if (!m_downloadsPaused && !m_cacheDisabled)
            prefetchAhead();
    };

    if (!m_keepIds.isEmpty() && !m_keepIds.contains(itemId)) {
        QFile::remove(tmpPath);
        updateStats();
        if (!m_downloadsPaused)
            prefetchAhead();
        return;
    }

    if (reply->error() != QNetworkReply::NoError) {
        fail();
        return;
    }

    const QByteArray data = reply->readAll();
    if (data.isEmpty()) {
        fail();
        return;
    }

    // Re-check limits. This also clears a previous low-storage disable once
    // free space has recovered.
    refreshCacheState();
    if (m_cacheDisabled) {
        QFile::remove(tmpPath);
        clear();
        return;
    }

    if (currentCacheSize() + data.size() > m_cacheLimitBytes) {
        fail();
        return;
    }

    QSaveFile f(tmpPath);
    if (!f.open(QIODevice::WriteOnly)) {
        fail();
        return;
    }
    f.write(data);
    if (!f.commit()) {
        fail();
        return;
    }

    const QString finalPath = cacheDirPath() + QStringLiteral("/") + itemId + QStringLiteral(".") +
                              m_client->cacheExtension();
    QFile::remove(finalPath);
    if (!QFile::rename(tmpPath, finalPath)) {
        fail();
        return;
    }

    CacheEntry e;
    e.path = finalPath;
    e.size = QFileInfo(finalPath).size();
    e.lastAccess = QDateTime::currentMSecsSinceEpoch();
    m_entries.insert(itemId, e);
    m_failedIds.remove(itemId);
    emit trackCached(itemId, finalPath);
    updateStats();
    prefetchAhead();
}

void CacheManager::updateStats()
{
    int count = 0;
    qint64 ms = 0;
    // Count every cached track ahead of the current one. A failed download
    // must not make the counter freeze at the first gap.
    for (int i = m_currentIndex + 1; i < m_queue.size(); ++i) {
        const Track &t = m_queue.at(i);
        if (hasCachedFile(t.id)) {
            count++;
            ms += t.durationMs;
        }
    }
    const qint64 size = currentCacheSize();
    const bool caching = !m_inFlight.isEmpty();
    if (count != m_cachedAheadCount || ms != m_cachedAheadMs ||
        size != m_cacheSizeBytes || caching != m_caching) {
        m_cachedAheadCount = count;
        m_cachedAheadMs = ms;
        m_cacheSizeBytes = size;
        m_caching = caching;
        emit cacheStatsChanged();
    }
}
