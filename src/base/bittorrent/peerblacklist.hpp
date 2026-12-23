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

#include <regex>

// Ascertaining a call stack is only useful (and cheap enough to be free) in
// debug builds, where it is written to the log as raw return addresses. Resolve
// them against the matching PDB with a symbolizer (cdb, or a DIA-based tool)
// when reproducing a problem. Release builds compile this out entirely.
#if !defined(NDEBUG)
#if defined(Q_OS_WIN)
#include <windows.h> // ::CaptureStackBackTrace
#elif defined(Q_OS_UNIX)
#include <execinfo.h> // ::backtrace
#endif
#endif

#include <libtorrent/torrent_info.hpp>
#include <libtorrent/version.hpp>

#include <QCoreApplication>
#include <QHostAddress>
#include <QStringList>

#include "base/logger.h"
#include "base/net/geoipmanager.h"
#include "peerfilterplugin.h"

#if !defined(NDEBUG)
inline QString callStackToString()
{
    constexpr int maxFrames = 32;
    void *frames[maxFrames] = {};
    int firstFrame = 0;
    int count = 0;
#if defined(Q_OS_WIN)
    count = ::CaptureStackBackTrace(1, maxFrames, frames, nullptr);
#elif defined(Q_OS_UNIX)
    count = ::backtrace(frames, maxFrames);
    firstFrame = 1; // drop backtrace()'s own frame
#endif

    QStringList addresses;
    addresses.reserve(count - firstFrame);
    for (int i = firstFrame; i < count; ++i)
        addresses.append(QStringLiteral("0x%1").arg(reinterpret_cast<quintptr>(frames[i]), 16, 16, QLatin1Char('0')));
    return addresses.join(QStringLiteral(", "));
}
#endif

inline lt::tcp::endpoint peerRemoteEndpoint(const lt::peer_info &info)
{
#if LIBTORRENT_VERSION_NUM >= 20100
    return info.remote_endpoint();
#else
    return info.ip;
#endif
}

// Resolve a peer's country code via GeoIP.
//
// The GeoIPManager singleton is created by the application on the main thread
// only *after* the torrent session has finished restoring (see the
// Session::restored handler in Application), while these filters run on
// libtorrent's thread and can be invoked during that restore. instance() may
// therefore return nullptr here; dereferencing it used to crash
// (GeoIPManager::lookup with a null `this`). Report the condition once and
// treat the peer as having no country, exactly as when geolocation lookups are
// disabled.
inline QString lookupPeerCountry(const lt::peer_info &info)
{
    if (const Net::GeoIPManager *const geoIPManager = Net::GeoIPManager::instance())
        return geoIPManager->lookup(QHostAddress(peerRemoteEndpoint(info).data()));

    static bool reported = false;
    if (!reported)
    {
        reported = true;
        LogMsg(QCoreApplication::translate("peer_blacklist",
                   "Peer filter ran before the IP geolocation database was "
                   "initialized; skipping the country check for this peer."),
               Log::WARNING);
#if !defined(NDEBUG)
        LogMsg(QCoreApplication::translate("peer_blacklist", "GeoIP guard call stack: %1")
                   .arg(callStackToString()),
               Log::WARNING);
#endif
    }
    return {};
}

// bad peer filter
inline bool isBadPeer(const lt::peer_info &info)
{
    static const std::regex idFilter("-(XL|SD|XF|QD|BN|DL|TS|DT|HP|GT)(\\d+)-");
    static const std::regex uaFilter(R"((\d+.\d+.\d+.\d+|cacao_torrent))");
    static const std::regex consumeFilter(R"(((dt|hp|xm)/torrent|Gopeed dev|Rain \d+(\.\d+)*|(Taipei-torrent( dev)?)))", std::regex_constants::icase);

    // Anyway, block dt/torrent and Taipei-torrent with specific case first.
    if (std::regex_match(info.client, consumeFilter))
        return true;

    return std::regex_match(info.pid.data(), info.pid.data() + 8, idFilter)
        || std::regex_match(info.client, uaFilter);
}

// drop connection action
inline void dropConnection(lt::peer_connection_handle ph)
{
    ph.disconnect(boost::asio::error::connection_refused, lt::operation_t::bittorrent, lt::disconnect_severity_t{0});
}

template <typename F>
auto wrapFilter(F filter)
{
    return [=](const lt::peer_info &info, bool handshake, bool *stopFiltering) -> bool
    {
        bool matched = filter(info);
        *stopFiltering = !handshake && !matched;
        return matched;
    };
}

inline std::shared_ptr<lt::torrent_plugin> createPeerActionPlugin(
    const lt::torrent_handle &th,
    FilterFunction filter,
    ActionFunction action)
{
    // ignore private torrents
    if (th.torrent_file() && th.torrent_file()->priv())
        return nullptr;

    return std::make_shared<PeerActionPlugin>(std::move(filter), std::move(action));
}

// plugins factory functions

inline std::shared_ptr<lt::torrent_plugin> createDropBadPeersPlugin(const lt::torrent_handle &th, ClientData)
{
    return createPeerActionPlugin(th, wrapFilter(isBadPeer), dropConnection);
}
