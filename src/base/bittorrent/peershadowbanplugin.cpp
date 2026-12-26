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

#include "peershadowbanplugin.h"

#include <memory>

#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_info.hpp>

#include <QString>
#include <QStringList>

#include "base/algorithm.h"
#include "base/settingvalue.h"

PeerShadowbanPlugin::PeerShadowbanPlugin(lt::peer_connection_handle p)
    : m_peerConnection {p}
{
}

bool PeerShadowbanPlugin::on_request(lt::peer_request const &r)
{
    if (isShadowbannedPeer())
        return true;

    return peer_plugin::on_request(r);
}

// don't send request if peer shadowbanned to prevent use this function to leech
bool PeerShadowbanPlugin::write_request(lt::peer_request const &r)
{
    if (isShadowbannedPeer())
        return true;

    return peer_plugin::write_request(r);
}

bool PeerShadowbanPlugin::isShadowbannedPeer()
{
    const QString peerIp = QString::fromStdString(m_peerConnection.remote().address().to_string());
    const QStringList shadowbannedIPs = CachedSettingValue<QStringList>(
            u"State/ShadowBannedIPs"_s, QStringList(), &Algorithm::sorted<QStringList>).get();

    return shadowbannedIPs.contains(peerIp);
}

std::shared_ptr<lt::peer_plugin> PeerShadowbanActionPlugin::new_connection(lt::peer_connection_handle const &p)
{
    return std::make_shared<PeerShadowbanPlugin>(p);
}

std::shared_ptr<lt::torrent_plugin> createPeerShadowbanPlugin(const lt::torrent_handle &th, ClientData)
{
    // ignore private torrents
    if (th.torrent_file() && th.torrent_file()->priv())
        return nullptr;

    return std::make_shared<PeerShadowbanActionPlugin>();
}
