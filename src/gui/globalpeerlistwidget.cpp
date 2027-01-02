/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023-2025  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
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

#include "globalpeerlistwidget.h"

#include <QFuture>
#include <QHash>
#include <QHeaderView>
#include <QList>
#include <QMenu>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/peerinfo.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/preferences.h"

GlobalPeerListWidget::GlobalPeerListWidget(QWidget *parent)
    : PeerListWidget(Preferences::instance()->getGlobalPeerListState(), true, parent)
    , m_storeResolveCountries {u"GUI/Qt6/GlobalPeerList/ResolveCountries"_s}
{
    if (Preferences::instance()->getGlobalPeerListState().isEmpty())
        header()->moveSection(header()->visualIndex(PeerListColumns::TORRENT), 0);

    const bool resolveCountries = Preferences::instance()->resolvePeerCountries();
    if (resolveCountries && !m_storeResolveCountries)
    {
        showColumn(PeerListColumns::COUNTRY);
        if (columnWidth(PeerListColumns::COUNTRY) <= 0)
            resizeColumnToContents(PeerListColumns::COUNTRY);
    }
    m_storeResolveCountries = resolveCountries;
}

GlobalPeerListWidget::~GlobalPeerListWidget()
{
    saveSettings();
    m_storeResolveCountries = Preferences::instance()->resolvePeerCountries();
}

void GlobalPeerListWidget::loadPeers()
{
    if (m_isLoading)
        return;

    m_isLoading = true;
    BitTorrent::Session::instance()->fetchPeerInfo().then(this
        , [this](const QHash<BitTorrent::TorrentID, QList<BitTorrent::PeerInfo>> &peers)
    {
        m_isLoading = false;

        QHash<const BitTorrent::Torrent *, QList<BitTorrent::PeerInfo>> torrentPeers;
        torrentPeers.reserve(peers.size());
        for (auto it = peers.cbegin(); it != peers.cend(); ++it)
        {
            if (const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(it.key()))
                torrentPeers.insert(torrent, it.value());
        }

        updatePeers(torrentPeers);
    });
}

void GlobalPeerListWidget::saveSettings() const
{
    Preferences::instance()->setGlobalPeerListState(header()->saveState());
}

void GlobalPeerListWidget::showPeerListMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setToolTipsVisible(true);
    addPeerActions(menu);
    menu->popup(QCursor::pos());
}

void GlobalPeerListWidget::reloadPeers()
{
    loadPeers();
}
