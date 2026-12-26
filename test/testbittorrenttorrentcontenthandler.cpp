/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  kvnloo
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

#include <QFuture>
#include <QList>
#include <QObject>
#include <QTest>

#include "base/bittorrent/torrentcontenthandler.h"
#include "base/exceptions.h"
#include "base/path.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    class FakeContentHandler final : public BitTorrent::TorrentContentHandler
    {
    public:
        explicit FakeContentHandler(const QList<Path> &paths)
            : m_paths {paths}
        {
        }

        bool hasMetadata() const override { return true; }
        int filesCount() const override { return m_paths.size(); }
        Path filePath(const int index) const override { return m_paths.at(index); }
        qlonglong fileSize(int) const override { return 0; }
        Path actualStorageLocation() const override { return {}; }
        Path actualFilePath(const int index) const override { return m_paths.at(index); }
        QList<BitTorrent::DownloadPriority> filePriorities() const override { return {}; }
        QList<qreal> filesProgress() const override { return {}; }
        QFuture<QList<qreal>> fetchAvailableFileFractions() const override { return {}; }
        void renameFile(const int index, const Path &newPath) override { m_paths[index] = newPath; }
        void prioritizeFiles(const QList<BitTorrent::DownloadPriority> &) override {}
        void flushCache() const override {}

        using BitTorrent::TorrentContentHandler::renameFile;

        QList<Path> paths() const { return m_paths; }

    protected:
        void doRenameFolder(const Path &, const Path &) override {}

    private:
        QList<Path> m_paths;
    };
}

class TestBittorrentTorrentContentHandler final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestBittorrentTorrentContentHandler)

public:
    TestBittorrentTorrentContentHandler() = default;

private slots:
    void testRenameFile() const
    {
        const QList<Path> initialPaths {Path(u"root/a"_s), Path(u"root/b"_s), Path(u"other/c"_s)};

        {
            FakeContentHandler handler {initialPaths};
            handler.renameFile(Path(u"root/b"_s), Path(u"root/d"_s));
            QCOMPARE(handler.filePath(1), Path(u"root/d"_s));
        }

        // The new path is below an existing file
        {
            FakeContentHandler handler {initialPaths};
            QVERIFY_THROWS_EXCEPTION(RuntimeError, handler.renameFile(Path(u"root/b"_s), Path(u"root/a/x"_s)));
            QCOMPARE(handler.paths(), initialPaths);
        }

        // The new path replaces an existing folder
        {
            FakeContentHandler handler {initialPaths};
            QVERIFY_THROWS_EXCEPTION(RuntimeError, handler.renameFile(Path(u"root/b"_s), Path(u"other"_s)));
            QCOMPARE(handler.paths(), initialPaths);
        }

        // The new path is the existing file
        {
            FakeContentHandler handler {initialPaths};
            QVERIFY_THROWS_EXCEPTION(RuntimeError, handler.renameFile(Path(u"root/b"_s), Path(u"root/a"_s)));
            QCOMPARE(handler.paths(), initialPaths);
        }
    }

    void testRenameFolder() const
    {
        const QList<Path> initialPaths {Path(u"root/a"_s), Path(u"root/b"_s), Path(u"other/c"_s)};

        // The new folder path is an existing file
        {
            FakeContentHandler handler {initialPaths};
            QVERIFY_THROWS_EXCEPTION(RuntimeError, handler.renameFolder(Path(u"other"_s), Path(u"root/a"_s)));
        }

        // The new folder path is below an existing file
        {
            FakeContentHandler handler {initialPaths};
            QVERIFY_THROWS_EXCEPTION(RuntimeError, handler.renameFolder(Path(u"other"_s), Path(u"root/a/x"_s)));
        }

        // The new folder path is an existing folder
        {
            FakeContentHandler handler {initialPaths};
            QVERIFY_THROWS_EXCEPTION(RuntimeError, handler.renameFolder(Path(u"other"_s), Path(u"root"_s)));
        }
    }
};

QTEST_APPLESS_MAIN(TestBittorrentTorrentContentHandler)
#include "testbittorrenttorrentcontenthandler.moc"
