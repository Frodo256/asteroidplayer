#ifndef LIBRARYBROWSER_H
#define LIBRARYBROWSER_H

#include <QAbstractListModel>
#include <QList>
#include <QStringList>
#include <QVariantList>

#include "configmanager.h"
#include "jellyfinclient.h"
#include "track.h"

class LibraryBrowser : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY pathChanged)
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY pathChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        ItemIdRole,
        TypeRole,
        IsFolderRole,
        DurationMsRole,
        DurationTextRole,
        SubtitleRole
    };

    struct Node {
        QString id;
        QString name;
    };

    explicit LibraryBrowser(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString currentTitle() const;
    bool canGoUp() const;
    bool busy() const;
    QString statusText() const;

    Q_INVOKABLE void openRoot();
    Q_INVOKABLE void openIndex(int index);
    Q_INVOKABLE void goUp();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void fetchTracksForItem(int index);
    Q_INVOKABLE void fetchTracksForItemId(const QString &itemId, bool isFolder,
                                          const QString &name, qint64 durationMs);
    Q_INVOKABLE void fetchTracksForItems(const QVariantList &items);

signals:
    void pathChanged();
    void busyChanged();
    void statusTextChanged();
    void tracksReady(const QVariantList &tracks, qint64 totalMs, const QString &name);

private:
    void setBusy(bool busy);
    void setStatusText(const QString &text);
    QString formatMs(qint64 ms) const;
    QVariantList tracksToVariantList(const QList<Track> &tracks) const;
    QString nextRequestId(const QString &prefix);

    ConfigManager m_config;
    JellyfinClient m_client;
    QList<BrowseItem> m_items;
    QList<Node> m_path;
    bool m_busy = false;
    QString m_statusText;

    QString m_rootRequestId;
    QString m_activeBrowseRequestId;
    QString m_pendingTracksRequestId;
    int m_requestCounter = 0;

    QString m_pendingSelectionName;
    qint64 m_pendingSelectionDurationMs = 0;
    QStringList m_pendingFolderIds;
    QVariantList m_pendingDirectTracks;
    qint64 m_pendingTotalMs = 0;
};

#endif
