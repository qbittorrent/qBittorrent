/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  qBittorrent contributors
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
#include <QRegularExpression>
#include <QStringList>
#include <QTest>

#include "base/global.h"
#include "base/rss/smartepisodefiltersutils.h"

namespace
{
    // Default smart episode filters as shipped before the "Title - 01" pattern was added
    QStringList legacyDefaultSmartEpisodeFilters()
    {
        return {
            u"s(\\d+)e(\\d+)"_s,
            u"(\\d+)x(\\d+)"_s,
            u"(\\d{4}[.\\-]\\d{1,2}[.\\-]\\d{1,2})"_s,
            u"(\\d{1,2}[.\\-]\\d{1,2}[.\\-]\\d{4})"_s
        };
    }
}

class TestSmartEpisodeFilters final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestSmartEpisodeFilters)

public:
    TestSmartEpisodeFilters() = default;

private slots:
    void testDefaultFilters() const
    {
        const QStringList defaultFilters = RSS::defaultSmartEpisodeFilters();

        // the first four entries must remain exactly the previously shipped
        // defaults: the one-time migration detects them by that
        QCOMPARE(defaultFilters.mid(0, 4), legacyDefaultSmartEpisodeFilters());
        // and the "Title - 01" pattern must still be among the defaults
        QVERIFY(defaultFilters.contains(u"\\s-\\s(\\d{2,3})"_s));
    }

    void testRegexMatching() const
    {
        const QRegularExpression regex(RSS::computeSmartFilterRegex(RSS::defaultSmartEpisodeFilters())
                , QRegularExpression::CaseInsensitiveOption
                        | QRegularExpression::ExtendedPatternSyntaxOption
                        | QRegularExpression::UseUnicodePropertiesOption);

        QVERIFY(regex.match(u"Title - 01"_s).hasMatch());
        QVERIFY(regex.match(u"Title - 001"_s).hasMatch());
        QVERIFY(regex.match(u"[Group] Title - 01 (1080p)"_s).hasMatch());
        QVERIFY(regex.match(u"title - 001 [720p]"_s).hasMatch());

        QVERIFY(!regex.match(u"Title - 1"_s).hasMatch());   // single digit episode
        QVERIFY(!regex.match(u"Title - 1234"_s).hasMatch()); // too many digits
        QVERIFY(!regex.match(u"Title -01"_s).hasMatch());   // missing whitespace
        QVERIFY(!regex.match(u"Title- 01"_s).hasMatch());   // missing whitespace
        QVERIFY(!regex.match(u"Title - 2026"_s).hasMatch()); // not an episode number
    }
};

QTEST_APPLESS_MAIN(TestSmartEpisodeFilters)
#include "testsmartepisodefilters.moc"
