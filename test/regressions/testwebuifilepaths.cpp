/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  qBittorrent project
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
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include "base/http/httperror.h"
#include "base/http/request.h"
#include "base/path.h"
#include "base/utils/fs.h"

using namespace Qt::Literals::StringLiterals;

// The fixture captures the final send operation; path construction, fallback,
// regular-file validation, and ancestor traversal are the production method.
namespace Http
{
    struct ResponseWriter
    {
        QByteArray content;
    };
}

class WebApplication : public QObject
{
public:
    const Http::Request &request() const { return m_request; }
    void sendWebUIFile(const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter);
    void sendFile(const Path &path, const Http::HeaderMap &, Http::ResponseWriter &writer)
    {
        QFile file {path.data()};
        if (file.open(QIODevice::ReadOnly))
            writer.content = file.readAll();
    }

    Path m_rootFolder;
    bool m_currentSession = false;
    bool m_isAltUIUsed = true;
    Http::Request m_request;
};

#include "webui_methods.inc"

namespace
{
    bool writeFile(const QString &path)
    {
        if (!QDir().mkpath(QFileInfo(path).path()))
            return false;
        QFile file {path};
        return file.open(QIODevice::WriteOnly) && (file.write("test fixture") == 12);
    }

    bool createLink(const QString &target, const QString &link, const QString &kind)
    {
#ifdef Q_OS_WIN
        if (kind == u"junction")
        {
            return QProcess::execute(u"cmd.exe"_s,
                {u"/c"_s, u"mklink"_s, u"/J"_s, QDir::toNativeSeparators(link), QDir::toNativeSeparators(target)}) == 0;
        }

        const DWORD flags = (QFileInfo(target).isDir() ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0);
        const std::wstring nativeLink = QDir::toNativeSeparators(link).toStdWString();
        const std::wstring nativeTarget = QDir::toNativeSeparators(target).toStdWString();
        return CreateSymbolicLinkW(nativeLink.c_str(), nativeTarget.c_str(), flags | 0x2)
            || CreateSymbolicLinkW(nativeLink.c_str(), nativeTarget.c_str(), flags);
#else
        Q_UNUSED(kind);
        std::error_code error;
        std::filesystem::create_symlink(target.toStdString(), link.toStdString(), error);
        return !error;
#endif
    }

    void removeLink(const QString &link)
    {
#ifdef Q_OS_WIN
        if (QFileInfo(link).isDir())
            RemoveDirectoryW(QDir::toNativeSeparators(link).toStdWString().c_str());
        else
            QFile::remove(link);
#else
        QFile::remove(link);
#endif
    }

    void addRouteRows(const bool includeLinks)
    {
        QTest::addColumn<QString>("route");
        QTest::addColumn<QString>("relativePath");
        QTest::addColumn<QString>("kind");
        QStringList kinds {u"symlink"_s};
#ifdef Q_OS_WIN
        if (includeLinks)
            kinds.append(u"junction"_s);
#endif
        for (const QString &kind : kinds)
        {
            for (const QString &route : {u"private"_s, u"public"_s, u"fallback"_s})
            {
                for (const QString &relativePath : {u"/secret.txt"_s, u"/views/secret.txt"_s, u"/a/b/secret.txt"_s})
                {
                    const QByteArray name = (kind + u'-' + route + relativePath).toUtf8();
                    QTest::newRow(name.constData()) << route << relativePath << kind;
                }
            }
        }
        Q_UNUSED(includeLinks);
    }

    void configureRequest(WebApplication &app, const QString &root, const QString &route, const QString &relativePath)
    {
        app.m_rootFolder = Path(root);
        app.m_currentSession = (route != u"public");
        app.m_request.path = relativePath;
    }
}

class TestWebUIFilePaths final : public QObject
{
    Q_OBJECT

private slots:
    void regularDirectories_data() const { addRouteRows(false); }

    void regularDirectories() const
    {
        QFETCH(QString, route);
        QFETCH(QString, relativePath);
        QTemporaryDir fixture {QDir::currentPath() + u"/webui-XXXXXX"};
        QVERIFY2(fixture.isValid(), qPrintable(fixture.errorString()));
        const QString root = fixture.path() + u"/ui";
        const QString folder = (route == u"private") ? u"private"_s : u"public"_s;
        QVERIFY(writeFile(root + u'/' + folder + relativePath));
        WebApplication app;
        configureRequest(app, root, route, relativePath);
        Http::ResponseWriter writer;
        app.sendWebUIFile({}, writer);
        QCOMPARE(writer.content, QByteArray("test fixture"));
    }

    void linkedTopDirectory_data() const { addRouteRows(true); }

    void linkedTopDirectory() const
    {
        QFETCH(QString, route);
        QFETCH(QString, relativePath);
        QFETCH(QString, kind);
        QTemporaryDir fixture {QDir::currentPath() + u"/webui-XXXXXX"};
        QVERIFY2(fixture.isValid(), qPrintable(fixture.errorString()));
        const QString root = fixture.path() + u"/ui";
        const QString outside = fixture.path() + u"/outside";
        const QString link = root + ((route == u"private") ? u"/private" : u"/public");
        QVERIFY(QDir().mkpath(root));
        QVERIFY(writeFile(outside + relativePath));
        if (!createLink(outside, link, kind))
            QSKIP("Creating this link requires filesystem support or symbolic-link privileges");
        const auto unlink = qScopeGuard([&link] { removeLink(link); });
        if (kind == u"junction")
            QVERIFY(QFileInfo(link).isJunction());
        else
            QVERIFY(QFileInfo(link).isSymLink());

        const Path localPath {link + relativePath};
        // Confirm that the final file alone is regular, despite the linked parent.
        QVERIFY(Utils::Fs::isRegularFile(localPath));
        WebApplication app;
        configureRequest(app, root, route, relativePath);
        Http::ResponseWriter writer;
        QVERIFY_EXCEPTION_THROWN(app.sendWebUIFile({}, writer), InternalServerErrorHTTPError);
        QVERIFY(writer.content.isEmpty());
    }

    void linkedNestedDirectory_data() const
    {
        QTest::addColumn<QString>("kind");
        QTest::newRow("symlink") << u"symlink"_s;
#ifdef Q_OS_WIN
        QTest::newRow("junction") << u"junction"_s;
#endif
    }

    void linkedNestedDirectory() const
    {
        QFETCH(QString, kind);
        QTemporaryDir fixture {QDir::currentPath() + u"/webui-XXXXXX"};
        QVERIFY2(fixture.isValid(), qPrintable(fixture.errorString()));
        const QString root = fixture.path() + u"/ui";
        const QString outside = fixture.path() + u"/outside";
        const QString link = root + u"/private/views";
        QVERIFY(QDir().mkpath(root + u"/private"));
        QVERIFY(writeFile(outside + u"/secret.txt"));
        if (!createLink(outside, link, kind))
            QSKIP("Creating this link requires filesystem support or symbolic-link privileges");
        const auto unlink = qScopeGuard([&link] { removeLink(link); });
        WebApplication app;
        configureRequest(app, root, u"private"_s, u"/views/secret.txt"_s);
        Http::ResponseWriter writer;
        QVERIFY_EXCEPTION_THROWN(app.sendWebUIFile({}, writer), InternalServerErrorHTTPError);
        QVERIFY(writer.content.isEmpty());
    }

    void linkedFileIsStillRejected() const
    {
        QTemporaryDir fixture {QDir::currentPath() + u"/webui-XXXXXX"};
        QVERIFY2(fixture.isValid(), qPrintable(fixture.errorString()));
        const QString root = fixture.path() + u"/ui";
        const QString target = fixture.path() + u"/outside.txt";
        const QString link = root + u"/public/secret.txt";
        QVERIFY(QDir().mkpath(root + u"/public"));
        QVERIFY(writeFile(target));
        if (!createLink(target, link, u"symlink"_s))
            QSKIP("Creating symbolic links requires filesystem support or privileges");
        const auto unlink = qScopeGuard([&link] { removeLink(link); });
        WebApplication app;
        configureRequest(app, root, u"public"_s, u"/secret.txt"_s);
        Http::ResponseWriter writer;
        QVERIFY_EXCEPTION_THROWN(app.sendWebUIFile({}, writer), InternalServerErrorHTTPError);
        QVERIFY(writer.content.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestWebUIFilePaths)
#include "testwebuifilepaths.moc"
