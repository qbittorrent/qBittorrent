/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2024-2026  Vladimir Golovnev <glassez@yandex.ru>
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

#include "torrentcontentremover.h"

#include <QSet>

#include "base/utils/fs.h"

void BitTorrent::TorrentContentRemover::performJob(const QString &torrentName, const Path &basePath
        , const PathList &fileNames, const TorrentContentRemoveOption option)
{
    QString errorMessage;

    if (!fileNames.isEmpty())
    {
        const auto removeFileFn = [&option](const Path &filePath) -> nonstd::expected<void, QString>
        {
            return ((option == TorrentContentRemoveOption::MoveToTrash)
                    ? Utils::Fs::moveFileToTrash : Utils::Fs::removeFile)(filePath);
        };

        if (option == TorrentContentRemoveOption::MoveToTrash)
        {
            // Every item moved to Trash is restored separately, so move whole folders if possible to
            // preserve their structure. Files that couldn't be moved this way are handled below.
            for (const Path &folder : asConst(Utils::Fs::findExclusiveFolders(basePath, fileNames)))
                std::ignore = Utils::Fs::moveFileToTrash(basePath / folder);
        }

        QSet<Path> topLevelFolders;
        for (const Path &fileName : fileNames)
        {
            const Path rootItem = fileName.rootItem();
            if (rootItem != fileName)
                topLevelFolders.insert(rootItem);

            if (const auto result = removeFileFn(basePath / fileName)
                    ; !result && errorMessage.isEmpty())
            {
                errorMessage = result.error();
            }
        }

        for (const Path &topLevelFolder : asConst(topLevelFolders))
            Utils::Fs::smartRemoveEmptyFolderTree(basePath / topLevelFolder);
    }

    emit jobFinished(torrentName, errorMessage);
}
