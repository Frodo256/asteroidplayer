#include "jellyfinclient.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>

JellyfinClient::JellyfinClient(QObject *parent)
    : QObject(parent)
{
}

void JellyfinClient::setCredentials(const QString &serverUrl, const QString &apiToken)
{
    m_serverUrl = serverUrl;
    m_apiToken = apiToken;
    m_userId.clear();
}

bool JellyfinClient::isConfigured() const
{
    return !m_serverUrl.isEmpty() && !m_apiToken.isEmpty();
}

bool JellyfinClient::opusSupported()
{
    // The watch GStreamer install may not include libgstopus.so. Check the
    // standard plugin locations before asking Jellyfin for Opus downloads.
    QStringList dirs = {
        QStringLiteral("/usr/lib/gstreamer-1.0"),
        QStringLiteral("/usr/lib64/gstreamer-1.0"),
        QStringLiteral("/usr/local/lib/gstreamer-1.0")
    };
    const QByteArray envPath = qgetenv("GST_PLUGIN_PATH");
    if (!envPath.isEmpty())
        dirs = QString::fromUtf8(envPath).split(QLatin1Char(':'), Qt::SkipEmptyParts) + dirs;

    for (const QString &dir : dirs) {
        if (QFileInfo::exists(dir + QStringLiteral("/libgstopus.so")))
            return true;
    }
    return false;
}

QString JellyfinClient::cacheExtension()
{
    return opusSupported() ? QStringLiteral("opus") : QStringLiteral("mp3");
}

QString JellyfinClient::serverUrl() const { return m_serverUrl; }
QString JellyfinClient::apiToken() const { return m_apiToken; }
QString JellyfinClient::userId() const { return m_userId; }

QNetworkRequest JellyfinClient::makeRequest(const QUrl &url) const
{
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AsteroidPlayer/0.1"));
    if (!m_apiToken.isEmpty())
        req.setRawHeader("X-Emby-Token", m_apiToken.toUtf8());
    return req;
}

QList<Track> JellyfinClient::parseItems(const QByteArray &data) const
{
    QList<Track> tracks;
    const QJsonObject root = QJsonDocument::fromJson(data).object();
    const QJsonArray items = root.value(QStringLiteral("Items")).toArray();
    tracks.reserve(items.size());
    for (const QJsonValue &v : items) {
        const QJsonObject o = v.toObject();
        Track t;
        t.id = o.value(QStringLiteral("Id")).toString();
        t.name = o.value(QStringLiteral("Name")).toString();
        t.album = o.value(QStringLiteral("Album")).toString();
        const QJsonArray artists = o.value(QStringLiteral("Artists")).toArray();
        QStringList artistNames;
        for (const QJsonValue &a : artists)
            artistNames << a.toString();
        if (artistNames.isEmpty())
            artistNames << o.value(QStringLiteral("AlbumArtist")).toString();
        artistNames.removeAll(QString());
        t.artist = artistNames.join(QStringLiteral(", "));
        const qint64 ticks = static_cast<qint64>(o.value(QStringLiteral("RunTimeTicks")).toDouble());
        t.durationMs = ticks / 10000; // 100ns ticks
        if (t.isValid())
            tracks.append(t);
    }
    return tracks;
}

QUrl JellyfinClient::streamUrl(const QString &itemId) const
{
    QUrl url(m_serverUrl + QStringLiteral("/Audio/") + itemId + QStringLiteral("/stream"));
    QUrlQuery q;
    // Prefer the original/static stream for playback: Jellyfin serves it with
    // HTTP range support, which makes scrubbing reliable on the watch.
    // If the source codec is unsupported, PlayerManager falls back to the
    // transcoded download URL and the cache also stores a transcoded copy.
    q.addQueryItem(QStringLiteral("static"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("api_key"), m_apiToken);
    if (!m_userId.isEmpty())
        q.addQueryItem(QStringLiteral("UserId"), m_userId);
    url.setQuery(q);
    return url;
}

QUrl JellyfinClient::downloadUrl(const QString &itemId) const
{
    const QString ext = cacheExtension();
    const QString codec = (ext == QLatin1String("opus")) ? QStringLiteral("opus") : QStringLiteral("mp3");
    const QString container = (ext == QLatin1String("opus")) ? QStringLiteral("ogg") : QStringLiteral("mp3");
    QUrl url(m_serverUrl + QStringLiteral("/Audio/") + itemId + QStringLiteral("/stream"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("static"), QStringLiteral("false"));
    q.addQueryItem(QStringLiteral("audioCodec"), codec);
    q.addQueryItem(QStringLiteral("audioBitRate"), QStringLiteral("128000"));
    q.addQueryItem(QStringLiteral("container"), container);
    q.addQueryItem(QStringLiteral("api_key"), m_apiToken);
    if (!m_userId.isEmpty())
        q.addQueryItem(QStringLiteral("UserId"), m_userId);
    url.setQuery(q);
    return url;
}

QNetworkReply *JellyfinClient::downloadTrack(const QString &itemId, QObject *parentObj)
{
    Q_UNUSED(parentObj)
    return m_nam.get(makeRequest(downloadUrl(itemId)));
}

QList<BrowseItem> JellyfinClient::parseBrowseItems(const QByteArray &data) const
{
    QList<BrowseItem> items;
    const QJsonObject root = QJsonDocument::fromJson(data).object();
    const QJsonArray arr = root.value(QStringLiteral("Items")).toArray();
    items.reserve(arr.size());
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        BrowseItem b;
        b.id = o.value(QStringLiteral("Id")).toString();
        b.name = o.value(QStringLiteral("Name")).toString();
        b.type = o.value(QStringLiteral("Type")).toString();
        b.collectionType = o.value(QStringLiteral("CollectionType")).toString();
        b.album = o.value(QStringLiteral("Album")).toString();
        const QJsonArray artists = o.value(QStringLiteral("Artists")).toArray();
        QStringList artistNames;
        for (const QJsonValue &a : artists)
            artistNames << a.toString();
        if (artistNames.isEmpty())
            artistNames << o.value(QStringLiteral("AlbumArtist")).toString();
        artistNames.removeAll(QString());
        b.artist = artistNames.join(QStringLiteral(", "));
        b.isFolder = o.value(QStringLiteral("IsFolder")).toBool(false);
        const qint64 ticks = static_cast<qint64>(o.value(QStringLiteral("RunTimeTicks")).toDouble());
        b.durationMs = ticks / 10000;
        if (!b.id.isEmpty())
            items.append(b);
    }
    return items;
}

void JellyfinClient::ensureUser(const std::function<void(bool, const QString &)> &cb)
{
    if (!isConfigured()) {
        cb(false, QStringLiteral("Jellyfin server is not configured"));
        return;
    }
    if (!m_userId.isEmpty()) {
        cb(true, QString());
        return;
    }

    QUrl url(m_serverUrl + QStringLiteral("/Users/Me"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("api_key"), m_apiToken);
    url.setQuery(q);

    QNetworkReply *reply = m_nam.get(makeRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, cb]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
            m_userId = obj.value(QStringLiteral("Id")).toString();
            if (!m_userId.isEmpty()) {
                emit userResolved();
                cb(true, QString());
                return;
            }
        }

        // Fallback: /Users/Me may reject API keys on some Jellyfin setups.
        QUrl usersUrl(m_serverUrl + QStringLiteral("/Users"));
        QUrlQuery uq;
        uq.addQueryItem(QStringLiteral("api_key"), m_apiToken);
        usersUrl.setQuery(uq);
        QNetworkReply *usersReply = m_nam.get(makeRequest(usersUrl));
        connect(usersReply, &QNetworkReply::finished, this, [this, usersReply, cb]() {
            usersReply->deleteLater();
            if (usersReply->error() != QNetworkReply::NoError) {
                cb(false, usersReply->errorString());
                return;
            }
            const QJsonArray users = QJsonDocument::fromJson(usersReply->readAll()).array();
            if (users.isEmpty()) {
                cb(false, QStringLiteral("No Jellyfin users found"));
                return;
            }
            m_userId = users.first().toObject().value(QStringLiteral("Id")).toString();
            if (m_userId.isEmpty()) {
                cb(false, QStringLiteral("Unable to resolve Jellyfin user"));
                return;
            }
            emit userResolved();
            cb(true, QString());
        });
    });
}

void JellyfinClient::fetchMusicViews(const QString &requestId)
{
    ensureUser([this, requestId](bool ok, const QString &error) {
        if (!ok) { emit browseFetchFailed(error, requestId); return; }
        QUrl url(m_serverUrl + QStringLiteral("/Users/") + m_userId + QStringLiteral("/Views"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("api_key"), m_apiToken);
        url.setQuery(q);
        QNetworkReply *reply = m_nam.get(makeRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply, requestId]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) { emit browseFetchFailed(reply->errorString(), requestId); return; }
            const QList<BrowseItem> items = parseBrowseItems(reply->readAll());
            // Prefer explicit music libraries; don't guess by name (can match "Audiobooks").
            QList<BrowseItem> music;
            for (const BrowseItem &it : items) {
                if (it.collectionType.compare(QStringLiteral("music"), Qt::CaseInsensitive) == 0)
                    music.append(it);
            }
            if (music.isEmpty()) {
                for (const BrowseItem &it : items) {
                    if (it.name.compare(QStringLiteral("Music"), Qt::CaseInsensitive) == 0)
                        music.append(it);
                }
            }
            emit browseFetched(music.isEmpty() ? items : music, requestId);
        });
    });
}

void JellyfinClient::fetchChildren(const QString &parentId, const QString &requestId)
{
    ensureUser([this, parentId, requestId](bool ok, const QString &error) {
        if (!ok) { emit browseFetchFailed(error, requestId); return; }
        QUrl url(m_serverUrl + QStringLiteral("/Users/") + m_userId + QStringLiteral("/Items"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("ParentId"), parentId);
        q.addQueryItem(QStringLiteral("Fields"), QStringLiteral("RunTimeTicks,AlbumArtist,Artists,Album,IsFolder"));
        q.addQueryItem(QStringLiteral("SortBy"), QStringLiteral("SortName"));
        q.addQueryItem(QStringLiteral("SortOrder"), QStringLiteral("Ascending"));
        q.addQueryItem(QStringLiteral("Limit"), QStringLiteral("500"));
        q.addQueryItem(QStringLiteral("api_key"), m_apiToken);
        url.setQuery(q);
        QNetworkReply *reply = m_nam.get(makeRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply, requestId]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) { emit browseFetchFailed(reply->errorString(), requestId); return; }
            emit browseFetched(parseBrowseItems(reply->readAll()), requestId);
        });
    });
}

void JellyfinClient::fetchAudioTracksRecursive(const QString &parentId, const QString &requestId)
{
    ensureUser([this, parentId, requestId](bool ok, const QString &error) {
        if (!ok) { emit audioTracksFetchFailed(error, requestId); return; }
        QUrl url(m_serverUrl + QStringLiteral("/Users/") + m_userId + QStringLiteral("/Items"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("ParentId"), parentId);
        q.addQueryItem(QStringLiteral("IncludeItemTypes"), QStringLiteral("Audio"));
        q.addQueryItem(QStringLiteral("Recursive"), QStringLiteral("true"));
        q.addQueryItem(QStringLiteral("Fields"), QStringLiteral("RunTimeTicks,AlbumArtist,Artists,Album"));
        q.addQueryItem(QStringLiteral("SortBy"), QStringLiteral("SortName"));
        q.addQueryItem(QStringLiteral("SortOrder"), QStringLiteral("Ascending"));
        q.addQueryItem(QStringLiteral("Limit"), QStringLiteral("1000"));
        q.addQueryItem(QStringLiteral("api_key"), m_apiToken);
        url.setQuery(q);
        QNetworkReply *reply = m_nam.get(makeRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply, requestId]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) { emit audioTracksFetchFailed(reply->errorString(), requestId); return; }
            emit audioTracksFetched(parseItems(reply->readAll()), requestId);
        });
    });
}

void JellyfinClient::checkConnection()
{
    if (!isConfigured()) {
        emit connectionChecked(false, QStringLiteral("Jellyfin server is not configured"));
        return;
    }

    // Always make a real request. Reusing the cached user id would report
    // "online" forever after the first successful lookup.
    QUrl url(m_serverUrl + QStringLiteral("/System/Info/Public"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("api_key"), m_apiToken);
    url.setQuery(q);

    QNetworkReply *reply = m_nam.get(makeRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit connectionChecked(false, reply->errorString());
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (obj.isEmpty()) {
            emit connectionChecked(false, QStringLiteral("Invalid Jellyfin response"));
            return;
        }
        emit connectionChecked(true, QString());
    });
}

