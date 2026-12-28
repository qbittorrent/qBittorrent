/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Thomas Piccirello <thomas@piccirello.com>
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
#include <QObject>
#include <QProcess>
#include <QScopeGuard>
#include <QString>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include "base/http/constants.h"
#include "base/http/request.h"
#include "base/http/responsewriter.h"
#include "base/logger.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/settingsstorage.h"
#include "base/utils/fs.h"
#include "webui/requestorigin.h"
#include "webui/webapplication.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    class ResponseWriter final : public Http::ResponseWriter
    {
    public:
        void setResponse(const Http::Response &value) override { response = value; }
        void streamFile(const Path &path, const Http::HeaderMap &headers) override
        {
            QFile file {path.data()};
            response = {.status = {.code = 200}, .headers = headers};
            if (file.open(QIODevice::ReadOnly))
                response.content = file.readAll();
        }
        bool isFinished() const override { return true; }

        Http::Response response;
    };

    using RequestOrigin::Header;
    using RequestOrigin::Type;

    const QString TARGET_ORIGIN = u"qbt.example:8080"_s;

    RequestOrigin::Result classify(const QString &secFetchSite, const QString &origin, const QString &referer
            , const QString &targetOrigin = TARGET_ORIGIN)
    {
        Http::Request request;
        if (!secFetchSite.isEmpty())
            request.headers[Http::HEADER_SEC_FETCH_SITE] = secFetchSite;
        if (!origin.isEmpty())
            request.headers[Http::HEADER_ORIGIN] = origin;
        if (!referer.isEmpty())
            request.headers[Http::HEADER_REFERER] = referer;
        return RequestOrigin::classify(request, targetOrigin);
    }
}

class TestWebUIRequestOrigin final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestWebUIRequestOrigin)

public:
    TestWebUIRequestOrigin() = default;

private slots:
    void testAlternativeUIFile_data() const
    {
        QTest::addColumn<QString>("route");
        QTest::addColumn<QString>("requestPath");
        QTest::addColumn<int>("linkType");
        for (const int linkType : {0, 1, 2})
        {
#ifndef Q_OS_WIN
            if (linkType == 2)
                continue;
#endif
            for (const QString &route : {u"private"_s, u"public"_s, u"fallback"_s})
            {
                for (const QString &path : {u"/probe.txt"_s, u"/views/probe.txt"_s})
                {
                    const QByteArray name = (QString::number(linkType) + u'/' + route + path).toUtf8();
                    QTest::newRow(name.constData()) << route << path << linkType;
                }
            }
        }
    }

    void testAlternativeUIFile() const
    {
        QFETCH(QString, route);
        QFETCH(QString, requestPath);
        QFETCH(int, linkType);
        QTemporaryDir fixture {QDir::currentPath() + u"/webui-file-XXXXXX"};
        QVERIFY2(fixture.isValid(), qPrintable(fixture.errorString()));
        Profile::initInstance(Path(fixture.path()) / Path(u"profile"_s), {}, false);
        const auto freeProfile = qScopeGuard([] { Profile::freeInstance(); });
        Logger::initInstance();
        const auto freeLogger = qScopeGuard([] { Logger::freeInstance(); });
        SettingsStorage::initInstance();
        const auto freeSettings = qScopeGuard([] { SettingsStorage::freeInstance(); });
        Preferences::initInstance();
        const auto freePreferences = qScopeGuard([] { Preferences::freeInstance(); });

        const Path root = Path(fixture.path()) / Path(u"ui"_s);
        const Path folder = root / Path((route == u"private") ? u"private"_s : u"public"_s);
        const Path target = (linkType == 0) ? folder : (Path(fixture.path()) / Path(u"outside"_s));
        const Path filePath = target / Path(requestPath);
        QVERIFY(Utils::Fs::mkpath(root));
        QVERIFY(Utils::Fs::mkpath(filePath.parentPath()));
        QFile file {filePath.data()};
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("fixture content"), 15);
        file.close();

        if (linkType == 1)
        {
            std::error_code error;
            std::filesystem::create_directory_symlink(target.toStdFsPath(), folder.toStdFsPath(), error);
            if (error)
                QSKIP("Creating directory symbolic links requires filesystem support or privileges");
        }
        else if (linkType == 2)
        {
            QProcess process;
            process.start(u"cmd.exe"_s, {u"/c"_s, u"mklink"_s, u"/J"_s, folder.toString(), target.toString()});
            QVERIFY2(process.waitForFinished(), qPrintable(process.errorString()));
            QCOMPARE(process.exitCode(), 0);
        }
        const auto removeLink = qScopeGuard([&folder, linkType]
        {
            if (linkType == 0)
                return;
#ifdef Q_OS_WIN
            QDir().rmdir(folder.data());
#else
            QFile::remove(folder.data());
#endif
        });

        auto *preferences = Preferences::instance();
        preferences->setAltWebUIEnabled(true);
        preferences->setWebUIRootFolder(root);
        preferences->setWebUIHostHeaderValidationEnabled(false);
        preferences->setWebUICSRFProtectionEnabled(false);
        preferences->setWebUILocalAuthEnabled(false);
        WebApplication application {nullptr};
        Http::Request request;
        request.method = u"GET"_s;
        request.path = requestPath;
        Http::Environment environment;
        environment.clientAddress = (route == u"public")
            ? QHostAddress(u"192.0.2.1"_s) : QHostAddress(QHostAddress::LocalHost);
        ResponseWriter writer;
        application.processRequest(request, environment, writer);
        QCOMPARE(writer.response.status.code, (linkType == 0) ? 200 : 500);
        if (linkType == 0)
            QCOMPARE(writer.response.content, QByteArray("fixture content"));
        else
            QVERIFY(!writer.response.content.contains("fixture content"));
    }

    void testNoHeaders() const
    {
        const RequestOrigin::Result result = classify({}, {}, {});
        QCOMPARE(result.type, Type::Unknown);
        QCOMPARE(result.header, Header::None);
        QCOMPARE(result.headerValue, QString());
    }

    void testSecFetchSite() const
    {
        const RequestOrigin::Result sameOrigin = classify(u"same-origin"_s, {}, {});
        QCOMPARE(sameOrigin.type, Type::SameOrigin);
        QCOMPARE(sameOrigin.header, Header::SecFetchSite);
        QCOMPARE(sameOrigin.headerValue, u"same-origin"_s);

        QCOMPARE(classify(u"Same-Origin"_s, {}, {}).type, Type::SameOrigin);
        QCOMPARE(classify(u"none"_s, {}, {}).type, Type::UserInitiated);
        QCOMPARE(classify(u"same-site"_s, {}, {}).type, Type::CrossOrigin);
        QCOMPARE(classify(u"cross-site"_s, {}, {}).type, Type::CrossOrigin);
        QCOMPARE(classify(u"bogus"_s, {}, {}).type, Type::CrossOrigin);

        // takes precedence over 'Origin' and 'Referer'
        const RequestOrigin::Result crossSite = classify(u"cross-site"_s, u"http://qbt.example:8080"_s, u"http://qbt.example:8080/"_s);
        QCOMPARE(crossSite.type, Type::CrossOrigin);
        QCOMPARE(crossSite.header, Header::SecFetchSite);
        QCOMPARE(classify(u"same-origin"_s, u"http://evil.example"_s, u"http://evil.example/"_s).type, Type::SameOrigin);
    }

    void testOrigin() const
    {
        const RequestOrigin::Result sameOrigin = classify({}, u"http://qbt.example:8080"_s, {});
        QCOMPARE(sameOrigin.type, Type::SameOrigin);
        QCOMPARE(sameOrigin.header, Header::Origin);
        QCOMPARE(sameOrigin.headerValue, u"http://qbt.example:8080"_s);

        // scheme isn't part of the target origin
        QCOMPARE(classify({}, u"https://qbt.example:8080"_s, {}).type, Type::SameOrigin);

        QCOMPARE(classify({}, u"http://evil.example:8080"_s, {}).type, Type::CrossOrigin);
        QCOMPARE(classify({}, u"http://qbt.example.evil.example:8080"_s, {}).type, Type::CrossOrigin);
        QCOMPARE(classify({}, u"http://qbt.example:9090"_s, {}).type, Type::CrossOrigin);
        QCOMPARE(classify({}, u"http://qbt.example"_s, {}).type, Type::CrossOrigin);
        QCOMPARE(classify({}, u"null"_s, {}).type, Type::CrossOrigin);

        // takes precedence over 'Referer'
        const RequestOrigin::Result crossOrigin = classify({}, u"http://evil.example"_s, u"http://qbt.example:8080/"_s);
        QCOMPARE(crossOrigin.type, Type::CrossOrigin);
        QCOMPARE(crossOrigin.header, Header::Origin);
        QCOMPARE(classify({}, u"http://qbt.example:8080"_s, u"http://evil.example/"_s).type, Type::SameOrigin);
    }

    void testReferer() const
    {
        const RequestOrigin::Result sameOrigin = classify({}, {}, u"http://qbt.example:8080/index.html"_s);
        QCOMPARE(sameOrigin.type, Type::SameOrigin);
        QCOMPARE(sameOrigin.header, Header::Referer);
        QCOMPARE(sameOrigin.headerValue, u"http://qbt.example:8080/index.html"_s);

        QCOMPARE(classify({}, {}, u"http://evil.example:8080/"_s).type, Type::CrossOrigin);
        QCOMPARE(classify({}, {}, u"http://qbt.example:9090/"_s).type, Type::CrossOrigin);
    }

    void testTargetOrigin() const
    {
        QCOMPARE(classify({}, u"http://qbt.example"_s, {}, u"qbt.example"_s).type, Type::SameOrigin);
        QCOMPARE(classify({}, u"https://qbt.example:8080"_s, {}, u"https://qbt.example:8080"_s).type, Type::SameOrigin);
        QCOMPARE(classify({}, u"http://[::1]:8080"_s, {}, u"[::1]:8080"_s).type, Type::SameOrigin);
        QCOMPARE(classify({}, u"http://qbt.example:8080"_s, {}, {}).type, Type::CrossOrigin);
    }

    void testUrlFromHostHeader() const
    {
        const QUrl hostOnly = RequestOrigin::urlFromHostHeader(u"qbt.example:8080"_s);
        QCOMPARE(hostOnly.scheme(), u"http"_s);
        QCOMPARE(hostOnly.host(), u"qbt.example"_s);
        QCOMPARE(hostOnly.port(), 8080);

        const QUrl withScheme = RequestOrigin::urlFromHostHeader(u"https://qbt.example"_s);
        QCOMPARE(withScheme.scheme(), u"https"_s);
        QCOMPARE(withScheme.host(), u"qbt.example"_s);
        QCOMPARE(withScheme.port(), -1);

        QCOMPARE(RequestOrigin::urlFromHostHeader(u"[::1]:8080"_s).host(), u"::1"_s);
    }
};

QTEST_GUILESS_MAIN(TestWebUIRequestOrigin)
#include "testwebuirequestorigin.moc"
