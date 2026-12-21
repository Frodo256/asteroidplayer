#include "librarybrowser.h"

#include <QDir>
#include <memory>

LibraryBrowser::LibraryBrowser(QObject *parent)
    : QAbstractListModel(parent)
{
    m_client.setCredentials(m_config.serverUrl(), m_config.apiToken());

    connect(&m_client, &JellyfinClient::browseFetched, this, [this](const QList<BrowseItem> &items, const QString &requestId) {
        if (requestId == m_rootRequestId) {
            m_rootRequestId.clear();
            // fetchMusicViews() already filters/prioritizes music views.
            if (!items.isEmpty()) {
                const BrowseItem &it = items.first();
                m_path.append({it.id, it.name});
                emit pathChanged();
                refresh();
                return;
            }
            beginResetModel();
            m_items.clear();
            endResetModel();
            setBusy(false);
            setStatusText(QStringLiteral("No music library"));
            return;
        }

        if (m_activeBrowseRequestId.isEmpty() || requestId != m_activeBrowseRequestId)
            return;
        m_activeBrowseRequestId.clear();

        beginResetModel();
        m_items = items;
        endResetModel();
        setBusy(false);
        if (m_items.isEmpty())
            setStatusText(QStringLiteral("Empty folder"));
        else
            setStatusText(QString());
    });

    connect(&m_client, &JellyfinClient::browseFetchFailed, this, [this](const QString &error, const QString &requestId) {
        if (requestId == m_rootRequestId) {
            m_rootRequestId.clear();
            setBusy(false);
            setStatusText(error);
            return;
        }
        if (m_activeBrowseRequestId.isEmpty() || requestId != m_activeBrowseRequestId)
            return;
        m_activeBrowseRequestId.clear();
        setBusy(false);
        setStatusText(error);
    });

    connect(&m_client, &JellyfinClient::audioTracksFetched, this, [this](const QList<Track> &tracks, const QString &requestId) {
        if (m_pendingTracksRequestId.isEmpty() || requestId != m_pendingTracksRequestId)
            return;
        m_pendingTracksRequestId.clear();

        for (const Track &t : tracks) {
            QVariantMap m;
            m.insert(QStringLiteral("id"), t.id);
            m.insert(QStringLiteral("name"), t.name);
            m.insert(QStringLiteral("artist"), t.artist);
            m.insert(QStringLiteral("album"), t.album);
            m.insert(QStringLiteral("durationMs"), t.durationMs);
            m_pendingTotalMs += t.durationMs;
            m_pendingDirectTracks.append(m);
        }

        if (!m_pendingFolderIds.isEmpty()) {
            m_pendingFolderIds.removeFirst(); // folder for the request just received
            if (!m_pendingFolderIds.isEmpty()) {
                m_pendingTracksRequestId = nextRequestId(QStringLiteral("tracks"));
                m_client.fetchAudioTracksRecursive(m_pendingFolderIds.first(), m_pendingTracksRequestId);
                return;
            }
        }

        setBusy(false);
        const QVariantList result = m_pendingDirectTracks;
        const qint64 totalMs = m_pendingTotalMs;
        const QString name = m_pendingSelectionName;
        m_pendingDirectTracks.clear();
        m_pendingTotalMs = 0;
        m_pendingFolderIds.clear();
        if (result.isEmpty()) {
            setStatusText(QStringLiteral("No tracks found"));
            return;
        }
        emit tracksReady(result, totalMs, name.isEmpty() ? QStringLiteral("Selection") : name);
    });

    connect(&m_client, &JellyfinClient::audioTracksFetchFailed, this, [this](const QString &error, const QString &requestId) {
        if (m_pendingTracksRequestId.isEmpty() || requestId != m_pendingTracksRequestId)
            return;
        m_pendingTracksRequestId.clear();
        m_pendingFolderIds.clear();
        m_pendingDirectTracks.clear();
        m_pendingTotalMs = 0;
        setBusy(false);
        setStatusText(error);
    });
}

int LibraryBrowser::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return m_items.size();
}

QVariant LibraryBrowser::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) return QVariant();
    const BrowseItem &it = m_items.at(index.row());
    switch (role) {
    case NameRole: return it.name;
    case ItemIdRole: return it.id;
    case TypeRole: return it.type;
    case IsFolderRole: return it.isFolder;
    case DurationMsRole: return it.durationMs;
    case DurationTextRole: return formatMs(it.durationMs);
    case SubtitleRole:
        if (it.isFolder) return it.type;
        if (!it.artist.isEmpty()) return it.artist;
        if (!it.album.isEmpty()) return it.album;
        return formatMs(it.durationMs);
    default: return QVariant();
    }
}

QHash<int, QByteArray> LibraryBrowser::roleNames() const
{
    return {
        {NameRole, "name"},
        {ItemIdRole, "itemId"},
        {TypeRole, "itemType"},
        {IsFolderRole, "isFolder"},
        {DurationMsRole, "durationMs"},
        {DurationTextRole, "durationText"},
        {SubtitleRole, "subtitle"}
    };
}

QString LibraryBrowser::currentTitle() const
{
    if (m_path.isEmpty()) return QStringLiteral("Music Library");
    return m_path.last().name;
}

bool LibraryBrowser::canGoUp() const { return !m_path.isEmpty(); }
bool LibraryBrowser::busy() const { return m_busy; }
QString LibraryBrowser::statusText() const { return m_statusText; }

QString LibraryBrowser::nextRequestId(const QString &prefix)
{
    return QStringLiteral("%1-%2").arg(prefix).arg(++m_requestCounter);
}

void LibraryBrowser::setBusy(bool busy)
{
    if (m_busy == busy) return;
    m_busy = busy;
    emit busyChanged();
}

void LibraryBrowser::setStatusText(const QString &text)
{
    if (m_statusText == text) return;
    m_statusText = text;
    emit statusTextChanged();
}

void LibraryBrowser::openRoot()
{
    m_path.clear();
    emit pathChanged();
    if (!m_client.isConfigured()) {
        setBusy(false);
        beginResetModel();
        m_items.clear();
        endResetModel();
        setStatusText(QStringLiteral("Configure Jellyfin in %1").arg(m_config.configPath()));
        return;
    }

    setBusy(true);
    setStatusText(QStringLiteral("Loading..."));
    // The permanent browseFetched handler matches the request id, so no
    // single-shot connection can leak when the request fails.
    m_rootRequestId = nextRequestId(QStringLiteral("root"));
    m_client.fetchMusicViews(m_rootRequestId);
}

void LibraryBrowser::refresh()
{
    if (!m_client.isConfigured()) {
        setBusy(false);
        setStatusText(QStringLiteral("Configure Jellyfin in %1").arg(m_config.configPath()));
        beginResetModel(); m_items.clear(); endResetModel();
        return;
    }
    setBusy(true);
    setStatusText(QStringLiteral("Loading..."));
    m_activeBrowseRequestId = nextRequestId(QStringLiteral("browse"));
    if (m_path.isEmpty())
        m_client.fetchMusicViews(m_activeBrowseRequestId);
    else
        m_client.fetchChildren(m_path.last().id, m_activeBrowseRequestId);
}

void LibraryBrowser::openIndex(int index)
{
    if (index < 0 || index >= m_items.size()) return;
    const BrowseItem &it = m_items.at(index);
    if (it.isFolder) {
        m_path.append({it.id, it.name});
        emit pathChanged();
        refresh();
    } else {
        fetchTracksForItem(index);
    }
}

void LibraryBrowser::goUp()
{
    if (m_path.isEmpty()) return;
    m_path.removeLast();
    emit pathChanged();
    refresh();
}

void LibraryBrowser::fetchTracksForItem(int index)
{
    if (index < 0 || index >= m_items.size()) return;
    const BrowseItem &it = m_items.at(index);
    fetchTracksForItemId(it.id, it.isFolder, it.name, it.durationMs);
}

void LibraryBrowser::fetchTracksForItemId(const QString &itemId, bool isFolder,
                                          const QString &name, qint64 durationMs)
{
    QString artist;
    QString album;
    QString resolvedName = name;
    qint64 resolvedDuration = durationMs;
    for (const BrowseItem &it : m_items) {
        if (it.id == itemId) {
            artist = it.artist;
            album = it.album;
            if (resolvedName.isEmpty())
                resolvedName = it.name;
            if (resolvedDuration <= 0)
                resolvedDuration = it.durationMs;
            break;
        }
    }

    QVariantMap item;
    item.insert(QStringLiteral("id"), itemId);
    item.insert(QStringLiteral("isFolder"), isFolder);
    item.insert(QStringLiteral("name"), resolvedName);
    item.insert(QStringLiteral("durationMs"), resolvedDuration);
    item.insert(QStringLiteral("artist"), artist);
    item.insert(QStringLiteral("album"), album);
    fetchTracksForItems(QVariantList{item});
}

void LibraryBrowser::fetchTracksForItems(const QVariantList &items)
{
    QVariantList directTracks;
    QStringList folderIds;
    qint64 directMs = 0;
    QStringList names;
    for (const QVariant &v : items) {
        const QVariantMap m = v.toMap();
        const bool isFolder = m.value(QStringLiteral("isFolder")).toBool();
        const QString name = m.value(QStringLiteral("name")).toString();
        if (!name.isEmpty()) names << name;
        if (isFolder) {
            folderIds << m.value(QStringLiteral("id")).toString();
            continue;
        }
        QVariantMap t;
        t.insert(QStringLiteral("id"), m.value(QStringLiteral("id")).toString());
        t.insert(QStringLiteral("name"), name);
        t.insert(QStringLiteral("artist"), m.value(QStringLiteral("artist")).toString());
        t.insert(QStringLiteral("album"), m.value(QStringLiteral("album")).toString());
        const qint64 d = static_cast<qint64>(m.value(QStringLiteral("durationMs")).toDouble());
        t.insert(QStringLiteral("durationMs"), d);
        directMs += d;
        directTracks.append(t);
    }

    m_pendingSelectionName = (names.size() == 1) ? names.first() : QStringLiteral("%1 items").arg(items.size());

    if (!folderIds.isEmpty()) {
        setBusy(true);
        setStatusText(QStringLiteral("Loading tracks..."));
        m_pendingDirectTracks = directTracks;
        m_pendingTotalMs = directMs;
        m_pendingFolderIds = folderIds;
        m_pendingTracksRequestId = nextRequestId(QStringLiteral("tracks"));
        m_client.fetchAudioTracksRecursive(m_pendingFolderIds.first(), m_pendingTracksRequestId);
        return;
    }

    // Direct selections are synchronous; invalidate any older async batch.
    m_pendingTracksRequestId.clear();
    m_pendingFolderIds.clear();
    m_pendingDirectTracks.clear();
    m_pendingTotalMs = 0;
    emit tracksReady(directTracks, directMs, m_pendingSelectionName);
}

QString LibraryBrowser::formatMs(qint64 ms) const
{
    if (ms <= 0) return QStringLiteral("0:00");
    const qint64 totalSeconds = ms / 1000;
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds % 3600) / 60;
    const qint64 seconds = totalSeconds % 60;
    if (hours > 0)
        return QStringLiteral("%1:%2:%3").arg(hours).arg(minutes, 2, 10, QLatin1Char('0')).arg(seconds, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0'));
}

QVariantList LibraryBrowser::tracksToVariantList(const QList<Track> &tracks) const
{
    QVariantList out;
    out.reserve(tracks.size());
    for (const Track &t : tracks) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), t.id);
        m.insert(QStringLiteral("name"), t.name);
        m.insert(QStringLiteral("artist"), t.artist);
        m.insert(QStringLiteral("album"), t.album);
        m.insert(QStringLiteral("durationMs"), t.durationMs);
        out.append(m);
    }
    return out;
}
