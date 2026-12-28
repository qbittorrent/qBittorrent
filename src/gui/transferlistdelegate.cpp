/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2025  Vladimir Golovnev <glassez@yandex.ru>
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

#include "transferlistdelegate.h"

#include <QModelIndex>

#include "base/global.h"
#include "base/preferences.h"
#include "transferlistmodel.h"
#include "uithememanager.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    QHash<BitTorrent::TorrentState, QColor> progressBarStateColorsFromUITheme()
    {
        struct StateColorDescriptor
        {
            const BitTorrent::TorrentState state;
            const QString id;
        };

        const StateColorDescriptor colorDescriptors[] =
        {
            {BitTorrent::TorrentState::Downloading, u"TransferList.ProgressBar.Downloading"_s},
            {BitTorrent::TorrentState::StalledDownloading, u"TransferList.ProgressBar.StalledDownloading"_s},
            {BitTorrent::TorrentState::DownloadingMetadata, u"TransferList.ProgressBar.DownloadingMetadata"_s},
            {BitTorrent::TorrentState::ForcedDownloadingMetadata, u"TransferList.ProgressBar.ForcedDownloadingMetadata"_s},
            {BitTorrent::TorrentState::ForcedDownloading, u"TransferList.ProgressBar.ForcedDownloading"_s},
            {BitTorrent::TorrentState::Uploading, u"TransferList.ProgressBar.Uploading"_s},
            {BitTorrent::TorrentState::StalledUploading, u"TransferList.ProgressBar.StalledUploading"_s},
            {BitTorrent::TorrentState::ForcedUploading, u"TransferList.ProgressBar.ForcedUploading"_s},
            {BitTorrent::TorrentState::QueuedDownloading, u"TransferList.ProgressBar.QueuedDownloading"_s},
            {BitTorrent::TorrentState::QueuedUploading, u"TransferList.ProgressBar.QueuedUploading"_s},
            {BitTorrent::TorrentState::CheckingDownloading, u"TransferList.ProgressBar.CheckingDownloading"_s},
            {BitTorrent::TorrentState::CheckingUploading, u"TransferList.ProgressBar.CheckingUploading"_s},
            {BitTorrent::TorrentState::CheckingResumeData, u"TransferList.ProgressBar.CheckingResumeData"_s},
            {BitTorrent::TorrentState::StoppedDownloading, u"TransferList.ProgressBar.StoppedDownloading"_s},
            {BitTorrent::TorrentState::StoppedUploading, u"TransferList.ProgressBar.StoppedUploading"_s},
            {BitTorrent::TorrentState::Moving, u"TransferList.ProgressBar.Moving"_s},
            {BitTorrent::TorrentState::MissingFiles, u"TransferList.ProgressBar.MissingFiles"_s},
            {BitTorrent::TorrentState::Error, u"TransferList.ProgressBar.Error"_s}
        };

        QHash<BitTorrent::TorrentState, QColor> colors;
        for (const StateColorDescriptor &colorDescriptor : colorDescriptors)
        {
            const QColor themeColor = UIThemeManager::instance()->getColor(colorDescriptor.id);
            if (themeColor.isValid())
                colors.insert(colorDescriptor.state, themeColor);
        }
        return colors;
    }
}

TransferListDelegate::TransferListDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
    loadUIThemeResources();
    connect(UIThemeManager::instance(), &UIThemeManager::themeChanged, this, &TransferListDelegate::loadUIThemeResources);
}

void TransferListDelegate::loadUIThemeResources()
{
    m_stateProgressBarColors = progressBarStateColorsFromUITheme();
}

QSize TransferListDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // Reimplementing sizeHint() because the 'name' column contains text+icon.
    // When that WHOLE column goes out of view(eg user scrolls horizontally)
    // the rows shrink if the text's height is smaller than the icon's height.
    // This happens because icon from the 'name' column is no longer drawn.

    if (m_nameColHeight == -1)
    {
        const QModelIndex nameColumn = index.sibling(index.row(), TransferListModel::TR_NAME);
        m_nameColHeight = QStyledItemDelegate::sizeHint(option, nameColumn).height();
    }

    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(std::max(m_nameColHeight, size.height()));
    return size;
}

void TransferListDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    switch (index.column())
    {
    case TransferListModel::TR_PROGRESS:
        {
            using namespace BitTorrent;

            const auto isEnableState = [](const TorrentState state) -> bool
            {
                switch (state)
                {
                case TorrentState::Error:
                case TorrentState::StoppedDownloading:
                case TorrentState::Unknown:
                    return false;
                default:
                    return true;
                }
            };

            const int progress = static_cast<int>(index.data(TransferListModel::UnderlyingDataRole).toReal());

            const QModelIndex statusIndex = index.siblingAtColumn(TransferListModel::TR_STATUS);
            const auto torrentState = statusIndex.data(TransferListModel::UnderlyingDataRole).value<TorrentState>();

            QStyleOptionViewItem customOption {option};
            customOption.state.setFlag(QStyle::State_Enabled, isEnableState(torrentState));

            QColor color = m_stateProgressBarColors.value(torrentState);
            if (!color.isValid() && Preferences::instance()->getProgressBarFollowsTextColor())
                color = index.data(Qt::ForegroundRole).value<QColor>();

            m_progressBarPainter.paint(painter, customOption, index.data().toString(), progress, color);
        }
        break;
    default:
        QStyledItemDelegate::paint(painter, option, index);
        break;
    }
}
