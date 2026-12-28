/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2021-2025  Vladimir Golovnev <glassez@yandex.ru>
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

#include <memory>

#include <QReadWriteLock>

#include "base/pathfwd.h"
#include "resumedatastorage.h"

class QSqlQuery;

namespace BitTorrent
{
    class DBResumeDataStorage final : public ResumeDataStorage
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(DBResumeDataStorage)

    public:
        // `preloadLimit` is in MiB, 0 disables preloading, -1 means that the limit depends on the available memory
        DBResumeDataStorage(const Path &dbPath, int preloadLimit, QObject *parent = nullptr);
        ~DBResumeDataStorage() override;

        QList<TorrentID> registeredTorrents() const override;
        LoadResumeDataResult load(const TorrentID &id) const override;

        void store(const TorrentID &id, LoadTorrentParams resumeData) const override;
        void remove(const TorrentID &id) const override;
        void storeQueue(const QList<TorrentID> &queue) const override;

    private:
        void doLoadAll() const override;
        int currentDBVersion() const;
        void createDB() const;
        void updateDB(int fromVersion) const;
        void enableWALMode() const;
        LoadResumeDataResult parseQueryResultRow(const QSqlQuery &query) const;

        class Worker;
        Worker *m_asyncWorker = nullptr;

        class FilePreloader;
        mutable std::unique_ptr<FilePreloader> m_filePreloader;

        mutable QReadWriteLock m_dbLock;
    };
}
