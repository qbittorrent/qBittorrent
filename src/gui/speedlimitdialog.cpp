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

#include <QStyle>

#include "base/bittorrent/session.h"
#include "base/preferences.h"
#include "base/utils/misc.h"
#include "ui_speedlimitdialog.h"
#include "uithememanager.h"
#include "utils.h"

#define SETTINGS_KEY(name) u"SpeedLimitDialog/" name

namespace
{
    void updateSliderValue(QSlider *slider, const int value)
    {
        if (value > slider->maximum())
            slider->setMaximum(value);
        slider->setValue(value);
    }
}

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

    const bool useBitSpeedUnits = Preferences::instance()->useBitSpeedUnits();
    const QString speedSuffix = useBitSpeedUnits ? u" kbit/s"_s : u" KiB/s"_s;
    m_ui->spinUploadLimit->setSuffix(speedSuffix);
    m_ui->spinDownloadLimit->setSuffix(speedSuffix);
    m_ui->spinAltUploadLimit->setSuffix(speedSuffix);
    m_ui->spinAltDownloadLimit->setSuffix(speedSuffix);
    if (useBitSpeedUnits)
    {
        m_ui->spinUploadLimit->setMaximum(16384000);
        m_ui->spinDownloadLimit->setMaximum(16384000);
        m_ui->spinAltUploadLimit->setMaximum(16384000);
        m_ui->spinAltDownloadLimit->setMaximum(16384000);
    }

    const auto initSlider = [](QSlider *slider, const int value, const int maximum) -> void
    {
        slider->setMaximum(maximum);
        slider->setValue(value);
    };
    const auto *session = BitTorrent::Session::instance();
    const auto speedToUi = [useBitSpeedUnits](const int bytesPerSecond) -> int
    {
        return useBitSpeedUnits
                ? Utils::Misc::speedLimitToKiloBits(bytesPerSecond)
                : Utils::Misc::speedLimitToKibiBytes(bytesPerSecond);
    };
    const int uploadVal = std::max(0, speedToUi(session->globalUploadSpeedLimit()));
    const int downloadVal = std::max(0, speedToUi(session->globalDownloadSpeedLimit()));
    const int maxUpload = std::max(10000, speedToUi(session->globalUploadSpeedLimit()));
    const int maxDownload = std::max(10000, speedToUi(session->globalDownloadSpeedLimit()));
    initSlider(m_ui->sliderUploadLimit, uploadVal, maxUpload);
    initSlider(m_ui->sliderDownloadLimit, downloadVal, maxDownload);

    const int altUploadVal = std::max(0, speedToUi(session->altGlobalUploadSpeedLimit()));
    const int altDownloadVal = std::max(0, speedToUi(session->altGlobalDownloadSpeedLimit()));
    const int altMaxUpload = std::max(10000, speedToUi(session->altGlobalUploadSpeedLimit()));
    const int altMaxDownload = std::max(10000, speedToUi(session->altGlobalDownloadSpeedLimit()));
    initSlider(m_ui->sliderAltUploadLimit, altUploadVal, altMaxUpload);
    initSlider(m_ui->sliderAltDownloadLimit, altDownloadVal, altMaxDownload);

    m_ui->spinUploadLimit->setValue(uploadVal);
    m_ui->spinDownloadLimit->setValue(downloadVal);
    m_ui->spinAltUploadLimit->setValue(altUploadVal);
    m_ui->spinAltDownloadLimit->setValue(altDownloadVal);

    m_initialValues =
    {
        m_ui->spinUploadLimit->value(),
        m_ui->spinDownloadLimit->value(),
        m_ui->spinAltUploadLimit->value(),
        m_ui->spinAltDownloadLimit->value()
    };

    // Sync up/down speed limit sliders with their corresponding spinboxes
    connect(m_ui->sliderUploadLimit, &QSlider::valueChanged, m_ui->spinUploadLimit, &QSpinBox::setValue);
    connect(m_ui->sliderDownloadLimit, &QSlider::valueChanged, m_ui->spinDownloadLimit, &QSpinBox::setValue);
    connect(m_ui->spinUploadLimit, &QSpinBox::valueChanged, this, [this](const int value) { updateSliderValue(m_ui->sliderUploadLimit, value); });
    connect(m_ui->spinDownloadLimit, &QSpinBox::valueChanged, this, [this](const int value) { updateSliderValue(m_ui->sliderDownloadLimit, value); });
    connect(m_ui->sliderAltUploadLimit, &QSlider::valueChanged, m_ui->spinAltUploadLimit, &QSpinBox::setValue);
    connect(m_ui->sliderAltDownloadLimit, &QSlider::valueChanged, m_ui->spinAltDownloadLimit, &QSpinBox::setValue);
    connect(m_ui->spinAltUploadLimit, &QSpinBox::valueChanged, this, [this](const int value) { updateSliderValue(m_ui->sliderAltUploadLimit, value); });
    connect(m_ui->spinAltDownloadLimit, &QSpinBox::valueChanged, this, [this](const int value) { updateSliderValue(m_ui->sliderAltDownloadLimit, value); });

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
    const bool useBitSpeedUnits = Preferences::instance()->useBitSpeedUnits();
    const auto speedFromUi = [useBitSpeedUnits](const int value) -> int
    {
        return useBitSpeedUnits
                ? static_cast<int>(Utils::Misc::speedLimitFromKiloBits(value))
                : static_cast<int>(Utils::Misc::speedLimitFromKibiBytes(value));
    };
    const int uploadLimit = speedFromUi(m_ui->spinUploadLimit->value());
    if (m_initialValues.uploadSpeedLimit != m_ui->spinUploadLimit->value())
        session->setGlobalUploadSpeedLimit(uploadLimit);

    const int downloadLimit = speedFromUi(m_ui->spinDownloadLimit->value());
    if (m_initialValues.downloadSpeedLimit != m_ui->spinDownloadLimit->value())
        session->setGlobalDownloadSpeedLimit(downloadLimit);

    const int altUploadLimit = speedFromUi(m_ui->spinAltUploadLimit->value());
    if (m_initialValues.altUploadSpeedLimit != m_ui->spinAltUploadLimit->value())
        session->setAltGlobalUploadSpeedLimit(altUploadLimit);

    const int altDownloadLimit = speedFromUi(m_ui->spinAltDownloadLimit->value());
    if (m_initialValues.altDownloadSpeedLimit != m_ui->spinAltDownloadLimit->value())
        session->setAltGlobalDownloadSpeedLimit(altDownloadLimit);

    QDialog::accept();
}
