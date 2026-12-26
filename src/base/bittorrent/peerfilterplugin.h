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

#include <functional>
#include <memory>

#include <libtorrent/extensions.hpp>
#include <libtorrent/peer_connection_handle.hpp>

#if (LIBTORRENT_VERSION_NUM >= 20000)
using ClientData = lt::client_data_t;
#else
using ClientData = void*;
#endif

using FilterFunction = std::function<bool(const lt::peer_info&, bool, bool*)>;
using ActionFunction = std::function<void(lt::peer_connection_handle)>;

class PeerFilterPlugin final : public lt::peer_plugin
{
public:
    PeerFilterPlugin(lt::peer_connection_handle p, FilterFunction filter, ActionFunction action);

    bool on_handshake(lt::span<char const> d) override;
    bool on_extension_handshake(lt::bdecode_node const& d) override;
    bool on_interested() override;
    bool on_not_interested() override;
    bool on_have(lt::piece_index_t p) override;
    bool on_dont_have(lt::piece_index_t p) override;
    bool on_bitfield(lt::bitfield const& bitfield) override;
    bool on_have_all() override;
    bool on_have_none() override;
    bool on_request(lt::peer_request const& r) override;

protected:
    void handlePeer(bool handshake = false);

private:
    lt::peer_connection_handle m_peerConnection;

    FilterFunction m_filter;
    ActionFunction m_action;

    bool m_stopFiltering = false;
};

class PeerActionPlugin : public lt::torrent_plugin
{
public:
    PeerActionPlugin(FilterFunction filter, ActionFunction action);

    std::shared_ptr<lt::peer_plugin> new_connection(lt::peer_connection_handle const& p) override;

private:
    FilterFunction m_filter;
    ActionFunction m_action;
};
