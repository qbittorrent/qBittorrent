/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015-2025  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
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

#include <functional>
#include <memory>
#include <vector>

#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/fwd.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_info.hpp>
#include <libtorrent/torrent_status.hpp>

#include <QBitArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QQueue>
#include <QString>

#include "base/path.h"
#include "base/tagset.h"
#include "infohash.h"
#include "speedmonitor.h"
#include "sslparameters.h"
#include "torrent.h"
#include "torrentcontentlayout.h"
#include "torrentinfo.h"
#include "trackerentrystatus.h"

namespace BitTorrent
{
    class SessionImpl;
    struct LoadTorrentParams;

    enum class MoveStorageMode
    {
        FailIfExist,
        KeepExistingFiles,
        Overwrite
    };

    enum class MoveStorageContext
    {
        AdjustCurrentLocation,
        ChangeSavePath,
        ChangeDownloadPath
    };

    enum class MaintenanceJob
    {
        None,
        HandleMetadata
    };

    struct FileErrorInfo
    {
        lt::error_code error;
        lt::operation_t operation = lt::operation_t::unknown;
    };

    class TorrentImpl final : public Torrent
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(TorrentImpl)

    public:
        TorrentImpl(SessionImpl *session, const lt::torrent_handle &nativeHandle, LoadTorrentParams params);
        ~TorrentImpl() override;

        bool isValid() const;

        Session *session() const override;

        InfoHash infoHash() const override;
        QString name() const override;
        QDateTime creationDate() const override;
        QString creator() const override;
        QString comment() const override;
        void setComment(const QString &comment) override;
        bool isPrivate() const override;
        qlonglong totalSize() const override;
        qlonglong wantedSize() const override;
        qlonglong completedSize() const override;
        qlonglong pieceLength() const override;
        qlonglong wastedSize() const override;
        QString currentTracker() const override;

        bool isAutoTMMEnabled() const override;
        void setAutoTMMEnabled(bool enabled) override;
        Path savePath() const override;
        void setSavePath(const Path &path) override;
        Path downloadPath() const override;
        void setDownloadPath(const Path &path) override;
        Path actualStorageLocation() const override;
        Path rootPath() const override;
        Path contentPath() const override;
        QString category() const override;
        bool belongsToCategory(const QString &category) const override;
        bool setCategory(const QString &category) override;

        TagSet tags() const override;
        bool hasTag(const Tag &tag) const override;
        bool addTag(const Tag &tag) override;
        bool removeTag(const Tag &tag) override;
        void clearTags() override;

        int filesCount() const override;
        int piecesCount() const override;
        int piecesHave() const override;
        qreal progress() const override;

        QDateTime addedTime() const override;
        QDateTime completedTime() const override;
        QDateTime lastSeenComplete() const override;
        qlonglong activeTime() const override;
        qlonglong finishedTime() const override;
        qlonglong timeSinceUpload() const override;
        qlonglong timeSinceDownload() const override;
        qlonglong timeSinceActivity() const override;

        const ShareLimits &shareLimits() const override;
        void setShareLimits(ShareLimits shareLimits) override;
        ShareLimits effectiveShareLimits() const override;

        Path filePath(int index) const override;
        Path actualFilePath(int index) const override;
        qlonglong fileSize(int index) const override;
        PathList filePaths() const override;
        PathList actualFilePaths() const override;
        QList<DownloadPriority> filePriorities() const override;
        QList<int> fileOrder() const override;
        QList<bool> fileSequentialFlags() const override;

        TorrentInfo info() const override;
        bool isFinished() const override;
        bool isStopped() const override;
        bool isQueued() const override;
        bool isForced() const override;
        bool isChecking() const override;
        bool isDownloading() const override;
        bool isMoving() const override;
        bool isUploading() const override;
        bool isCompleted() const override;
        bool isActive() const override;
        bool isInactive() const override;
        bool isErrored() const override;
        bool isSequentialDownload() const override;
        bool hasFirstLastPiecePriority() const override;
        FileSchedulingMode fileSchedulingMode() const override;
        bool isFileSchedulingActive() const override;
        TorrentState state() const override;
        bool hasMetadata() const override;
        bool hasMissingFiles() const override;
        bool hasError() const override;
        int queuePosition() const override;
        QList<TrackerEntryStatus> trackers() const override;
        QList<QUrl> urlSeeds() const override;
        QString error() const override;
        qlonglong totalDownload() const override;
        qlonglong totalUpload() const override;
        qlonglong eta() const override;
        QList<qreal> filesProgress() const override;
        int seedsCount() const override;
        int peersCount() const override;
        int leechsCount() const override;
        int totalSeedsCount() const override;
        int totalPeersCount() const override;
        int totalLeechersCount() const override;
        int downloadLimit() const override;
        int uploadLimit() const override;
        bool superSeeding() const override;
        bool isDHTDisabled() const override;
        bool isPEXDisabled() const override;
        bool isLSDDisabled() const override;
        QBitArray pieces() const override;
        qreal distributedCopies() const override;
        qreal realRatio() const override;
        qreal popularity() const override;
        int uploadPayloadRate() const override;
        int downloadPayloadRate() const override;
        qlonglong totalPayloadUpload() const override;
        qlonglong totalPayloadDownload() const override;
        int connectionsCount() const override;
        int connectionsLimit() const override;
        qlonglong nextAnnounce() const override;
        TorrentAnnounceStatus announceStatus() const override;

        void setName(const QString &name) override;
        void setSequentialDownload(bool enable) override;
        void setFirstLastPiecePriority(bool enabled) override;
        void setFileSchedulingMode(FileSchedulingMode mode) override;
        void stop() override;
        void start(TorrentOperatingMode mode = TorrentOperatingMode::AutoManaged) override;
        void forceReannounce(int index = -1) override;
        void forceDHTAnnounce() override;
        void forceRecheck() override;
        void renameFile(int index, const Path &path) override;
        void prioritizeFiles(const QList<DownloadPriority> &priorities) override;
        void setFileOrder(const QList<int> &order) override;
        void setFileSequentialFlags(const QList<bool> &flags) override;
        void setUploadLimit(int limit) override;
        void setDownloadLimit(int limit) override;
        void setSuperSeeding(bool enable) override;
        void setDHTDisabled(bool disable) override;
        void setPEXDisabled(bool disable) override;
        void setLSDDisabled(bool disable) override;
        void flushCache() const override;
        void addTrackers(QList<TrackerEntry> trackers) override;
        void removeTrackers(const QStringList &trackers) override;
        void replaceTrackers(QList<TrackerEntry> trackers) override;
        void addUrlSeeds(const QList<QUrl> &urlSeeds) override;
        void removeUrlSeeds(const QList<QUrl> &urlSeeds) override;
        bool connectPeer(const PeerAddress &peerAddress) override;
        void clearPeers() override;
        void setMetadata(const TorrentInfo &torrentInfo) override;

        StopCondition stopCondition() const override;
        void setStopCondition(StopCondition stopCondition) override;
        SSLParameters getSSLParameters() const override;
        void setSSLParameters(const SSLParameters &sslParams) override;
        bool applySSLParameters();

        QString createMagnetURI() const override;
        nonstd::expected<QByteArray, QString> exportToBuffer() const override;
        nonstd::expected<void, QString> exportToFile(const Path &path) const override;

        QFuture<QList<PeerInfo>> fetchPeerInfo() const override;
        QFuture<QList<QUrl>> fetchURLSeeds() const override;
        QFuture<QList<int>> fetchPieceAvailability() const override;
        QFuture<QBitArray> fetchDownloadingPieces() const override;
        QFuture<QList<qreal>> fetchAvailableFileFractions() const override;

        bool needSaveResumeData() const;

        // Session interface
        lt::torrent_handle nativeHandle() const;

        int fileIndexFromNative(lt::file_index_t nativeFileIndex) const;

        void handleStateUpdate(const lt::torrent_status &nativeStatus);
        void handleFastResumeRejected();
        void handleFileCompleted(lt::file_index_t nativeFileIndex);
        void handleFileError(FileErrorInfo fileError);
        void handleFilePrioritiesApplied();
        void handleFileRenamed(lt::file_index_t nativeFileIndex, const Path &newActualFilePath, const Path &oldActualFilePath);
        void handleFileRenameFailed(lt::file_index_t nativeFileIndex);
        void handleMetadataReceived();
        void handleSaveResumeData(lt::add_torrent_params params);
        void handleTorrentChecked();
        void handleTorrentFinished();
        void handleQueueingModeChanged();
        void handleCategoryOptionsChanged();
        void handleAppendExtensionToggled();
        void handleUnwantedFolderToggled();
        void requestResumeData(lt::resume_data_flags_t flags = {});
        void deferredRequestResumeData();
        void handleMoveStorageJobFinished(const Path &path, MoveStorageContext context, bool hasOutstandingJob);
        TrackerEntryStatus updateTrackerEntryStatus(const lt::announce_entry &announceEntry, const QHash<lt::tcp::endpoint, QMap<int, int>> &updateInfo);
        void resetTrackerEntryStatuses();

    private:
        using EventTrigger = std::function<void ()>;

        struct FileRenameInfo
        {
            int index = 0;
            int folderRenameJobID = -1;
        };

        struct FolderRenameInfo
        {
            int folderRenameJobID = -1;
            Path oldFolderPath {};
            Path newFolderPath {};
            QHash<int, Path> renamedFiles {};
            QList<int> failedFileIndexes {};
        };

        std::shared_ptr<const lt::torrent_info> nativeTorrentInfo() const;

        void updateStatus(const lt::torrent_status &nativeStatus);
        void updateProgress();
        void updateState();

        bool isMoveInProgress() const;

        void setAutoManaged(bool enable);

        void doRenameFile(int index, const Path &path, int folderRenameJobID = -1);
        void doRenameFolder(const Path &oldFolderPath, const Path &newFolderPath) override;

        Path makeActualPath(int index, const Path &path) const;
        Path makeUserPath(const Path &path) const;
        void adjustStorageLocation();
        void moveStorage(const Path &newPath, MoveStorageContext context);
        void manageActualFilePaths();
        void applyFirstLastPiecePriority(bool enabled);

        // Per-file download order / sequential download, see `filescheduler.h`.
        // Recomputes the schedule and applies it to libtorrent if it changed (or always if `force`).
        // If scheduling has just become inactive, restores the regular piece priorities.
        void updateFileSchedule(bool force = false);
        // Applies the file schedule or the regular piece priorities, whichever is in effect.
        // Use it when libtorrent piece priorities may have been reset (e.g. file priorities changed).
        // Regular piece priorities are only (re)applied if "first and last piece first" is enabled,
        // unless `forceRegular` is set.
        void applyPiecePriorities(bool forceRegular = false);
        void normalizeFileSchedulingData();
        bool migrateLegacyFilePriorities();
        void handleFileSchedulingDataChanged();
        int sequentialWindowSize() const;
        int lookaheadPieceCount() const;
        void applyNativeSequentialDownload(bool enable);
        bool hasMissingWantedPieces() const;

        void prepareResumeData(lt::add_torrent_params resumeData);
        void endReceivedMetadataHandling(const Path &savePath, const PathList &fileNames);
        void reload();

        nonstd::expected<lt::entry, QString> exportTorrent() const;

        template <typename Func>
        QFuture<std::invoke_result_t<Func>> invokeAsync(Func &&func) const;

        SessionImpl *const m_session = nullptr;
        lt::torrent_handle m_nativeHandle;
        mutable lt::torrent_status m_nativeStatus;
        TorrentState m_state = TorrentState::Unknown;
        TorrentInfo m_torrentInfo;
        PathList m_filePaths;
        QHash<lt::file_index_t, int> m_indexMap;
        QList<DownloadPriority> m_filePriorities;
        QList<int> m_fileOrder;
        QList<bool> m_fileSequential;
        QBitArray m_completedFiles;
        SpeedMonitor m_payloadRateMonitor;

        InfoHash m_infoHash;

        QDateTime m_creationDate;
        QString m_creator;
        QString m_comment;

        QDateTime m_addedTime;
        QDateTime m_completedTime;
        QDateTime m_lastSeenComplete;

        // m_moveFinishedTriggers is activated only when the following conditions are met:
        // all file rename jobs complete, all file move jobs complete
        QQueue<EventTrigger> m_moveFinishedTriggers;
        bool m_storageIsMoving = false;

        QQueue<FileRenameInfo> m_renamingFiles;
        QQueue<FolderRenameInfo> m_renamingFolders;
        int m_nextFolderRenameJobID = 0;

        QQueue<EventTrigger> m_statusUpdatedTriggers;

        MaintenanceJob m_maintenanceJob = MaintenanceJob::None;

        QList<TrackerEntryStatus> m_trackerEntryStatuses;
        mutable std::optional<TorrentAnnounceStatus> m_announceStatus;
        QList<QUrl> m_urlSeeds;
        FileErrorInfo m_lastFileError;

        // Persistent data
        QString m_name;
        Path m_savePath;
        Path m_downloadPath;
        QString m_category;
        TagSet m_tags;
        ShareLimits m_shareLimits;
        TorrentOperatingMode m_operatingMode = TorrentOperatingMode::AutoManaged;
        TorrentContentLayout m_contentLayout = TorrentContentLayout::Original;
        bool m_hasFinishedStatus = false;
        bool m_hasMissingFiles = false;
        bool m_hasFirstLastPiecePriority = false;
        // Torrent-wide sequential download as set by the user. libtorrent's flag is only set
        // while the file schedule is not applied (see `updateFileSchedule()`).
        bool m_isSequentialDownload = false;
        FileSchedulingMode m_fileSchedulingMode = FileSchedulingMode::Soft;
        bool m_useAutoTMM = false;
        bool m_isStopped = false;
        StopCondition m_stopCondition = StopCondition::None;
        SSLParameters m_sslParams;

        bool m_unchecked = false;

        mutable lt::add_torrent_params m_ltAddTorrentParams;

        int m_downloadLimit = 0;
        int m_uploadLimit = 0;

        QBitArray m_pieces;
        QList<std::int64_t> m_filesProgress;

        bool m_deferredRequestResumeDataInvoked = false;

        // State of the file schedule last applied to libtorrent (see `updateFileSchedule()`)
        bool m_fileScheduleApplied = false;
        bool m_fileScheduleHoldsPieces = false;
        std::vector<lt::download_priority_t> m_appliedPiecePriorities;
    };
}
