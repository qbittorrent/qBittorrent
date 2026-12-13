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

#include "smartepisodefiltersutils.h"

using namespace RSS;

QString RSS::computeSmartFilterRegex(const QStringList &filters)
{
    return u"(?:_|\\b)(?:%1)(?:_|\\b)"_s.arg(filters.join(u"|"));
}

QStringList RSS::defaultSmartEpisodeFilters()
{
    return {
        u"s(\\d+)e(\\d+)"_s,                       // Format 1: s01e01
        u"(\\d+)x(\\d+)"_s,                        // Format 2: 01x01
        u"(\\d{4}[.\\-]\\d{1,2}[.\\-]\\d{1,2})"_s, // Format 3: 2017.01.01
        u"(\\d{1,2}[.\\-]\\d{1,2}[.\\-]\\d{4})"_s, // Format 4: 01.01.2017
        u"\\s-\\s(\\d{2,3})"_s                     // Format 5: Title - 01
    };
}

QStringList RSS::resolveSmartEpisodeFilters(const QStringList &storedFilters)
{
    // Installations that used the previous default filters are migrated to the
    // current ones, whereas custom filters are left unchanged
    const QStringList legacyDefaultFilters =
    {
        u"s(\\d+)e(\\d+)"_s,
        u"(\\d+)x(\\d+)"_s,
        u"(\\d{4}[.\\-]\\d{1,2}[.\\-]\\d{1,2})"_s,
        u"(\\d{1,2}[.\\-]\\d{1,2}[.\\-]\\d{4})"_s
    };

    if (storedFilters == legacyDefaultFilters)
        return defaultSmartEpisodeFilters();

    return storedFilters;
}
