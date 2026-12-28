/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2013  Nick Tiskov <daymansmail@gmail.com>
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

#include "statsdialog.h"
#include "gui/desktopstyle/desktopstyle.h"

#include <algorithm>

#include "base/bittorrent/cachestatus.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/utils/misc.h"
#include "base/utils/string.h"
#include "ui_statsdialog.h"
#include "utils.h"

#define SETTINGS_KEY(name) u"StatisticsDialog/" name

StatsDialog::StatsDialog(QWidget *parent)
    : QDialog(parent)
    , m_ui(new Ui::StatsDialog)
    , m_storeDialogSize(SETTINGS_KEY(u"Size"_s))
{
    m_ui->setupUi(this);

    if (DesktopStyle::isActive())
    {
        resize(440, 540);
        const int gap = qMax(4, fontMetrics().height() / 3);
        m_ui->verticalLayout->setContentsMargins(0, 0, 0, 0);
        m_ui->verticalLayout->setSpacing(0);
        m_ui->verticalLayout_2->setContentsMargins(3 * gap, 3 * gap, 3 * gap, 2 * gap);
        m_ui->verticalLayout_2->setSpacing(2 * gap);
        m_ui->buttonBox->setContentsMargins(3 * gap, 2 * gap, 3 * gap, 2 * gap);

        for (QGroupBox *section : {m_ui->groupUser, m_ui->groupCache, m_ui->groupPerf, m_ui->groupTracker})
        {
            auto *grid = qobject_cast<QGridLayout *>(section->layout());
            grid->setContentsMargins(0, gap, 0, gap);
            grid->setVerticalSpacing(gap);
            grid->setHorizontalSpacing(3 * gap);
            grid->setColumnStretch(0, 1);
            for (int row = 0; row < grid->rowCount(); ++row)
            {
                auto *caption = qobject_cast<QLabel *>(grid->itemAtPosition(row, 0)->widget());
                auto *value = qobject_cast<QLabel *>(grid->itemAtPosition(row, 1)->widget());
                caption->setWordWrap(true);
                caption->setBuddy(value);
                value->setProperty("metricValue", true);
                value->setAccessibleName(caption->text());
                value->setTextInteractionFlags(Qt::TextSelectableByMouse);
            }
        }
    }

#ifdef QBT_USES_LIBTORRENT2
    m_ui->labelCacheHitsText->hide();
    m_ui->labelCacheHits->hide();
#endif

    connect(m_ui->buttonBox, &QDialogButtonBox::clicked, this, &StatsDialog::close);

    connect(BitTorrent::Session::instance(), &BitTorrent::Session::statsUpdated
            , this, &StatsDialog::update);
    update();

    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        resize(dialogSize);
}

StatsDialog::~StatsDialog()
{
    m_storeDialogSize = size();
    delete m_ui;
}

void StatsDialog::update()
{
    const BitTorrent::SessionStatus &ss = BitTorrent::Session::instance()->status();
    const BitTorrent::CacheStatus &cs = BitTorrent::Session::instance()->cacheStatus();

    // All-time DL/UL
    const qint64 atd = ss.allTimeDownload;
    const qint64 atu = ss.allTimeUpload;
    m_ui->labelAlltimeDL->setText(Utils::Misc::friendlyUnit(atd));
    m_ui->labelAlltimeUL->setText(Utils::Misc::friendlyUnit(atu));
    // Total waste (this session)
    m_ui->labelWaste->setText(Utils::Misc::friendlyUnit(ss.totalWasted));
    // Global ratio
    m_ui->labelGlobalRatio->setText(
                ((atd > 0) && (atu > 0))
                ? Utils::String::fromDouble(static_cast<qreal>(atu) / atd, 2)
                : u"-"_s);
#ifndef QBT_USES_LIBTORRENT2
    // Cache hits
    const qreal readRatio = cs.readRatio;
    m_ui->labelCacheHits->setText(u"%1%"_s.arg((readRatio > 0)
        ? Utils::String::fromDouble((100 * readRatio), 2)
        : u"0"_s));
#endif
    // Buffers size
    m_ui->labelTotalBuf->setText(Utils::Misc::friendlyUnit(cs.totalUsedBuffers * 16 * 1024));

    // Disk overload (100%) equivalent
    // From lt manual: disk_write_queue and disk_read_queue are the number of peers currently waiting on a disk write or disk read
    // to complete before it receives or sends any more data on the socket. It's a metric of how disk bound you are.
    m_ui->labelWriteStarve->setText(u"%1%"_s.arg(((ss.diskWriteQueue > 0) && (ss.peersCount > 0))
        ? Utils::String::fromDouble((100. * ss.diskWriteQueue / ss.peersCount), 2)
        : u"0"_s));
    m_ui->labelReadStarve->setText(u"%1%"_s.arg(((ss.diskReadQueue > 0) && (ss.peersCount > 0))
        ? Utils::String::fromDouble((100. * ss.diskReadQueue / ss.peersCount), 2)
        : u"0"_s));

    // Disk queues
    const QString usSuffix = tr("%1 μs");
    m_ui->labelQueuedJobs->setText(QString::number(cs.jobQueueLength));
    m_ui->labelJobsTime->setText(usSuffix.arg(cs.averageJobTime));
    m_ui->labelQueuedBytes->setText(Utils::Misc::friendlyUnit(cs.queuedBytes));
    m_ui->labelRequestLatency->setText(usSuffix.arg(cs.requestLatency));

    // Total connected peers
    m_ui->labelPeers->setText(QString::number(ss.peersCount));

    // Tracker statistics
    m_ui->labelQueuedTrackerAnnounces->setText(QString::number(ss.queuedTrackerAnnounces));
}
