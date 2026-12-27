/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  The qBittorrent project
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

#include <libtorrent/peer_info.hpp>

#include <QBitArray>
#include <QObject>
#include <QTest>

#include "base/bittorrent/peerinfo.h"

class TestBittorrentPeerInfo final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestBittorrentPeerInfo)

public:
    TestBittorrentPeerInfo() = default;

private slots:
    void testRelevance() const
    {
        // descending, so that reused heap blocks hold stale set bits past the end of smaller arrays
        for (int count = 256; count > 0; --count)
        {
            QBitArray allPieces {count, true};
            allPieces.clearBit(0);

            lt::peer_info nativeInfo;
            QCOMPARE(BitTorrent::PeerInfo(nativeInfo, allPieces).relevance(), 0.0);

            nativeInfo.pieces.resize(count, true);
            QCOMPARE(BitTorrent::PeerInfo(nativeInfo, allPieces).relevance(), 1.0);
        }
    }
};

QTEST_APPLESS_MAIN(TestBittorrentPeerInfo)
#include "testbittorrentpeerinfo.moc"
