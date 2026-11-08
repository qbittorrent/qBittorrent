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

#include <QHash>
#include <QSet>

#include "base/bittorrent/torrentdescriptor.h"
#include "apicontroller.h"

class QByteArray;

namespace BitTorrent
{
    class InfoHash;
    class TorrentID;
    class TorrentInfo;
}

namespace Net
{
    struct DownloadResult;
}

class TorrentsController : public APIController
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TorrentsController)

public:
    explicit TorrentsController(IApplication *app, QObject *parent = nullptr);

private:
    APIResultVariant countAction(const APIParams &params);
    APIResultVariant infoAction(const APIParams &params);
    APIResultVariant propertiesAction(const APIParams &params);
    APIResultVariant trackersAction(const APIParams &params);
    APIResultVariant webseedsAction(const APIParams &params);
    APIResultVariant addWebSeedsAction(const APIParams &params);
    APIResultVariant editWebSeedAction(const APIParams &params);
    APIResultVariant removeWebSeedsAction(const APIParams &params);
    APIResultVariant filesAction(const APIParams &params);
    APIResultVariant pieceHashesAction(const APIParams &params);
    APIResultVariant pieceStatesAction(const APIParams &params);
    APIResultVariant pieceAvailabilityAction(const APIParams &params);
    APIResultVariant startAction(const APIParams &params);
    APIResultVariant stopAction(const APIParams &params);
    APIResultVariant recheckAction(const APIParams &params);
    APIResultVariant reannounceAction(const APIParams &params);
    APIResultVariant renameAction(const APIParams &params);
    APIResultVariant setCommentAction(const APIParams &params);
    APIResultVariant setCategoryAction(const APIParams &params);
    APIResultVariant createCategoryAction(const APIParams &params);
    APIResultVariant editCategoryAction(const APIParams &params);
    APIResultVariant removeCategoriesAction(const APIParams &params);
    APIResultVariant categoriesAction(const APIParams &params);
    APIResultVariant addTagsAction(const APIParams &params);
    APIResultVariant setTagsAction(const APIParams &params);
    APIResultVariant removeTagsAction(const APIParams &params);
    APIResultVariant createTagsAction(const APIParams &params);
    APIResultVariant deleteTagsAction(const APIParams &params);
    APIResultVariant tagsAction(const APIParams &params);
    APIResultVariant addAction(const APIParams &params);
    APIResultVariant deleteAction(const APIParams &params);
    APIResultVariant addTrackersAction(const APIParams &params);
    APIResultVariant editTrackerAction(const APIParams &params);
    APIResultVariant removeTrackersAction(const APIParams &params);
    APIResultVariant addPeersAction(const APIParams &params);
    APIResultVariant filePrioAction(const APIParams &params);
    APIResultVariant uploadLimitAction(const APIParams &params);
    APIResultVariant downloadLimitAction(const APIParams &params);
    APIResultVariant setUploadLimitAction(const APIParams &params);
    APIResultVariant setDownloadLimitAction(const APIParams &params);
    APIResultVariant setShareLimitsAction(const APIParams &params);
    APIResultVariant increasePrioAction(const APIParams &params);
    APIResultVariant decreasePrioAction(const APIParams &params);
    APIResultVariant topPrioAction(const APIParams &params);
    APIResultVariant bottomPrioAction(const APIParams &params);
    APIResultVariant setLocationAction(const APIParams &params);
    APIResultVariant setSavePathAction(const APIParams &params);
    APIResultVariant setDownloadPathAction(const APIParams &params);
    APIResultVariant setAutoManagementAction(const APIParams &params);
    APIResultVariant setSuperSeedingAction(const APIParams &params);
    APIResultVariant setForceStartAction(const APIParams &params);
    APIResultVariant toggleSequentialDownloadAction(const APIParams &params);
    APIResultVariant toggleFirstLastPiecePrioAction(const APIParams &params);
    APIResultVariant renameFileAction(const APIParams &params);
    APIResultVariant renameFolderAction(const APIParams &params);
    APIResultVariant exportAction(const APIParams &params);
    APIResultVariant SSLParametersAction(const APIParams &params);
    APIResultVariant setSSLParametersAction(const APIParams &params);
    APIResultVariant fetchMetadataAction(const APIParams &params);
    APIResultVariant cancelFetchMetadataAction(const APIParams &params);
    APIResultVariant parseMetadataAction(const APIParams &params);
    APIResultVariant saveMetadataAction(const APIParams &params);
    APIResultVariant downloadFileAction(const APIParams &params);

    void onDownloadFinished(const Net::DownloadResult &result);
    void onMetadataDownloaded(const BitTorrent::TorrentInfo &info);
    void onSearchPluginTorrentDownloaded(const QString &source, const QString &data);
    void cacheTorrentFile(const QString &source, const QByteArray &data);
    void cacheMagnetURI(const QString &source, const BitTorrent::TorrentDescriptor &torrentDescr);

    QHash<QString, BitTorrent::InfoHash> m_torrentSourceCache;
    QHash<BitTorrent::TorrentID, BitTorrent::TorrentDescriptor> m_torrentMetadataCache;
    QSet<QString> m_requestedTorrentSource;
    QSet<QString> m_cancelledTorrentSource;
    QSet<QString> m_invalidTorrentSource;
};
