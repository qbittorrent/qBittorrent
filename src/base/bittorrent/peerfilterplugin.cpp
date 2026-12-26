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

#include "peerfilterplugin.h"

#include <memory>
#include <utility>

PeerFilterPlugin::PeerFilterPlugin(lt::peer_connection_handle p, FilterFunction filter, ActionFunction action)
    : m_peerConnection {p}
    , m_filter {std::move(filter)}
    , m_action {std::move(action)}
{}

bool PeerFilterPlugin::on_handshake(lt::span<char const> d)
{
    handlePeer(true);
    return lt::peer_plugin::on_handshake(d);
}

bool PeerFilterPlugin::on_extension_handshake(lt::bdecode_node const& d)
{
    handlePeer(true);
    return lt::peer_plugin::on_extension_handshake(d);
}

bool PeerFilterPlugin::on_interested()
{
    handlePeer();
    return lt::peer_plugin::on_interested();
}

bool PeerFilterPlugin::on_not_interested()
{
    handlePeer();
    return lt::peer_plugin::on_not_interested();
}

bool PeerFilterPlugin::on_have(lt::piece_index_t p)
{
    handlePeer();
    return lt::peer_plugin::on_have(p);
}

bool PeerFilterPlugin::on_dont_have(lt::piece_index_t p)
{
    handlePeer();
    return lt::peer_plugin::on_dont_have(p);
}

bool PeerFilterPlugin::on_bitfield(lt::bitfield const& bitfield)
{
    handlePeer();
    return lt::peer_plugin::on_bitfield(bitfield);
}

bool PeerFilterPlugin::on_have_all()
{
    handlePeer();
    return lt::peer_plugin::on_have_all();
}

bool PeerFilterPlugin::on_have_none()
{
    handlePeer();
    return lt::peer_plugin::on_have_none();
}

bool PeerFilterPlugin::on_request(lt::peer_request const& r)
{
    handlePeer();
    return lt::peer_plugin::on_request(r);
}

void PeerFilterPlugin::handlePeer(bool handshake)
{
    if (m_stopFiltering)
        return;

    lt::peer_info info;
    m_peerConnection.get_peer_info(info);

    if (m_filter(info, handshake, &m_stopFiltering))
        m_action(m_peerConnection);
}

PeerActionPlugin::PeerActionPlugin(FilterFunction filter, ActionFunction action)
    : m_filter {std::move(filter)}
    , m_action {std::move(action)}
{}

std::shared_ptr<lt::peer_plugin> PeerActionPlugin::new_connection(lt::peer_connection_handle const& p)
{
    return std::make_shared<PeerFilterPlugin>(p, m_filter, m_action);
}
