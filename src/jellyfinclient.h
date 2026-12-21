#ifndef JELLYFINCLIENT_H
#define JELLYFINCLIENT_H

#include <QNetworkAccessManager>
#include <QObject>
#include <functional>
#include <QUrl>

#include "track.h"

struct BrowseItem {
    QString id;
    QString name;
    QString type;
    QString collectionType;
    QString artist;
    QString album;
    bool isFolder = false;
    qint64 durationMs = 0;
};

class JellyfinClient : public QObject
{
    Q_OBJECT

public:
    explicit JellyfinClient(QObject *parent = nullptr);

    void setCredentials(const QString &serverUrl, const QString &apiToken);
    bool isConfigured() const;

    static bool opusSupported();
    static QString cacheExtension();

    QUrl streamUrl(const QString &itemId) const;
    QUrl downloadUrl(const QString &itemId) const;
    QNetworkReply *downloadTrack(const QString &itemId, QObject *parentObj = nullptr);

    QString serverUrl() const;
    QString apiToken() const;
    QString userId() const;

    // Library browser
    void fetchMusicViews(const QString &requestId = QString());
    void fetchChildren(const QString &parentId, const QString &requestId = QString());
    void fetchAudioTracksRecursive(const QString &parentId, const QString &requestId = QString());
    void checkConnection();

signals:
    void userResolved();

    void browseFetched(const QList<BrowseItem> &items, const QString &requestId);
    void browseFetchFailed(const QString &error, const QString &requestId);
    void audioTracksFetched(const QList<Track> &tracks, const QString &requestId);
    void audioTracksFetchFailed(const QString &error, const QString &requestId);
    void connectionChecked(bool online, const QString &error);

private:
    void ensureUser(const std::function<void(bool, const QString &)> &cb);
    QNetworkRequest makeRequest(const QUrl &url) const;
    QList<Track> parseItems(const QByteArray &data) const;
    QList<BrowseItem> parseBrowseItems(const QByteArray &data) const;

    QNetworkAccessManager m_nam;
    QString m_serverUrl;
    QString m_apiToken;
    QString m_userId;
};

#endif
