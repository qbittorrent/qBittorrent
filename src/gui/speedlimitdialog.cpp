/*
 * Bittorrent Client using Qt and libtorrent.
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

#include "speedlimitdialog.h"

#include <algorithm>

#include "base/bittorrent/session.h"
#include "ui_speedlimitdialog.h"
#include "uithememanager.h"
#include "utils.h"

#define SETTINGS_KEY(name) u"SpeedLimitDialog/" name

SpeedLimitDialog::SpeedLimitDialog(QWidget *parent)
    : QDialog {parent}
    , m_ui {new Ui::SpeedLimitDialog}
    , m_storeDialogSize {SETTINGS_KEY(u"Size"_s)}
{
    m_ui->setupUi(this);

    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_ui->labelGlobalSpeedIcon->setPixmap(
            UIThemeManager::instance()->getScaledPixmap(u"slow_off"_s, Utils::Gui::mediumIconSize(this).height()));
    m_ui->labelAltGlobalSpeedIcon->setPixmap(
            UIThemeManager::instance()->getScaledPixmap(u"slow"_s, Utils::Gui::mediumIconSize(this).height()));

    const auto *session = BitTorrent::Session::instance();
    m_ui->spinUploadLimit->setValue(std::max(0, session->globalUploadSpeedLimit() / 1024));
    m_ui->spinDownloadLimit->setValue(std::max(0, session->globalDownloadSpeedLimit() / 1024));
    m_ui->spinAltUploadLimit->setValue(std::max(0, session->altGlobalUploadSpeedLimit() / 1024));
    m_ui->spinAltDownloadLimit->setValue(std::max(0, session->altGlobalDownloadSpeedLimit() / 1024));

    m_initialValues =
    {
        m_ui->spinUploadLimit->value(),
        m_ui->spinDownloadLimit->value(),
        m_ui->spinAltUploadLimit->value(),
        m_ui->spinAltDownloadLimit->value()
    };

    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        resize(dialogSize);
}

SpeedLimitDialog::~SpeedLimitDialog()
{
    m_storeDialogSize = size();
    delete m_ui;
}

void SpeedLimitDialog::accept()
{
    auto *session = BitTorrent::Session::instance();
    const int uploadLimit = m_ui->spinUploadLimit->value();
    if (m_initialValues.uploadSpeedLimit != uploadLimit)
        session->setGlobalUploadSpeedLimit(uploadLimit * 1024);

    const int downloadLimit = m_ui->spinDownloadLimit->value();
    if (m_initialValues.downloadSpeedLimit != downloadLimit)
        session->setGlobalDownloadSpeedLimit(downloadLimit * 1024);

    const int altUploadLimit = m_ui->spinAltUploadLimit->value();
    if (m_initialValues.altUploadSpeedLimit != altUploadLimit)
        session->setAltGlobalUploadSpeedLimit(altUploadLimit * 1024);

    const int altDownloadLimit = m_ui->spinAltDownloadLimit->value();
    if (m_initialValues.altDownloadSpeedLimit != altDownloadLimit)
        session->setAltGlobalDownloadSpeedLimit(altDownloadLimit * 1024);

    QDialog::accept();
}
