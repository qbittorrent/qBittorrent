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

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QBitArray>
#include <QColor>
#include <QComboBox>
#include <QImage>
#include <QModelIndex>
#include <QPainter>
#include <QProgressBar>
#include <QStyle>

#include "base/bittorrent/downloadpriority.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "gui/torrentcontentmodel.h"
#include "gui/uithememanager.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    QRgb mixTwoColors(const QRgb rgb1, const QRgb rgb2, const float ratio)
    {
        const int r1 = qRed(rgb1);
        const int g1 = qGreen(rgb1);
        const int b1 = qBlue(rgb1);

        const int r2 = qRed(rgb2);
        const int g2 = qGreen(rgb2);
        const int b2 = qBlue(rgb2);

        const float ratioN = 1.0f - ratio;
        const int r = static_cast<int>((r1 * ratioN) + (r2 * ratio));
        const int g = static_cast<int>((g1 * ratioN) + (g2 * ratio));
        const int b = static_cast<int>((b1 * ratioN) + (b2 * ratio));

        return qRgb(r, g, b);
    }

    QList<float> bitfieldToFloatVector(const QBitArray &vecin, const int reqSize)
    {
        if (reqSize <= 0)
            return {};

        QList<float> result(reqSize, 0.0f);
        if (vecin.isEmpty())
            return result;

        const float ratio = vecin.size() / static_cast<float>(reqSize);
        for (int x = 0; x < reqSize; ++x)
        {
            const float fromR = x * ratio;
            const float toR = (x + 1) * ratio;

            const int fromC = std::min(static_cast<int>(fromR), static_cast<int>(vecin.size()) - 1);
            int toC = static_cast<int>(std::ceil(toR));
            if (toC > vecin.size())
                toC = static_cast<int>(vecin.size());
            if (toC <= fromC)
                toC = fromC + 1;

            int x2 = fromC;
            const int toCMinusOne = toC - 1;
            float value = 0.0f;

            if (x2 == toCMinusOne)
            {
                if (vecin[x2])
                    value += ratio;
                ++x2;
            }
            else
            {
                if (x2 != fromR)
                {
                    if (vecin[x2])
                        value += 1.0f - (fromR - fromC);
                    ++x2;
                }

                for (; x2 < toCMinusOne; ++x2)
                {
                    if (vecin[x2])
                        value += 1.0f;
                }

                if (x2 == toCMinusOne)
                {
                    if (vecin[x2])
                        value += 1.0f - (toC - toR);
                    ++x2;
                }
            }

            value = std::min(value / ratio, 1.0f);
            result[x] = value;
        }

        return result;
    }

    void paintFilePiecesBar(QPainter *painter, const QStyleOptionViewItem &option
            , const QBitArray &pieces, const QBitArray &dlPieces, const bool isEnabled)
    {
        const QWidget *widget = option.widget;
        const QStyle *style = widget ? widget->style() : QApplication::style();

        painter->save();
        style->drawPrimitive(QStyle::PE_PanelItemViewItem, &option, painter, widget);

        const QRect barRect = option.rect.adjusted(2, 3, -2, -3);
        if (!pieces.isEmpty() && (barRect.width() > 2) && (barRect.height() > 2))
        {
            const auto *theme = UIThemeManager::instance();
            const QPalette::ColorGroup colorGroup = isEnabled ? QPalette::Active : QPalette::Disabled;

            QColor bgColor = theme->getColor(u"PiecesBar.MissingPiece"_s);
            if (!bgColor.isValid())
                bgColor = option.palette.color(colorGroup, QPalette::Base);

            QColor pieceColor = theme->getColor(u"PiecesBar.Piece"_s);
            if (!pieceColor.isValid())
                pieceColor = option.palette.color(colorGroup, QPalette::Highlight);

            QColor dlPieceColor = theme->getColor(u"PiecesBar.PartialPiece"_s);
            if (!dlPieceColor.isValid())
            {
                const QColor green {Qt::green};
                dlPieceColor = QColor::fromHsl(green.hslHue(), pieceColor.hslSaturation(), pieceColor.lightness());
            }

            QColor borderColor = theme->getColor(u"PiecesBar.Border"_s);
            if (!borderColor.isValid())
                borderColor = option.palette.color(colorGroup, QPalette::Mid);

            if (!isEnabled)
            {
                pieceColor = pieceColor.darker(140);
                dlPieceColor = dlPieceColor.darker(140);
            }

            const QRect innerRect = barRect.adjusted(1, 1, -1, -1);
            const int imgWidth = innerRect.width();
            QImage image {imgWidth, 1, QImage::Format_RGB888};
            if (!image.isNull())
            {
                const QList<float> scaledPieces = bitfieldToFloatVector(pieces, imgWidth);
                const QList<float> scaledPiecesDl = bitfieldToFloatVector(dlPieces, imgWidth);

                for (int x = 0; x < imgWidth; ++x)
                {
                    const float haveRatio = scaledPieces.at(x);
                    const float dlRatio = scaledPiecesDl.at(x);
                    if (dlRatio > 0.0f)
                    {
                        const float fillRatio = std::min(haveRatio + dlRatio, 1.0f);
                        const float mixRatio = dlRatio / (haveRatio + dlRatio);
                        QRgb mixed = mixTwoColors(pieceColor.rgb(), dlPieceColor.rgb(), mixRatio);
                        mixed = mixTwoColors(bgColor.rgb(), mixed, fillRatio);
                        image.setPixel(x, 0, mixed);
                    }
                    else
                    {
                        const QRgb pixel = mixTwoColors(bgColor.rgb(), pieceColor.rgb(), haveRatio);
                        image.setPixel(x, 0, pixel);
                    }
                }

                painter->drawImage(innerRect, image);
            }

            painter->setPen(borderColor);
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(barRect.adjusted(0, 0, -1, -1));
        }

        painter->restore();
    }
}

TorrentContentItemDelegate::TorrentContentItemDelegate(QWidget *parent)
    : QStyledItemDelegate(parent)
{
}

void TorrentContentItemDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    auto *combobox = static_cast<QComboBox *>(editor);
    // Set combobox index
    const int priority = index.data(TorrentContentModel::UnderlyingDataRole).toInt();
    switch (static_cast<BitTorrent::DownloadPriority>(priority))
    {
    case BitTorrent::DownloadPriority::Ignored:
        combobox->setCurrentIndex(0);
        break;
    case BitTorrent::DownloadPriority::High:
        combobox->setCurrentIndex(2);
        break;
    case BitTorrent::DownloadPriority::Maximum:
        combobox->setCurrentIndex(3);
        break;
    case BitTorrent::DownloadPriority::Mixed:
        combobox->setCurrentIndex(4);
        break;
    default:
        combobox->setCurrentIndex(1);
        break;
    }
}

QWidget *TorrentContentItemDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &index) const
{
    if (index.column() != TorrentContentModelItem::COL_PRIO)
        return nullptr;

    auto *editor = new QComboBox(parent);
    editor->setAutoFillBackground(true);
    editor->setFocusPolicy(Qt::StrongFocus);
    editor->addItem(tr("Do not download", "Do not download (priority)"));
    editor->addItem(tr("Normal", "Normal (priority)"));
    editor->addItem(tr("High", "High (priority)"));
    editor->addItem(tr("Maximum", "Maximum (priority)"));

    // add Mixed priority item to the new combobox only for those items with Mixed priority
    const auto priority = static_cast<BitTorrent::DownloadPriority>(index.data(TorrentContentModel::UnderlyingDataRole).toInt());
    if (priority == BitTorrent::DownloadPriority::Mixed)
    {
        editor->addItem(tr("Mixed", "Mixed (priorities)"));
    }

    connect(editor, &QComboBox::currentIndexChanged, this, [this, editor]()
    {
        emit const_cast<TorrentContentItemDelegate *>(this)->commitData(editor);
    });

    return editor;
}

void TorrentContentItemDelegate::setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const
{
    const auto *combobox = static_cast<QComboBox *>(editor);

    BitTorrent::DownloadPriority prio = BitTorrent::DownloadPriority::Normal; // NORMAL
    switch (combobox->currentIndex())
    {
    case 0:
        prio = BitTorrent::DownloadPriority::Ignored; // IGNORED
        break;
    case 2:
        prio = BitTorrent::DownloadPriority::High; // HIGH
        break;
    case 3:
        prio = BitTorrent::DownloadPriority::Maximum; // MAX
        break;
    case 4:
        prio = BitTorrent::DownloadPriority::Mixed; // MIXED
        break;
    }

    const int newPriority = static_cast<int>(prio);
    const int previousPriority = index.data(TorrentContentModel::UnderlyingDataRole).toInt();

    if (newPriority != previousPriority)
    {
        model->setData(index, newPriority);
    }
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
            const int priority = index.sibling(index.row(), TorrentContentModelItem::COL_PRIO).data(TorrentContentModel::UnderlyingDataRole).toInt();
            const bool isEnabled = static_cast<BitTorrent::DownloadPriority>(priority) != BitTorrent::DownloadPriority::Ignored;

            QStyleOptionViewItem customOption {option};
            customOption.state.setFlag(QStyle::State_Enabled, isEnabled);

            m_progressBarPainter.paint(painter, customOption, index.data().toString(), progress);
        }
        break;
    case TorrentContentModelItem::COL_PIECES:
        {
            const int priority = index.sibling(index.row(), TorrentContentModelItem::COL_PRIO).data(TorrentContentModel::UnderlyingDataRole).toInt();
            const bool isEnabled = static_cast<BitTorrent::DownloadPriority>(priority) != BitTorrent::DownloadPriority::Ignored;
            const QBitArray pieces = index.data(TorrentContentModel::PiecesBitfieldRole).toBitArray();
            const QBitArray dlPieces = index.data(TorrentContentModel::DownloadingPiecesBitfieldRole).toBitArray();

            paintFilePiecesBar(painter, option, pieces, dlPieces, isEnabled);
        }
        break;
#if defined(Q_OS_MACOS) && (QT_VERSION < QT_VERSION_CHECK(6, 12, 1))
    case TorrentContentModelItem::COL_NAME:
        {
            // Workaround for QTBUG-150017: with Liquid Glass (macOS 26+), the macOS style draws
            // the item check indicator at a wrong position unless its rect starts at the painter
            // origin, so the check boxes end up clipped away and become invisible.
            // Translate the painter so that the check indicator is located at the origin.
            QStyleOptionViewItem customOption {option};
            initStyleOption(&customOption, index);

            const QWidget *widget = customOption.widget;
            const QStyle *style = widget ? widget->style() : QApplication::style();
            const QPoint offset = style->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &customOption, widget).topLeft();
            customOption.rect.translate(-offset);

            painter->save();
            painter->translate(offset);
            style->drawControl(QStyle::CE_ItemViewItem, &customOption, painter, widget);
            painter->restore();
        }
        break;
#endif
    default:
        QStyledItemDelegate::paint(painter, option, index);
        break;
    }
}
