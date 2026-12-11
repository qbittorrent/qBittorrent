/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  qBittorrent contributors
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

#include "speedlimitvalue.h"

#include "base/utils/misc.h"

void SpeedLimitValue::reset(const int bytesPerSecond)
{
    m_originalValue = bytesPerSecond;
    m_value = bytesPerSecond;
}

int SpeedLimitValue::value() const
{
    return m_value;
}

int SpeedLimitValue::displayValue(const bool useBitSpeedUnits) const
{
    return static_cast<int>(useBitSpeedUnits
            ? Utils::Misc::speedLimitToKiloBits(m_value)
            : Utils::Misc::speedLimitToKibiBytes(m_value));
}

void SpeedLimitValue::setDisplayValue(const int value, const bool useBitSpeedUnits)
{
    const int originalDisplayValue = static_cast<int>(useBitSpeedUnits
            ? Utils::Misc::speedLimitToKiloBits(m_originalValue)
            : Utils::Misc::speedLimitToKibiBytes(m_originalValue));
    if (value == originalDisplayValue)
        m_value = m_originalValue;
    else
        m_value = static_cast<int>(useBitSpeedUnits
                ? Utils::Misc::speedLimitFromKiloBits(value)
                : Utils::Misc::speedLimitFromKibiBytes(value));
}

bool SpeedLimitValue::isModified() const
{
    return (m_value != m_originalValue);
}
