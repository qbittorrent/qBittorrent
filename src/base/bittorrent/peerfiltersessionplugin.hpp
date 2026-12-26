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

#pragma once

#include <libtorrent/version.hpp>

#include <memory>

#include <boost/asio/error.hpp>

#include <libtorrent/extensions.hpp>
#include <libtorrent/peer_info.hpp>
#if LIBTORRENT_VERSION_NUM >= 20000
#include <libtorrent/client_data.hpp>
#endif

#include <QDir>
#include <QFile>

#include "base/logger.h"
#include "base/path.h"
#include "base/profile.h"
#include "peerfilter.cpp"
#include "peerfilterplugin.cpp"

using namespace Qt::StringLiterals;

namespace
{
    using PeerActionPluginType = PeerActionPlugin;

#if LIBTORRENT_VERSION_NUM >= 20000
    using PeerFilterUserData = lt::client_data_t;
#else
    using PeerFilterUserData = void *;
#endif
}

// filter factory function
inline std::unique_ptr<PeerFilter> createPeerFilter(const QString &filename)
{
    Path qbtDataDir = specialFolderLocation(SpecialFolder::Data) / Path(filename);

    QString filterFile = qbtDataDir.toString();
    // do not create plugin if filter file doesn't exists
    if (!QFile::exists(filterFile))
    {
        LogMsg(u"'%1' doesn't exist. The corresponding filter is disabled."_s.arg(filename), Log::NORMAL);

        return nullptr;
    }

    auto filter = std::make_unique<PeerFilter>(filterFile);
    if (filter->isEmpty())
    {
        LogMsg(u"'%1' has no valid rules. The corresponding filter is disabled."_s.arg(filename), Log::WARNING);
        filter.reset();
    }
    else
    {
        LogMsg(u"'%1' contains %2 valid rules."_s.arg(filename).arg(filter->rulesCount()), Log::INFO);
    }

    return filter;
}

// drop connection action
inline void dropPeerConnection(lt::peer_connection_handle ph)
{
    ph.disconnect(boost::asio::error::connection_refused
        , lt::operation_t::bittorrent
        , lt::disconnect_severity_t{0});
}

class PeerFilterSessionPlugin final : public lt::plugin
{
public:
    PeerFilterSessionPlugin()
        : m_blacklist {createPeerFilter(QStringLiteral("peer_blacklist.txt"))}
        , m_whitelist {createPeerFilter(QStringLiteral("peer_whitelist.txt"))}
    {
    }

    std::shared_ptr<lt::torrent_plugin> new_torrent(const lt::torrent_handle &th, PeerFilterUserData) override
    {
        // do not waste CPU and memory for useless objects when no filters are enabled
        if (!m_blacklist && !m_whitelist)
            return nullptr;

        // ignore private torrents
        if (th.torrent_file() && th.torrent_file()->priv())
            return nullptr;

        return std::make_shared<PeerActionPluginType>(
            [this](auto &&...args) -> bool { return filter(args...); }, dropPeerConnection);
    }

protected:
    bool filter(const lt::peer_info &info, bool handshake, bool *stopFiltering) const
    {
        if (m_blacklist)
        {
            // always match with both pid & client name when applying blacklist
            bool matchedBlacklist = m_blacklist->matchPeer(info, false);
            if (matchedBlacklist)
            {
                *stopFiltering = true;
                return true;
            }
        }

        if (m_whitelist)
        {
            bool matchedWhitelist = m_whitelist->matchPeer(info, handshake);
            if (!matchedWhitelist)
            {
                *stopFiltering = true;
                return true;
            }
        }

        // if the peer got passed the handshake phase and get here, don't filter it anymore
        if (!handshake)
        {
            *stopFiltering = true;
        }
        return false;
    }

private:
    std::unique_ptr<PeerFilter> m_blacklist;
    std::unique_ptr<PeerFilter> m_whitelist;
};
