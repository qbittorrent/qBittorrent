/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Andy Ye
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

#include <QFile>
#include <QObject>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

#include "base/global.h"
#include "base/path.h"
#include "base/utils/fs.h"

namespace
{
    bool createFile(const Path &path)
    {
        if (!Utils::Fs::mkpath(path.parentPath()))
            return false;

        QFile file {path.data()};
        return file.open(QIODevice::WriteOnly);
    }

    QSet<Path> toPathSet(const QStringList &paths)
    {
        QSet<Path> result;
        for (const QString &path : paths)
            result.insert(Path(path));
        return result;
    }
}

class TestUtilsFs final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestUtilsFs)

public:
    TestUtilsFs() = default;

private slots:
    void testToValidFileName() const
    {
        QCOMPARE(Utils::Fs::toValidFileName(u"///"_s), u"_"_s);
        QCOMPARE(Utils::Fs::toValidFileName(u"///"_s, {}), QString());
        QCOMPARE(Utils::Fs::toValidFileName(u"."_s, {}), QString());
        QCOMPARE(Utils::Fs::toValidFileName(u" a/b "_s, {}), u"ab"_s);
    }

    void testFindExclusiveFolders_data() const
    {
        QTest::addColumn<QStringList>("givenFiles");
        QTest::addColumn<QStringList>("otherFiles");
        QTest::addColumn<QStringList>("expectedFolders");

        const QStringList album {u"Album/CD1/01.flac"_s, u"Album/CD1/Scans/a.png"_s, u"Album/CD2/01.flac"_s, u"Album/info.nfo"_s};

        QTest::newRow("no files") << QStringList() << QStringList() << QStringList();
        QTest::newRow("single file without folder") << QStringList {u"a.iso"_s} << QStringList() << QStringList();
        QTest::newRow("whole folder") << album << QStringList() << QStringList {u"Album"_s};
        QTest::newRow("unrelated file next to folder") << album << QStringList {u"b.iso"_s} << QStringList {u"Album"_s};
        QTest::newRow("unrelated file in root folder") << album << QStringList {u"Album/my.txt"_s}
            << QStringList {u"Album/CD1"_s, u"Album/CD2"_s};
        QTest::newRow("unrelated file in nested folder") << album << QStringList {u"Album/CD1/my.txt"_s}
            << QStringList {u"Album/CD1/Scans"_s, u"Album/CD2"_s};
        QTest::newRow("unrelated hidden file") << album << QStringList {u"Album/.hidden"_s}
            << QStringList {u"Album/CD1"_s, u"Album/CD2"_s};
        QTest::newRow("unrelated folder") << album << QStringList {u"Album/CD3/01.flac"_s}
            << QStringList {u"Album/CD1"_s, u"Album/CD2"_s};
        QTest::newRow("useless files") << album << QStringList {u"Album/.DS_Store"_s, u"Album/CD1/Thumbs.db"_s, u"Album/info.nfo~"_s}
            << QStringList {u"Album"_s};
        QTest::newRow("AppleDouble files") << album
            << QStringList {u"Album/._CD1"_s, u"Album/._info.nfo"_s, u"Album/CD2/._01.flac"_s, u"Album/._.DS_Store"_s}
            << QStringList {u"Album"_s};
        QTest::newRow("unrelated AppleDouble file") << album << QStringList {u"Album/CD2/._my.txt"_s} << QStringList {u"Album/CD1"_s};
        QTest::newRow("several root folders") << QStringList {u"A/1"_s, u"B/2"_s, u"3"_s} << QStringList {u"B/my.txt"_s}
            << QStringList {u"A"_s};
    }

    void testFindExclusiveFolders() const
    {
        QFETCH(const QStringList, givenFiles);
        QFETCH(const QStringList, otherFiles);
        QFETCH(const QStringList, expectedFolders);

        const QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const Path basePath {tempDir.path()};

        for (const QString &file : (givenFiles + otherFiles))
            QVERIFY(createFile(basePath / Path(file)));

        PathList fileNames;
        for (const QString &file : givenFiles)
            fileNames.append(Path(file));

        const PathList folders = Utils::Fs::findExclusiveFolders(basePath, fileNames);
        QCOMPARE(QSet<Path>(folders.cbegin(), folders.cend()), toPathSet(expectedFolders));
        QCOMPARE(folders.size(), expectedFolders.size());
    }

    void testFindExclusiveFoldersMissingFiles() const
    {
        const QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const Path basePath {tempDir.path()};

        // a folder doesn't need to have all the given files, but must have at least one
        QVERIFY(createFile(basePath / Path(u"A/1"_s)));
        QVERIFY(Utils::Fs::mkpath(basePath / Path(u"A/empty"_s)));
        QVERIFY(createFile(basePath / Path(u"A/useless/.DS_Store"_s)));
        QVERIFY(createFile(basePath / Path(u"B/.DS_Store"_s)));
        QVERIFY(Utils::Fs::mkpath(basePath / Path(u"C"_s)));

        const PathList fileNames {Path(u"A/1"_s), Path(u"A/2"_s), Path(u"A/empty/1"_s), Path(u"A/useless/1"_s)
                , Path(u"B/1"_s), Path(u"C/1"_s), Path(u"D/1"_s)};
        QCOMPARE(Utils::Fs::findExclusiveFolders(basePath, fileNames), PathList {Path(u"A"_s)});

        // unrelated file has the same name as one of the original folders
        QVERIFY(createFile(basePath / Path(u"E/1"_s)));
        QVERIFY(createFile(basePath / Path(u"E/folder"_s)));
        QCOMPARE(Utils::Fs::findExclusiveFolders(basePath, {Path(u"E/1"_s), Path(u"E/folder/1"_s)}), PathList());
    }

    void testFindExclusiveFoldersNameNormalization() const
    {
        const QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const Path basePath {tempDir.path()};

        const QString composed = u"\u0439/\u00E9.txt"_s;
        const QString decomposed = composed.normalized(QString::NormalizationForm_D);
        QVERIFY(composed != decomposed);

        QVERIFY(createFile(basePath / Path(composed)));
        QCOMPARE(Utils::Fs::findExclusiveFolders(basePath, {Path(decomposed)}), PathList {Path(composed).parentPath()});
    }

#ifndef Q_OS_WIN
    void testFindExclusiveFoldersSymlinks() const
    {
        const QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const Path basePath {tempDir.path()};

        QVERIFY(createFile(basePath / Path(u"target/1"_s)));
        QVERIFY(QFile::link((basePath / Path(u"target"_s)).data(), (basePath / Path(u"link"_s)).data()));
        QCOMPARE(Utils::Fs::findExclusiveFolders(basePath, {Path(u"link/1"_s)}), PathList());

        // dangling symlink is an unrelated item as well
        QVERIFY(createFile(basePath / Path(u"A/1"_s)));
        QVERIFY(QFile::link(u"nowhere"_s, (basePath / Path(u"A/link"_s)).data()));
        QCOMPARE(Utils::Fs::findExclusiveFolders(basePath, {Path(u"A/1"_s)}), PathList());
    }
#endif
};

QTEST_APPLESS_MAIN(TestUtilsFs)
#include "testutilsfs.moc"
