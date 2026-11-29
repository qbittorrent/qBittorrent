/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2022  Vladimir Golovnev <glassez@yandex.ru>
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

#include "torrentcontentitemdelegate.h"

#include <limits>

#include <QModelIndex>
#include <QPainter>
#include <QProgressBar>
#include <QSpinBox>

#include "base/bittorrent/torrent.h"
#include "gui/torrentcontentmodel.h"

TorrentContentItemDelegate::TorrentContentItemDelegate(QWidget *parent)
    : QStyledItemDelegate(parent)
{
}

void TorrentContentItemDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    if (index.column() != TorrentContentModelItem::COL_ORDER)
        return;

    auto *spinBox = static_cast<QSpinBox *>(editor);
    spinBox->setValue(index.data(TorrentContentModel::UnderlyingDataRole).toInt());
}

QWidget *TorrentContentItemDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &index) const
{
    if ((index.column() != TorrentContentModelItem::COL_ORDER) || !(index.flags() & Qt::ItemIsEditable))
        return nullptr;

    // Download order (rank): 0 means "no order", lower values are downloaded first
    auto *editor = new QSpinBox(parent);
    editor->setAutoFillBackground(true);
    editor->setFocusPolicy(Qt::StrongFocus);
    editor->setRange(0, std::numeric_limits<int>::max());
    editor->setSpecialValueText(tr("None", "None (download order)"));
    editor->setToolTip(tr("Files with a lower number are downloaded first. Files with the same number are downloaded together."));
    return editor;
}

void TorrentContentItemDelegate::setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const
{
    if (index.column() != TorrentContentModelItem::COL_ORDER)
        return;

    auto *spinBox = static_cast<QSpinBox *>(editor);
    spinBox->interpretText();
    if (spinBox->value() != index.data(TorrentContentModel::UnderlyingDataRole).toInt())
        model->setData(index, spinBox->value());
}

void TorrentContentItemDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &) const
{
    editor->setGeometry(option.rect);
}

void TorrentContentItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    switch (index.column())
    {
    case TorrentContentModelItem::COL_PROGRESS:
        {
            const int progress = static_cast<int>(index.data(TorrentContentModel::UnderlyingDataRole).toReal());
            const auto checkState = index.sibling(index.row(), TorrentContentModelItem::COL_NAME).data(Qt::CheckStateRole).value<Qt::CheckState>();
            const bool isEnabled = (checkState != Qt::Unchecked);

            QStyleOptionViewItem customOption {option};
            customOption.state.setFlag(QStyle::State_Enabled, isEnabled);

            m_progressBarPainter.paint(painter, customOption, index.data().toString(), progress);
        }
        break;
    default:
        QStyledItemDelegate::paint(painter, option, index);
        break;
    }
}
