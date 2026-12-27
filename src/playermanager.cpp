#include "playermanager.h"

#include <QAudioDevice>
#include <QDateTime>
#include <QRandomGenerator>
#include <QSet>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>
#include <QtGlobal>

#include <QtMultimedia/private/qgstreamer_platformspecificinterface_p.h>

#include <algorithm>

PlayerManager::PlayerManager(QObject *parent)
    : QAbstractListModel(parent)
    , m_cache(&m_client, this)
{
    m_client.setCredentials(m_config.serverUrl(), m_config.apiToken());
    m_currentSink = sinkForCurrentOutput();
    rebuildPlayer(false);

    connect(&m_client, &JellyfinClient::connectionChecked, this, [this](bool online, const QString &) {
        const bool wasOffline = m_offline;
        setOffline(!online);
        if (wasOffline != m_offline) {
            rebuildVisibleQueue(resumeTrackId(), m_resumePositionMs, false);
            if (m_offline)
                setStatusText(QStringLiteral("Offline - showing cached tracks only"));
            else if (!m_fullQueue.isEmpty())
                setStatusText(QStringLiteral("Online - queue restored"));
        }
    });

    connect(&m_cache, &CacheManager::cacheStateChanged, this, [this]() {
        emit cacheStateChanged();
        updateCache();
    });
    connect(&m_cache, &CacheManager::cacheStatsChanged, this, &PlayerManager::cacheStatsChanged);
    connect(&m_cache, &CacheManager::trackCached, this, [this](const QString &itemId, const QString &path) {
        for (int i = 0; i < m_queue.size(); ++i) {
            if (m_queue.at(i).id == itemId) {
                const QModelIndex idx = index(i);
                emit dataChanged(idx, idx, {IsCachedRole});
                break;
            }
        }

        // If the currently playing track was being streamed, switch to the local
        // cached file once ready. Local files are reliably seekable on the watch.
        if (m_player && itemId == currentTrackId() && !path.isEmpty() && !m_player->source().isLocalFile()) {
            const bool hasActiveSeek = !m_pendingSeekTrackId.isEmpty();
            const qint64 pos = hasActiveSeek ? m_pendingSeekMs : m_player->position();
            const bool wasPlaying = playing();
            const QUrl local = QUrl::fromLocalFile(path);
            if (m_player->source() != local) {
                m_player->setSource(local);
                if (pos > 0)
                    startPendingSeek(itemId, pos);
                if (wasPlaying)
                    m_player->play();
                else if (pos > 0)
                    m_player->pause();
            }
        }

        updateCache();
    });

    m_pendingSeekTimer.setInterval(100);
    m_pendingSeekTimer.setSingleShot(false);
    connect(&m_pendingSeekTimer, &QTimer::timeout, this, &PlayerManager::retryPendingSeek);

    m_queueSaveTimer.setInterval(1000);
    m_queueSaveTimer.setSingleShot(true);
    connect(&m_queueSaveTimer, &QTimer::timeout, this, [this]() {
        m_queueSaveTimer.stop();
        savePlaybackState(true);
    });

    m_savePositionTimer.setInterval(15000);
    m_savePositionTimer.setSingleShot(false);
    connect(&m_savePositionTimer, &QTimer::timeout, this, [this]() {
        savePlaybackState();
    });
    m_savePositionTimer.start();

    // Restore the last persisted queue (playable offline/cached tracks remain usable).
    if (!loadCachedQueue(QString()))
        checkOnlineStatus();
}

PlayerManager::~PlayerManager()
{
    savePlaybackState(true);
}

int PlayerManager::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return m_queue.size();
}

QVariant PlayerManager::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_queue.size())
        return QVariant();
    const Track &t = m_queue.at(index.row());
    switch (role) {
    case TitleRole: return t.name;
    case ArtistRole: return t.artist;
    case AlbumRole: return t.album;
    case DurationRole: return t.durationMs;
    case DurationTextRole: return formatMs(t.durationMs);
    case ItemIdRole: return t.id;
    case IsCurrentRole: return index.row() == m_currentIndex;
    case IsCachedRole: return m_cache.hasCachedFile(t.id);
    default: return QVariant();
    }
}

QHash<int, QByteArray> PlayerManager::roleNames() const
{
    return {
        {TitleRole, "title"},
        {ArtistRole, "artist"},
        {AlbumRole, "album"},
        {DurationRole, "durationMs"},
        {DurationTextRole, "durationText"},
        {ItemIdRole, "itemId"},
        {IsCurrentRole, "isCurrent"},
        {IsCachedRole, "isCached"}
    };
}

bool PlayerManager::playing() const
{
    return m_player && m_player->playbackState() == QMediaPlayer::PlayingState;
}

int PlayerManager::currentIndex() const { return m_currentIndex; }
QString PlayerManager::currentTitle() const { return (m_currentIndex >= 0 && m_currentIndex < m_queue.size()) ? m_queue.at(m_currentIndex).name : QString(); }
QString PlayerManager::currentArtist() const { return (m_currentIndex >= 0 && m_currentIndex < m_queue.size()) ? m_queue.at(m_currentIndex).artist : QString(); }
QString PlayerManager::currentAlbum() const { return (m_currentIndex >= 0 && m_currentIndex < m_queue.size()) ? m_queue.at(m_currentIndex).album : QString(); }
QString PlayerManager::statusText() const { return m_statusText; }
bool PlayerManager::busy() const { return m_busy; }
bool PlayerManager::offline() const { return m_offline; }
bool PlayerManager::bluetoothConnected() const { return m_bluetoothConnected; }
bool PlayerManager::cacheDisabled() const { return m_cache.cacheDisabled(); }
QString PlayerManager::cacheWarning() const { return m_cache.cacheWarning(); }
int PlayerManager::cachedAheadCount() const { return m_cache.cachedAheadCount(); }
QString PlayerManager::cachedAheadTime() const { return formatMs(m_cache.cachedAheadMs()); }
bool PlayerManager::caching() const { return m_cache.caching(); }
qint64 PlayerManager::cacheSizeBytes() const { return m_cache.cacheSizeBytes(); }
int PlayerManager::queueCount() const { return m_queue.size(); }
bool PlayerManager::shuffled() const { return m_shuffled; }
qint64 PlayerManager::positionMs() const { return m_player ? m_player->position() : 0; }
qint64 PlayerManager::durationMs() const {
    const qint64 d = m_player ? m_player->duration() : 0;
    if (d > 0) return d;
    if (m_currentIndex >= 0 && m_currentIndex < m_queue.size()) return m_queue.at(m_currentIndex).durationMs;
    return 0;
}

void PlayerManager::setBluetoothConnected(bool connected)
{
    if (m_bluetoothConnected == connected)
        return;
    m_bluetoothConnected = connected;
    emit bluetoothConnectedChanged();

    const bool wasPlaying = playing();
    const QByteArray newSink = sinkForCurrentOutput();
    if (newSink != m_currentSink) {
        m_currentSink = newSink;
        // Rebuilding while disconnecting must never resume playback on the new
        // sink; the new player also starts async media discovery, so calling
        // play() would only be fulfilled once discovery completes.
        rebuildPlayer(true, connected);
    }

    if (!m_bluetoothConnected) {
        // Always pause on disconnect: play() may be pending on async media
        // discovery, in which case playing() is still false at this point.
        m_player->pause();
        if (wasPlaying)
            setStatusText(QStringLiteral("Bluetooth disconnected - playback paused"));
    }
}

void PlayerManager::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

void PlayerManager::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void PlayerManager::setOffline(bool offline)
{
    if (m_offline == offline)
        return;
    m_offline = offline;
    emit offlineChanged();
}

void PlayerManager::rebuildVisibleQueue(const QString &preferredTrackId, qint64 preferredPositionMs, bool autoplay)
{
    const QString keepId = !preferredTrackId.isEmpty() ? preferredTrackId : resumeTrackId();
    beginResetModel();
    m_queue.clear();
    for (const Track &t : m_fullQueue) {
        if (!m_offline || m_cache.hasCachedFile(t.id))
            m_queue.append(t);
    }

    m_currentIndex = -1;
    bool keepVisible = false;
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue.at(i).id == keepId) {
            m_currentIndex = i;
            keepVisible = true;
            break;
        }
    }
    if (m_currentIndex < 0 && !m_queue.isEmpty())
        m_currentIndex = 0;
    endResetModel();

    if (preferredPositionMs > 0 && keepVisible)
        startPendingSeek(keepId, preferredPositionMs);
    else if (!keepVisible)
        clearPendingSeek();

    emit queueChanged();
    emit currentIndexChanged();
    emit currentTrackChanged();
    updateCache();

    // If the authoritative track is hidden offline, leave already-loaded media
    // alone instead of silently switching to a different cached song.
    if (!m_queue.isEmpty() && (keepVisible || m_player->source().isEmpty()))
        loadCurrentTrack(autoplay);
}

void PlayerManager::purgeStaleCache()
{
    QSet<QString> keepIds;
    for (const Track &t : m_fullQueue)
        keepIds.insert(t.id);
    m_cache.purgeStaleFiles(keepIds);
}

void PlayerManager::checkOnlineStatus()
{
    if (!m_client.isConfigured()) {
        setOffline(true);
        rebuildVisibleQueue(resumeTrackId(), m_resumePositionMs, false);
        return;
    }
    m_client.checkConnection();
}

bool PlayerManager::loadCachedQueue(const QString &reason)
{
    const CacheManager::PersistedQueue cached = m_cache.loadPersistedQueue();
    if (cached.isEmpty())
        return false;

    m_fullQueue = cached.tracks;
    m_shuffled = cached.shuffled;
    m_unshuffledQueue = cached.unshuffledTracks;
    emit shuffledChanged();

    // Remove audio left over from a previously replaced queue. This also
    // prevents old cached files from being re-added to the restored queue.
    purgeStaleCache();

    // Start conservatively: hide uncached tracks until we confirm connectivity.
    setOffline(true);

    const qint64 pos = qMax<qint64>(0, cached.positionMs);
    setResumeTrack(cached.currentTrackId, pos);
    rebuildVisibleQueue(cached.currentTrackId, pos, false);
    setBusy(false);

    if (reason.isEmpty())
        setStatusText(m_queue.isEmpty()
            ? QStringLiteral("Restored queue - waiting for connection")
            : QStringLiteral("Offline - %1 cached tracks").arg(m_queue.size()));
    else
        setStatusText(reason);

    checkOnlineStatus();
    return true;
}

QString PlayerManager::currentTrackId() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_queue.size())
        return m_queue.at(m_currentIndex).id;
    return QString();
}

QString PlayerManager::resumeTrackId() const
{
    return m_resumeTrackId.isEmpty() ? currentTrackId() : m_resumeTrackId;
}

void PlayerManager::setResumeTrack(const QString &trackId, qint64 positionMs)
{
    if (m_resumeTrackId != trackId)
        m_lastSavedTrackId.clear();
    m_resumeTrackId = trackId;
    m_resumePositionMs = qMax<qint64>(0, positionMs);
}

void PlayerManager::clearPendingSeek()
{
    m_pendingSeekTimer.stop();
    m_pendingSeekMs = 0;
    m_pendingSeekTrackId.clear();
    m_pendingSeekRetries = 0;
}

void PlayerManager::retryPendingSeek()
{
    if (m_pendingSeekTrackId.isEmpty() || m_pendingSeekMs < 0) {
        clearPendingSeek();
        return;
    }
    if (++m_pendingSeekRetries > 40) {
        clearPendingSeek();
        return;
    }

    // Only retry while the loaded media is actually seekable.
    const QMediaPlayer::MediaStatus status = m_player->mediaStatus();
    if (status != QMediaPlayer::LoadedMedia && status != QMediaPlayer::BufferedMedia)
        return;
    if (m_player->duration() <= 0)
        return;

    m_player->setPosition(m_pendingSeekMs);
    if (qAbs(m_player->position() - m_pendingSeekMs) < 1500
        || (m_pendingSeekMs == 0 && m_player->position() <= 1500)
        || (m_pendingSeekMs > 0 && m_player->position() >= m_pendingSeekMs))
        clearPendingSeek();
}

void PlayerManager::startPendingSeek(const QString &trackId, qint64 positionMs)
{
    clearPendingSeek();
    if (trackId.isEmpty() || positionMs < 0)
        return;
    m_pendingSeekTrackId = trackId;
    m_pendingSeekMs = positionMs;
    retryPendingSeek();
    if (!m_pendingSeekTrackId.isEmpty())
        m_pendingSeekTimer.start();
}

void PlayerManager::scheduleQueueSave()
{
    if (!m_queueSaveTimer.isActive())
        m_queueSaveTimer.start();
}

void PlayerManager::savePlaybackState(bool force)
{
    const QList<Track> &toSave = m_fullQueue.isEmpty() ? m_queue : m_fullQueue;
    if (toSave.isEmpty())
        return;

    const QString id = resumeTrackId();
    qint64 pos = m_resumePositionMs;
    if (!m_pendingSeekTrackId.isEmpty() && m_pendingSeekTrackId == id && m_pendingSeekMs > 0)
        pos = m_pendingSeekMs;

    if (!force && id == m_lastSavedTrackId && pos == m_lastSavedPositionMs)
        return;
    m_lastSavedTrackId = id;
    m_lastSavedPositionMs = pos;
    m_cache.savePersistedQueue(toSave, id, pos, m_shuffled, m_unshuffledQueue);
}

void PlayerManager::refreshLibrary()
{
    // Manual queue mode: library browsing is used to build the queue.
    if (!m_client.isConfigured()) {
        if (m_queue.isEmpty())
            setStatusText(QStringLiteral("Configure Jellyfin in %1").arg(m_config.configPath()));
        else
            setStatusText(QStringLiteral("Offline - playing cached tracks"));
        return;
    }
    if (m_queue.isEmpty())
        setStatusText(QStringLiteral("Queue is empty - open Music Library"));
}

void PlayerManager::play()
{
    if (m_queue.isEmpty()) {
        setStatusText(QStringLiteral("Queue is empty - open Music Library"));
        return;
    }
    if (m_offline && !m_cache.hasCachedFile(currentTrackId())) {
        setStatusText(QStringLiteral("No cached track selected"));
        return;
    }
    applyEq();
    if (m_player->source().isEmpty())
        loadCurrentTrack(true);
    else
        m_player->play();
}

void PlayerManager::pause()
{
    m_player->pause();
}

void PlayerManager::togglePlayPause()
{
    if (playing())
        pause();
    else
        play();
}

void PlayerManager::setCacheDownloadsPaused(bool paused)
{
    m_cache.setDownloadsPaused(paused);
}

void PlayerManager::next()
{
    if (m_queue.isEmpty())
        return;
    const int nextIndex = m_currentIndex + 1;
    if (nextIndex >= m_queue.size()) {
        setStatusText(QStringLiteral("End of queue"));
        m_player->stop();
        return;
    }
    playIndex(nextIndex);
}

void PlayerManager::previous()
{
    if (m_queue.isEmpty())
        return;
    if (m_player->position() > 3000) {
        m_player->setPosition(0);
        m_resumePositionMs = 0;
        return;
    }
    const int prevIndex = m_currentIndex - 1;
    if (prevIndex < 0) {
        m_player->setPosition(0);
        m_resumePositionMs = 0;
        return;
    }
    playIndex(prevIndex);
}

void PlayerManager::seek(qint64 positionMs)
{
    if (m_queue.isEmpty())
        return;
    const qint64 dur = durationMs();
    qint64 target = positionMs;
    if (target < 0)
        target = 0;
    if (dur > 0 && target > dur)
        target = dur;

    const QString id = currentTrackId();
    if (!id.isEmpty())
        setResumeTrack(id, target);

    // Use the pending-seek retry path: some backends ignore or delay
    // setPosition(), which made scrubbing snap back to the old position.
    startPendingSeek(id, target);
    m_player->setPosition(target);
    scheduleQueueSave();
}

static QList<Track> tracksFromVariantList(const QVariantList &list)
{
    QList<Track> out;
    out.reserve(list.size());
    for (const QVariant &v : list) {
        const QVariantMap m = v.toMap();
        Track t;
        t.id = m.value(QStringLiteral("id")).toString();
        t.name = m.value(QStringLiteral("name")).toString();
        t.artist = m.value(QStringLiteral("artist")).toString();
        t.album = m.value(QStringLiteral("album")).toString();
        t.durationMs = static_cast<qint64>(m.value(QStringLiteral("durationMs")).toDouble());
        if (t.isValid())
            out.append(t);
    }
    return out;
}

static QList<Track> shuffledTracks(const QList<Track> &tracks)
{
    QList<Track> out = tracks;
    for (int i = out.size() - 1; i > 0; --i) {
        const int j = QRandomGenerator::global()->bounded(i + 1);
        std::swap(out[i], out[j]);
    }
    return out;
}

static void moveTrackToFront(QList<Track> &queue, const QString &id)
{
    for (int i = 0; i < queue.size(); ++i) {
        if (queue.at(i).id == id) {
            if (i > 0)
                queue.prepend(queue.takeAt(i));
            return;
        }
    }
}

void PlayerManager::addTracks(const QVariantList &tracks)
{
    const QList<Track> incoming = tracksFromVariantList(tracks);
    if (incoming.isEmpty())
        return;

    const bool wasEmpty = m_fullQueue.isEmpty();
    const QString keepId = resumeTrackId().isEmpty()
        ? (wasEmpty ? QString() : m_fullQueue.first().id)
        : resumeTrackId();

    QSet<QString> existingIds;
    for (const Track &t : m_fullQueue)
        existingIds.insert(t.id);
    QList<Track> newTracks;
    for (const Track &t : incoming) {
        if (!existingIds.contains(t.id)) {
            existingIds.insert(t.id);
            newTracks.append(t);
        }
    }
    if (newTracks.isEmpty())
        return;

    if (m_shuffled) {
        m_unshuffledQueue.append(newTracks);
        QList<Track> shuffledNew = shuffledTracks(newTracks);
        int insertPos = m_fullQueue.size();
        for (int i = 0; i < m_fullQueue.size(); ++i) {
            if (m_fullQueue.at(i).id == keepId) {
                insertPos = i + 1;
                break;
            }
        }
        for (int i = 0; i < shuffledNew.size(); ++i)
            m_fullQueue.insert(insertPos + i, shuffledNew.at(i));
    } else {
        m_fullQueue.append(newTracks);
    }

    // Update cache membership before rebuild triggers prefetch.
    purgeStaleCache();
    if (wasEmpty) {
        const QString firstId = m_fullQueue.first().id;
        setResumeTrack(firstId, 0);
        rebuildVisibleQueue(firstId, 0, false);
    } else {
        if (m_resumeTrackId.isEmpty())
            setResumeTrack(keepId, 0);
        rebuildVisibleQueue(keepId, 0, false);
    }
    setStatusText(QStringLiteral("Added %1 tracks").arg(newTracks.size()));
}

void PlayerManager::replaceQueue(const QVariantList &tracks)
{
    const QList<Track> incoming = tracksFromVariantList(tracks);
    const QString firstId = incoming.isEmpty() ? QString() : incoming.first().id;

    m_fullQueue = incoming;
    m_unshuffledQueue = incoming;
    if (m_shuffled && !incoming.isEmpty()) {
        m_fullQueue = shuffledTracks(incoming);
        moveTrackToFront(m_fullQueue, firstId);
    }

    setResumeTrack(firstId, 0);
    clearPendingSeek();
    purgeStaleCache();
    rebuildVisibleQueue(firstId, 0, !incoming.isEmpty());
    if (m_queue.isEmpty()) {
        m_player->stop();
        m_player->setSource(QUrl());
        setStatusText(QStringLiteral("Queue cleared"));
    } else {
        setStatusText(QStringLiteral("Playing %1 tracks").arg(m_queue.size()));
    }
}

void PlayerManager::toggleShuffle()
{
    if (m_fullQueue.isEmpty())
        return;

    const QString keepId = resumeTrackId();
    const qint64 pos = m_player->position() > 0 ? m_player->position() : m_pendingSeekMs;

    if (!m_shuffled) {
        m_unshuffledQueue = m_fullQueue;
        m_fullQueue = shuffledTracks(m_fullQueue);
        moveTrackToFront(m_fullQueue, keepId);
        m_shuffled = true;
    } else {
        m_fullQueue = m_unshuffledQueue.isEmpty() ? m_fullQueue : m_unshuffledQueue;
        m_shuffled = false;
        m_unshuffledQueue.clear();
    }

    rebuildVisibleQueue(keepId, pos, false);
    emit shuffledChanged();
    scheduleQueueSave();
    setStatusText(m_shuffled ? QStringLiteral("Shuffle on") : QStringLiteral("Shuffle off"));
}

static QSet<QString> idSetFromVariantList(const QVariantList &list)
{
    QSet<QString> ids;
    for (const QVariant &v : list) {
        QString id;
        if (v.userType() == QMetaType::QVariantMap)
            id = v.toMap().value(QStringLiteral("id")).toString();
        else
            id = v.toString();
        if (!id.isEmpty())
            ids.insert(id);
    }
    return ids;
}

static QList<Track> filterTracks(const QList<Track> &tracks, const QSet<QString> &ids)
{
    QList<Track> out;
    for (const Track &t : tracks) {
        if (!ids.contains(t.id))
            out.append(t);
    }
    return out;
}

void PlayerManager::removeTracks(const QVariantList &itemIds)
{
    const QSet<QString> ids = idSetFromVariantList(itemIds);
    if (ids.isEmpty())
        return;

    const QString keepId = resumeTrackId();
    const qint64 pos = m_player->position() > 0 ? m_player->position() : m_pendingSeekMs;
    const QList<Track> oldFull = m_fullQueue;
    const QList<Track> newFull = filterTracks(oldFull, ids);
    if (newFull.size() == oldFull.size())
        return;

    QString newKeep = keepId;
    if (ids.contains(keepId)) {
        bool found = false;
        for (const Track &t : oldFull) {
            if (!found) {
                if (t.id == keepId)
                    found = true;
                continue;
            }
            if (!ids.contains(t.id)) {
                newKeep = t.id;
                break;
            }
        }
        if (ids.contains(newKeep) || newKeep.isEmpty())
            newKeep = newFull.isEmpty() ? QString() : newFull.first().id;
    }

    const bool currentRemoved = ids.contains(keepId);
    m_fullQueue = newFull;
    if (m_shuffled)
        m_unshuffledQueue = filterTracks(m_unshuffledQueue, ids);

    if (m_fullQueue.isEmpty()) {
        setResumeTrack(QString(), 0);
        clearPendingSeek();
        beginResetModel();
        m_queue.clear();
        m_currentIndex = -1;
        endResetModel();
        m_player->stop();
        m_player->setSource(QUrl());
        emit queueChanged();
        emit currentIndexChanged();
        emit currentTrackChanged();
        savePlaybackState(true);
        purgeStaleCache();
        setStatusText(QStringLiteral("Queue cleared"));
        return;
    }

    if (currentRemoved)
        setResumeTrack(newKeep, 0);
    purgeStaleCache();
    rebuildVisibleQueue(newKeep, currentRemoved ? 0 : pos, false);
    setStatusText(QStringLiteral("Removed %1 tracks").arg(oldFull.size() - newFull.size()));
}

static QList<Track> reorderPlayNext(const QList<Track> &queue,
                                    const QString &currentId,
                                    const QSet<QString> &ids,
                                    int *movedCount)
{
    QList<Track> selected;
    QList<Track> before;
    QList<Track> after;
    QList<Track> current;
    bool found = false;

    for (const Track &t : queue) {
        if (t.id == currentId) {
            current.append(t);
            found = true;
            continue;
        }
        if (ids.contains(t.id)) {
            selected.append(t);
            continue;
        }
        if (!found)
            before.append(t);
        else
            after.append(t);
    }

    if (movedCount)
        *movedCount = selected.size();

    QList<Track> out = before;
    out.append(current);
    out.append(selected);
    out.append(after);
    if (!found) {
        // Current track is not in this queue variant; put selected first.
        out = selected;
        out.append(before);
        out.append(after);
    }
    return out;
}

void PlayerManager::playNext(const QVariantList &itemIds)
{
    const QSet<QString> ids = idSetFromVariantList(itemIds);
    if (ids.isEmpty())
        return;

    const QString keepId = !currentTrackId().isEmpty() ? currentTrackId() : resumeTrackId();
    const qint64 pos = m_player->position() > 0 ? m_player->position() : m_pendingSeekMs;
    const bool queueWasEmpty = m_fullQueue.isEmpty();
    int moved = 0;

    // Library selections may contain tracks that are not in the queue yet.
    QList<Track> base = m_fullQueue;
    QList<Track> newTracks;
    QSet<QString> existingIds;
    for (const Track &t : base)
        existingIds.insert(t.id);
    for (const Track &t : tracksFromVariantList(itemIds)) {
        if (!existingIds.contains(t.id)) {
            existingIds.insert(t.id);
            newTracks.append(t);
            base.append(t);
        }
    }

    if (m_shuffled) {
        // Keep the unshuffled snapshot in sync so toggling shuffle off cannot
        // drop tracks added by Play next.
        QSet<QString> unshuffledIds;
        for (const Track &t : m_unshuffledQueue)
            unshuffledIds.insert(t.id);
        for (const Track &t : newTracks) {
            if (!unshuffledIds.contains(t.id)) {
                unshuffledIds.insert(t.id);
                m_unshuffledQueue.append(t);
            }
        }
        QString unshuffledKeep = keepId;
        bool found = false;
        for (const Track &t : m_unshuffledQueue) {
            if (t.id == keepId) {
                found = true;
                break;
            }
        }
        if (!found && !m_unshuffledQueue.isEmpty())
            unshuffledKeep = m_unshuffledQueue.first().id;
        m_unshuffledQueue = reorderPlayNext(m_unshuffledQueue, unshuffledKeep, ids, nullptr);
    }

    m_fullQueue = reorderPlayNext(base, keepId, ids, &moved);
    if (moved == 0)
        return;

    // Refresh the cache membership before rebuild triggers prefetch.
    purgeStaleCache();
    const QString newKeep = queueWasEmpty && !m_fullQueue.isEmpty() ? m_fullQueue.first().id : keepId;
    if (queueWasEmpty)
        setResumeTrack(newKeep, 0);
    rebuildVisibleQueue(newKeep, queueWasEmpty ? 0 : pos, queueWasEmpty);
    setStatusText(queueWasEmpty
        ? QStringLiteral("Playing %1 tracks").arg(moved)
        : QStringLiteral("Playing %1 tracks next").arg(moved));
}

void PlayerManager::playIndex(int index)
{
    if (index < 0 || index >= m_queue.size())
        return;
    clearPendingSeek();
    const int old = m_currentIndex;
    m_currentIndex = index;
    setResumeTrack(m_queue.at(index).id, 0);
    if (old != m_currentIndex) {
        if (old >= 0 && old < m_queue.size())
            emit dataChanged(this->index(old), this->index(old), {IsCurrentRole});
        emit dataChanged(this->index(m_currentIndex), this->index(m_currentIndex), {IsCurrentRole});
        emit currentIndexChanged();
        emit currentTrackChanged();
    }
    updateCache();
    loadCurrentTrack(true);
}

void PlayerManager::loadCurrentTrack(bool autoplay)
{
    if (m_currentIndex < 0 || m_currentIndex >= m_queue.size())
        return;
    const Track &t = m_queue.at(m_currentIndex);
    QString source;
    const QString cached = m_cache.cachedFilePath(t.id);
    if (!cached.isEmpty()) {
        source = QUrl::fromLocalFile(cached).toString();
    } else {
        if (m_offline) {
            setStatusText(QStringLiteral("Track is not cached"));
            return;
        }
        source = m_client.streamUrl(t.id).toString();
        // Avoid Jellyfin HLS/segmented transcoding for live streams. Seeking in
        // those streams is unreliable on the watch GStreamer backend.
        QUrl url(source);
        QUrlQuery q(url);
        if (q.queryItemValue(QStringLiteral("static")) == QLatin1String("false")) {
            q.removeQueryItem(QStringLiteral("static"));
            q.removeQueryItem(QStringLiteral("audioCodec"));
            q.removeQueryItem(QStringLiteral("audioBitRate"));
            q.removeQueryItem(QStringLiteral("container"));
            q.addQueryItem(QStringLiteral("static"), QStringLiteral("true"));
            url.setQuery(q);
            source = url.toString();
        }
    }

    const bool wasPlaying = playing();
    const bool hasPendingSeek = !m_pendingSeekTrackId.isEmpty()
        && m_pendingSeekTrackId == t.id && m_pendingSeekMs > 0;
    const qint64 pendingPos = hasPendingSeek ? m_pendingSeekMs : 0;
    const QUrl newSource(source);
    const bool sameSource = !m_player->source().isEmpty() && m_player->source() == newSource;

    if (sameSource) {
        // Reordering the queue must not restart the current track.
        if (hasPendingSeek)
            startPendingSeek(t.id, pendingPos);
        else if (!autoplay && !wasPlaying)
            m_player->pause();
        if ((autoplay || wasPlaying) && !playing())
            m_player->play();
    } else {
        m_player->setSource(newSource);
        if (hasPendingSeek)
            startPendingSeek(t.id, pendingPos);
        if (autoplay || wasPlaying)
            m_player->play();
        else if (hasPendingSeek)
            m_player->pause();
    }

    const QString label = t.artist.isEmpty() ? t.name : t.artist + QStringLiteral(" - ") + t.name;
    setStatusText(m_offline ? QStringLiteral("Offline - %1").arg(label) : label);
}

QByteArray PlayerManager::gstSinkForBands(const QVector<double> &bands)
{
    bool hasNonZero = false;
    for (double v : bands) {
        if (!qFuzzyIsNull(v)) {
            hasNonZero = true;
            break;
        }
    }
    if (!hasNonZero)
        return QByteArrayLiteral("pulsesink");

    QStringList props;
    for (int i = 0; i < 10 && i < bands.size(); ++i)
        props << QStringLiteral("band%1=%2").arg(i).arg(bands.at(i), 0, 'f', 2);
    // Convert/resample around the EQ so it can negotiate with decoded audio.
    const QString sink = QStringLiteral("audioconvert ! audioresample ! equalizer-10bands %1 ! audioconvert ! audioresample ! pulsesink")
                             .arg(props.join(QLatin1Char(' ')));
    return sink.toUtf8();
}

QByteArray PlayerManager::sinkForCurrentOutput() const
{
    if (m_sinkFallback)
        return QByteArrayLiteral("pulsesink");
    const QVector<double> &bands = m_bluetoothConnected ? m_config.bluetoothEqBands() : m_config.speakerEqBands();
    return gstSinkForBands(bands);
}

QAudioDevice PlayerManager::audioDeviceForSink(const QByteArray &sink)
{
    if (sink.isEmpty() || sink == QByteArrayLiteral("pulsesink"))
        return QAudioDevice();

    auto *interface = QGStreamerPlatformSpecificInterface::instance();
    if (!interface) {
        qWarning() << "PlayerManager: GStreamer backend interface unavailable";
        return QAudioDevice();
    }

    const QAudioDevice device = interface->makeCustomGStreamerAudioOutput(sink);
    if (device.isNull())
        qWarning() << "PlayerManager: invalid GStreamer audio device for" << QString::fromUtf8(sink);
    return device;
}

void PlayerManager::rebuildPlayer(bool preserveState, bool resumePlayback)
{
    const QUrl source = (preserveState && m_player) ? m_player->source() : QUrl();
    const qint64 position = (preserveState && m_player && m_player->position() > 0) ? m_player->position() : m_resumePositionMs;
    const bool wasPlaying = preserveState && playing();
    const QString pendingSeekTrackId = m_pendingSeekTrackId;
    const qint64 pendingSeekMs = m_pendingSeekMs;
    const int pendingSeekRetries = m_pendingSeekRetries;

    if (m_player) {
        m_player->disconnect(this);
        m_player->stop();
        m_player->setAudioOutput(nullptr);
    }
    m_player.reset();
    m_audioOutput.reset();

    m_audioOutput.reset(new QAudioOutput());
    const QAudioDevice device = audioDeviceForSink(m_currentSink);
    if (device.isNull() && m_currentSink != QByteArrayLiteral("pulsesink"))
        qWarning() << "PlayerManager: custom EQ audio sink unavailable; using default output";
    m_audioOutput->setDevice(device);
    m_audioOutput->setVolume(1.0);
    m_player.reset(new QMediaPlayer());
    m_player->setAudioOutput(m_audioOutput.data());

    connect(m_player.data(), &QMediaPlayer::playbackStateChanged, this, [this]() {
        emit playbackStateChanged();
        if (!playing())
            savePlaybackState(true);
    });
    connect(m_player.data(), &QMediaPlayer::positionChanged, this, [this](qint64 position) {
        const QString visibleId = currentTrackId();
        if (!m_pendingSeekTrackId.isEmpty() && m_pendingSeekTrackId == visibleId && m_pendingSeekMs >= 0) {
            if (qAbs(position - m_pendingSeekMs) < 2000) {
                m_resumePositionMs = position;
                clearPendingSeek();
            }
        } else if (!visibleId.isEmpty() && visibleId == m_resumeTrackId) {
            m_resumePositionMs = position;
        }
        emit positionChanged();
    });
    connect(m_player.data(), &QMediaPlayer::durationChanged, this, [this](qint64) {
        emit durationChanged();
    });
    connect(m_player.data(), &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia)
            next();
    });
    connect(m_player.data(), &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &errorString) {
        const QString id = !currentTrackId().isEmpty() ? currentTrackId() : resumeTrackId();
        const QString cached = m_cache.cachedFilePath(id);
        const bool usingLocalFile = m_player->source().isLocalFile();
        if (!cached.isEmpty() && !usingLocalFile && m_player->source() != QUrl::fromLocalFile(cached)) {
            const bool wasPlayingNow = playing();
            m_player->setSource(QUrl::fromLocalFile(cached).toString());
            if (wasPlayingNow)
                m_player->play();
            setStatusText(QStringLiteral("Using cached audio - %1").arg(errorString));
            return;
        }
        const QUrl currentSource = m_player->source();
        const QUrl transcode = id.isEmpty() ? QUrl() : m_client.downloadUrl(id);
        if (!m_offline && !usingLocalFile && !transcode.isEmpty() && currentSource != transcode) {
            const bool wasPlayingNow = playing();
            m_player->setSource(transcode);
            if (wasPlayingNow)
                m_player->play();
            setStatusText(QStringLiteral("Using transcoded stream - %1").arg(errorString));
            return;
        }

        // If an EQ sink cannot be created on this target, fall back to plain
        // PulseAudio output so playback still works.
        if (!m_sinkFallback && m_currentSink != QByteArrayLiteral("pulsesink")) {
            m_sinkFallback = true;
            m_currentSink = QByteArrayLiteral("pulsesink");
            rebuildPlayer(true);
            setStatusText(QStringLiteral("EQ unavailable - using plain audio output"));
            return;
        }

        if (!m_offline) {
            setOffline(true);
            rebuildVisibleQueue(id, m_resumePositionMs, false);
        }
        if (!errorString.isEmpty())
            setStatusText(errorString);
    });

    if (!source.isEmpty()) {
        m_player->setSource(source);
        const QString trackId = !currentTrackId().isEmpty() ? currentTrackId() : m_resumeTrackId;
        if (!pendingSeekTrackId.isEmpty()) {
            m_pendingSeekTrackId = pendingSeekTrackId;
            m_pendingSeekMs = pendingSeekMs;
            m_pendingSeekRetries = pendingSeekRetries;
            startPendingSeek(pendingSeekTrackId, pendingSeekMs);
        } else if (position > 0 && !trackId.isEmpty()) {
            startPendingSeek(trackId, position);
        }
        if (wasPlaying && resumePlayback)
            m_player->play();
        else if (position > 0)
            m_player->pause();
    }
}

void PlayerManager::applyEq()
{
    m_sinkFallback = false;
    const QByteArray newSink = sinkForCurrentOutput();
    if (newSink == m_currentSink)
        return;
    m_currentSink = newSink;
    rebuildPlayer(true);
}

void PlayerManager::updateCache()
{
    scheduleQueueSave();
    m_cache.updateQueue(m_queue, m_currentIndex, m_fullQueue);
    if (!m_queue.isEmpty()) {
        const QModelIndex first = index(0);
        const QModelIndex last = index(m_queue.size() - 1);
        emit dataChanged(first, last, {IsCachedRole});
    }
}

QString PlayerManager::formatMs(qint64 ms) const
{
    if (ms <= 0)
        return QStringLiteral("0:00");
    const qint64 totalSeconds = ms / 1000;
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds % 3600) / 60;
    const qint64 seconds = totalSeconds % 60;
    if (hours > 0)
        return QStringLiteral("%1:%2:%3").arg(hours).arg(minutes, 2, 10, QLatin1Char('0')).arg(seconds, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0'));
}
