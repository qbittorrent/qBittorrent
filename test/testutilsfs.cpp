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

#include <filesystem>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

#include "base/global.h"
#include "base/path.h"
#include "base/utils/fs.h"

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

    void testUnlinkedPath_data() const
    {
        QTest::addColumn<QString>("relativePath");
        QTest::newRow("root") << u""_s;
        QTest::newRow("private") << u"private"_s;
        QTest::newRow("public") << u"public"_s;
        QTest::newRow("nested") << u"private/views"_s;
        QTest::newRow("deep") << u"private/a/b"_s;
    }

    void testUnlinkedPath() const
    {
        QFETCH(QString, relativePath);
        QTemporaryDir fixture {QDir::currentPath() + u"/fs-path-XXXXXX"};
        QVERIFY2(fixture.isValid(), qPrintable(fixture.errorString()));
        const Path root {fixture.path()};
        const Path directory = relativePath.isEmpty() ? root : (root / Path(relativePath));
        QVERIFY(Utils::Fs::mkpath(directory));
        QVERIFY(!Utils::Fs::hasSymlinkInPath(directory, root));
    }

    void testLinkedPath_data() const
    {
        QTest::addColumn<QString>("linkPath");
        QTest::addColumn<QString>("relativeFilePath");
        QTest::addColumn<bool>("junction");
        for (const bool junction : {false, true})
        {
#ifndef Q_OS_WIN
            if (junction)
                continue;
#endif
            for (const QString &linkPath : {u"private"_s, u"public"_s, u"private/views"_s})
            {
                for (const QString &relativeFilePath : {u"secret.txt"_s, u"a/b/secret.txt"_s})
                {
                    const QByteArray name = ((junction ? u"junction/"_s : u"symlink/"_s)
                        + linkPath + u'/' + relativeFilePath).toUtf8();
                    QTest::newRow(name.constData()) << linkPath << relativeFilePath << junction;
                }
            }
        }
    }

    void testLinkedPath() const
    {
        QFETCH(QString, linkPath);
        QFETCH(QString, relativeFilePath);
        QFETCH(bool, junction);
        QTemporaryDir fixture {QDir::currentPath() + u"/fs-link-XXXXXX"};
        QVERIFY2(fixture.isValid(), qPrintable(fixture.errorString()));
        const Path root = Path(fixture.path()) / Path(u"ui"_s);
        const Path outside = Path(fixture.path()) / Path(u"outside"_s);
        const Path link = root / Path(linkPath);
        const Path targetFile = outside / Path(relativeFilePath);
        QVERIFY(Utils::Fs::mkpath(link.parentPath()));
        QVERIFY(Utils::Fs::mkpath(targetFile.parentPath()));
        QFile file {targetFile.data()};
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("fixture"), 7);
        file.close();

        if (junction)
        {
            QProcess process;
            process.start(u"cmd.exe"_s, {u"/c"_s, u"mklink"_s, u"/J"_s, link.toString(), outside.toString()});
            QVERIFY2(process.waitForFinished(), qPrintable(process.errorString()));
            QCOMPARE(process.exitCode(), 0);
        }
        else
        {
            std::error_code error;
            std::filesystem::create_directory_symlink(outside.toStdFsPath(), link.toStdFsPath(), error);
            if (error)
                QSKIP("Creating directory symbolic links requires filesystem support or privileges");
        }
        const auto removeLink = qScopeGuard([&link]
        {
#ifdef Q_OS_WIN
            QDir().rmdir(link.data());
#else
            QFile::remove(link.data());
#endif
        });
        if (junction)
            QVERIFY(QFileInfo(link.data()).isJunction());
        else
            QVERIFY(QFileInfo(link.data()).isSymLink());

        const Path localFile = link / Path(relativeFilePath);
        QVERIFY(Utils::Fs::isRegularFile(localFile));
        QVERIFY(Utils::Fs::hasSymlinkInPath(localFile.parentPath(), root));
    }
};

QTEST_GUILESS_MAIN(TestUtilsFs)
#include "testutilsfs.moc"
