/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  c0re100 <corehusky@gmail.com>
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

#include "peerfilter.h"

#include <algorithm>
#include <fstream>
#include <string>

#include <QFileInfo>
#include <QRegularExpression>
#include <QString>

#include "base/logger.h"

using namespace Qt::StringLiterals;

namespace
{
    bool qregexHasMatch(const QRegularExpression &re, const QString &str)
    {
        const auto match = re.match(str);
        return match.hasMatch();
    }
}

PeerFilter::PeerFilter(const QString &filterFile)
{
    const QString logTag = QFileInfo(filterFile).fileName();

    std::ifstream ifs(filterFile.toStdString());
    std::string peerId;
    std::string client;
    while (ifs >> peerId >> client)
    {
        const QRegularExpression peerIdRe {QString::fromStdString(peerId)};
        const QRegularExpression clientRe {QString::fromStdString(client)};

        const auto msgTmpl = u"'%1': invalid %2 matching expression '%3' detected at line %4, ignoring rule"_s;
        const int line = m_filters.size() + 1;

        if (!peerIdRe.isValid())
            LogMsg(msgTmpl.arg(logTag).arg(u"peer id"_s).arg(peerIdRe.pattern()).arg(line), Log::WARNING);

        if (!clientRe.isValid())
            LogMsg(msgTmpl.arg(logTag).arg(u"client name"_s).arg(clientRe.pattern()).arg(line), Log::WARNING);

        if (peerIdRe.isValid() && clientRe.isValid())
            m_filters.append({peerIdRe, clientRe});
    }
}

bool PeerFilter::matchPeer(const lt::peer_info &info, bool skipName) const
{
    const QString peerId = QString::fromLatin1(info.pid.data(), 8);
    const QString client = QString::fromStdString(info.client);
    return std::any_of(m_filters.cbegin(), m_filters.cend(),
        [&](const auto &filter)
        {
            return qregexHasMatch(filter[0], peerId)
                && (skipName || qregexHasMatch(filter[1], client));
        });
}

bool PeerFilter::isEmpty() const
{
    return m_filters.isEmpty();
}

int PeerFilter::rulesCount() const
{
    return static_cast<int>(m_filters.size());
}
