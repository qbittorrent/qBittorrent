/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2018-2026  Vladimir Golovnev <glassez@yandex.ru>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#pragma once

#include <QSet>
#include <QVariantMap>

#include "base/bittorrent/infohash.h"
#include "base/tag.h"
#include "apicontroller.h"

namespace BitTorrent
{
    class Torrent;
    struct TrackerEntryStatus;
}

class SyncController : public APIController
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SyncController)

public:
    explicit SyncController(IApplication *app, QObject *parent = nullptr);

public slots:
    void updateFreeDiskSpace(qint64 freeDiskSpace);

private:
    APIResultVariant maindataAction(const APIParams &params);
    APIResultVariant torrentPeersAction(const APIParams &params);

    void makeMaindataSnapshot();
    QJsonObject generateMaindataSyncData(int id, bool fullUpdate);

    void onCategoryAdded(const QString &categoryName);
    void onCategoryRemoved(const QString &categoryName);
    void onCategoryOptionsChanged(const QString &categoryName);
    void onSubcategoriesSupportChanged();
    void onTagAdded(const Tag &tag);
    void onTagRemoved(const Tag &tag);
    void onTorrentAdded(const BitTorrent::Torrent *torrent);
    void onTorrentAboutToBeRemoved(const BitTorrent::Torrent *torrent);
    void onTorrentCategoryChanged(const BitTorrent::Torrent *torrent, const QString &oldCategory);
    void onTorrentMetadataReceived(const BitTorrent::Torrent *torrent);
    void onTorrentStopped(const BitTorrent::Torrent *torrent);
    void onTorrentStarted(const BitTorrent::Torrent *torrent);
    void onTorrentSavePathChanged(const BitTorrent::Torrent *torrent);
    void onTorrentSavingModeChanged(const BitTorrent::Torrent *torrent);
    void onTorrentTagAdded(const BitTorrent::Torrent *torrent, const Tag &tag);
    void onTorrentTagRemoved(const BitTorrent::Torrent *torrent, const Tag &tag);
    void onTorrentInfoHashChanged(const BitTorrent::Torrent *torrent, const BitTorrent::InfoHash &prevInfoHash);
    void onTorrentsUpdated(const QList<BitTorrent::Torrent *> &torrents);
    void onTorrentTrackersChanged(BitTorrent::Torrent *torrent);
    void onTorrentTrackerEntryStatusesUpdated(const BitTorrent::Torrent *torrent
            , const QHash<QString, BitTorrent::TrackerEntryStatus> &updatedTrackers);

    qint64 m_freeDiskSpace = 0;

    QVariantMap m_lastPeersResponse;
    QVariantMap m_lastAcceptedPeersResponse;

    QHash<QString, QSet<BitTorrent::TorrentID>> m_knownTrackers;

    QSet<QString> m_updatedCategories;
    QSet<QString> m_removedCategories;
    QSet<QString> m_addedTags;
    QSet<QString> m_removedTags;
    QSet<QString> m_updatedTrackers;
    QSet<QString> m_removedTrackers;
    QSet<BitTorrent::TorrentID> m_updatedTorrents;
    QSet<BitTorrent::TorrentID> m_announcedTorrents;
    QSet<BitTorrent::TorrentID> m_removedTorrents;

    struct MaindataSyncBuf
    {
        QHash<QString, QVariantMap> categories;
        QStringList removedCategories;

        QVariantList tags;
        QStringList removedTags;

        QHash<QString, QVariantMap> torrents;
        QStringList removedTorrents;

        QHash<QString, QStringList> trackers;
        QStringList removedTrackers;

        QVariantMap serverState;
    };

    MaindataSyncBuf m_maindataSnapshot;
    MaindataSyncBuf m_maindataSyncBuf;
    int m_maindataLastSentID = 0;
    int m_maindataAcceptedID = -1;
};
