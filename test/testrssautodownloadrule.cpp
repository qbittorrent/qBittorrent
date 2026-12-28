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

#include <limits>
#include <memory>

#include <QDir>
#include <QFile>
#include <QObject>
#include <QScopeGuard>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QVariantHash>

#include "base/logger.h"
#include "base/path.h"
#include "base/profile.h"
#include "base/settingsstorage.h"
#include "base/rss/rss_article.h"
#include "base/rss/rss_autodownloadrule.h"
#include "base/rss/rss_session.h"
#include "base/utils/fs.h"

using namespace Qt::Literals::StringLiterals;

// Use Session's existing Application friendship to manage its lifetime.
class Application final
{
public:
    static auto createRSSSession()
    {
        return std::unique_ptr<RSS::Session, void (*)(RSS::Session *)>
            {new RSS::Session, [](RSS::Session *session) { delete session; }};
    }
};

class TestRSSAutoDownloadRule final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestRSSAutoDownloadRule)

public:
    TestRSSAutoDownloadRule() = default;

private slots:
    void testRefreshInterval_data() const
    {
        QTest::addColumn<int>("input");
        QTest::addColumn<int>("expected");
        QTest::newRow("negative") << -1 << 0;
        QTest::newRow("minimum-int") << std::numeric_limits<int>::min() << 0;
        QTest::newRow("zero") << 0 << 0;
        QTest::newRow("positive") << 1 << 1;
        QTest::newRow("default") << 30 << 30;
    }

    void testRefreshInterval() const
    {
        QFETCH(int, input);
        QFETCH(int, expected);

        QTemporaryDir profileDir {QDir::currentPath() + u"/rss-profile-XXXXXX"};
        QVERIFY2(profileDir.isValid(), qPrintable(profileDir.errorString()));
        Profile::initInstance(Path(profileDir.path()), {}, false);
        const auto freeProfile = qScopeGuard([] { Profile::freeInstance(); });
        Logger::initInstance();
        const auto freeLogger = qScopeGuard([] { Logger::freeInstance(); });
        SettingsStorage::initInstance();
        const auto freeSettings = qScopeGuard([] { SettingsStorage::freeInstance(); });

        // Start with an empty session, without loading or fetching real feeds.
        const Path feedsPath = specialFolderLocation(SpecialFolder::Config) / Path(u"rss/feeds.json"_s);
        QVERIFY(Utils::Fs::mkpath(feedsPath.parentPath()));
        QFile feedsFile {feedsPath.data()};
        QVERIFY(feedsFile.open(QIODevice::WriteOnly));
        QCOMPARE(feedsFile.write("{}"), 2);
        feedsFile.close();

        {
            const auto session = Application::createRSSSession();
            QCOMPARE(session->refreshInterval(), 30);
            session->setRefreshInterval(input);
            QCOMPARE(session->refreshInterval(), expected);
            QCOMPARE(SettingsStorage::instance()->loadValue<int>(u"RSS/Session/RefreshInterval"_s, 30), expected);
        }
        QVERIFY(RSS::Session::instance() == nullptr);

        // Reload an unnormalized stored value through the real settings backend.
        SettingsStorage::instance()->storeValue(u"RSS/Session/RefreshInterval"_s, input);
        SettingsStorage::freeInstance();
        SettingsStorage::initInstance();
        const auto reloaded = Application::createRSSSession();
        QCOMPARE(reloaded->refreshInterval(), expected);
    }

    void testEqualityPreviouslyMatchedEpisodes() const
    {
        RSS::AutoDownloadRule rule {u"rule"_s};
        rule.setPreviouslyMatchedEpisodes({u"1x01"_s, u"1x02"_s});

        {
            const RSS::AutoDownloadRule copy = rule;
            QVERIFY(copy == rule);
        }

        {
            RSS::AutoDownloadRule other {u"rule"_s};
            other.setPreviouslyMatchedEpisodes({u"1x01"_s, u"1x02"_s});
            QVERIFY(other == rule);
        }

        {
            RSS::AutoDownloadRule cleared = rule;
            cleared.setPreviouslyMatchedEpisodes({});
            QVERIFY(cleared != rule);
        }

        {
            RSS::AutoDownloadRule changed = rule;
            changed.setPreviouslyMatchedEpisodes({u"1x01"_s});
            QVERIFY(changed != rule);
        }
    }

    void testEpisodeFilterSeparator() const
    {
        const auto matches = [](const QString &episodeFilter, const QString &title) -> bool
        {
            RSS::AutoDownloadRule rule {u"rule"_s};
            rule.setEpisodeFilter(episodeFilter);
            const QVariantHash article = {{RSS::Article::KeyTitle, title}};
            return rule.matches(article);
        };

        // single episode
        QVERIFY(matches(u"1x1;"_s, u"Show S01E01"_s));
        QVERIFY(matches(u"1x1;"_s, u"Show S1E1"_s));
        QVERIFY(matches(u"1x1;"_s, u"Show S01 E01"_s));
        QVERIFY(matches(u"1x1;"_s, u"Show S01-E01"_s));
        QVERIFY(matches(u"1x1;"_s, u"Show S01_E01"_s));
        QVERIFY(matches(u"1x1;"_s, u"Show S01.E01"_s));
        QVERIFY(matches(u"1x1;"_s, u"Show 1x01"_s));

        // the separator must be a single space, hyphen, underscore or dot only,
        // in particular it must not be any character in the range from ' ' to '_'
        QVERIFY(!matches(u"1x1;"_s, u"Show S10E01"_s));
        QVERIFY(!matches(u"1x1;"_s, u"Show S11E01"_s));
        QVERIFY(!matches(u"1x1;"_s, u"Show S01ZE01"_s));
        QVERIFY(matches(u"10x1;"_s, u"Show S10E01"_s));

        // range
        QVERIFY(matches(u"1x1-3;"_s, u"Show S01-E02"_s));
        QVERIFY(!matches(u"1x1-3;"_s, u"Show S01E04"_s));
        QVERIFY(!matches(u"1x1-3;"_s, u"Show S10E02"_s));
        QVERIFY(!matches(u"1x1-3;"_s, u"Show S01ZE02"_s));
    }
};

QTEST_GUILESS_MAIN(TestRSSAutoDownloadRule)
#include "testrssautodownloadrule.moc"
