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

#include <algorithm>
#include <chrono>
#include <limits>

#include <QHash>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

#include "base/settingvalue.h"

using namespace std::chrono_literals;
using namespace Qt::Literals::StringLiterals;

// Use the real CachedSettingValue with an isolated in-memory settings backend.
// No user profile is opened, and no network downloads are made by the feed.
SettingsStorage *SettingsStorage::m_instance = nullptr;
SettingsStorage::SettingsStorage() = default;
SettingsStorage::~SettingsStorage() = default;
void SettingsStorage::initInstance() { m_instance = new SettingsStorage; }
void SettingsStorage::freeInstance() { delete m_instance; m_instance = nullptr; }
SettingsStorage *SettingsStorage::instance() { return m_instance; }
bool SettingsStorage::save() { return false; }
QVariant SettingsStorage::loadValueImpl(const QString &key, const QVariant &defaultValue) const
{
    return m_data.value(key, defaultValue);
}
void SettingsStorage::storeValueImpl(const QString &key, const QVariant &value)
{
    m_data.insert(key, value);
}

struct Feed
{
    std::chrono::seconds interval {};
    int refreshCount = 0;

    void refresh() { ++refreshCount; }
    std::chrono::seconds refreshInterval() const { return interval; }
};

// Expose state to the tests without changing the production class or its ABI.
class Session : public QObject
{
public:
    Session();
    int refreshInterval() const;
    void setRefreshInterval(int refreshInterval);
    void refresh();
    std::chrono::system_clock::time_point refreshFeed(Feed *feed, const std::chrono::system_clock::time_point &currentTimepoint);

    CachedSettingValue<int> m_storeRefreshInterval;
    QTimer m_refreshTimer;
    QHash<Feed *, std::chrono::system_clock::time_point> m_refreshTimepoints;
};

#include "rss_methods.inc"

class TestRSSRefreshInterval final : public QObject
{
    Q_OBJECT

private slots:
    void init() { SettingsStorage::initInstance(); }
    void cleanup() { SettingsStorage::freeInstance(); }

    void interval_data() const
    {
        QTest::addColumn<int>("input");
        QTest::addColumn<int>("expected");
        QTest::newRow("zero") << 0 << 0;
        QTest::newRow("negative") << -1 << 0;
        QTest::newRow("minimum-int") << std::numeric_limits<int>::min() << 0;
        QTest::newRow("minimum-valid") << 1 << 1;
        QTest::newRow("normal") << 30 << 30;
    }

    void interval() const
    {
        QFETCH(int, input);
        QFETCH(int, expected);
        Session session;
        session.setRefreshInterval(2);
        session.setRefreshInterval(input);
        QCOMPARE(session.refreshInterval(), expected);
        QCOMPARE(session.m_refreshTimer.interval(), expected * 60000);
        QVERIFY(session.m_refreshTimer.isActive());
        QCOMPARE(SettingsStorage::instance()->loadValue<int>(u"RSS/Session/RefreshInterval"_s), expected);
    }

    void loadedInterval_data() const { interval_data(); }

    void loadedInterval() const
    {
        QFETCH(int, input);
        QFETCH(int, expected);
        SettingsStorage::instance()->storeValue(u"RSS/Session/RefreshInterval"_s, input);
        Session session;
        QCOMPARE(session.refreshInterval(), expected);

        Feed feed;
        session.m_refreshTimepoints.insert(&feed, {});
        session.refresh();
        QCOMPARE(feed.refreshCount, 1);
        QCOMPARE(session.m_refreshTimer.interval(), expected * 60000);
    }

    void defaultInterval() const
    {
        Session session;
        QCOMPARE(session.refreshInterval(), 30);
    }

    void unchangedEffectiveIntervalDoesNotRestartTimer() const
    {
        Session session;
        session.setRefreshInterval(0);
        const Qt::TimerId timerId = session.m_refreshTimer.id();
        session.setRefreshInterval(0);
        QCOMPARE(session.m_refreshTimer.id(), timerId);
        session.setRefreshInterval(-1);
        QCOMPARE(session.m_refreshTimer.id(), timerId);
    }

    void positiveIntervalDoesNotSpin_data() const
    {
        QTest::addColumn<int>("input");
        QTest::newRow("minimum-positive") << 1;
        QTest::newRow("normal") << 30;
    }

    void positiveIntervalDoesNotSpin() const
    {
        QFETCH(int, input);
        Session session;
        session.setRefreshInterval(input);
        Feed feed;
        session.m_refreshTimepoints.insert(&feed, {});
        const QSignalSpy timeouts {&session.m_refreshTimer, &QTimer::timeout};
        // Force one timeout, then exercise the production rescheduling method.
        session.m_refreshTimer.start(0ms);
        QTest::qWait(100);
        QCOMPARE(timeouts.count(), 1);
        QCOMPARE(feed.refreshCount, 1);
        QCOMPARE(session.m_refreshTimer.interval(), input * 60000);
    }

    void customFeedIntervalIsPreserved() const
    {
        Session session;
        session.setRefreshInterval(0);
        Feed feed {2s};
        session.m_refreshTimepoints.insert(&feed, {});
        session.refresh();
        QCOMPARE(session.m_refreshTimer.interval(), 2000);
    }

    void emptySessionDoesNotRearmTimer() const
    {
        Session session;
        session.setRefreshInterval(0);
        const QSignalSpy timeouts {&session.m_refreshTimer, &QTimer::timeout};
        session.m_refreshTimer.start(0ms);
        QTest::qWait(50);
        QCOMPARE(timeouts.count(), 1);
        QVERIFY(!session.m_refreshTimer.isActive());
    }
};

QTEST_GUILESS_MAIN(TestRSSRefreshInterval)
#include "testrssrefreshinterval.moc"
