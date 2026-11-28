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

#include <QObject>
#include <QStringList>
#include <QTest>
#include <QVariantHash>

#include "base/rss/rss_article.h"
#include "base/rss/rss_autodownloadrule.h"

using namespace Qt::Literals::StringLiterals;

class TestRSSAutoDownloadRule final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestRSSAutoDownloadRule)

public:
    TestRSSAutoDownloadRule() = default;

private slots:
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
            QVariantHash article;
            article[RSS::Article::KeyTitle] = title;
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
