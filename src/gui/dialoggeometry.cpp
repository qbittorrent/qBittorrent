/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Art Clark (ArtClark)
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

#include "dialoggeometry.h"

#include <cmath>

#include <QByteArray>
#include <QSize>
#include <QWidget>

#include "base/settingsstorage.h"

using namespace Qt::Literals::StringLiterals;

namespace DialogGeometry
{
    namespace
    {
        // QWidget::saveGeometry()/restoreGeometry() round-trip positions and frame
        // insets losslessly only at the same device pixel ratio. Re-applying a rect
        // saved at a different display scale can offset the dialog by the native
        // frame border, and saving that offset again makes the dialog drift on
        // every open/close. Recording the scale lets us reject stale positions
        // (Qt's built-in check only compares screen widths within a wide ratio
        // window). Values are stored as hundredths to survive INI round-trips.
        int scaleOf(const QWidget *dialog)
        {
            return static_cast<int>(std::round(dialog->devicePixelRatioF() * 100.0));
        }

        QString scaleKey(const QString &geometryKey)
        {
            return geometryKey + u"Ratio"_s;
        }
    }

    RestoreResult restore(QWidget *dialog, const QString &geometryKey, const QString &legacySizeKey)
    {
        const QByteArray geometry = SettingsStorage::instance()->loadValue<QByteArray>(geometryKey);
        const int storedScale = SettingsStorage::instance()->loadValue<int>(scaleKey(geometryKey), -1);

        if (!geometry.isEmpty() && (storedScale == scaleOf(dialog)))
        {
            if (dialog->restoreGeometry(geometry))
                return RestoreResult::Geometry;
        }

        // Fall back to the legacy size-only setting (position is intentionally not
        // restored from a stale scale or older version).
        if (!legacySizeKey.isEmpty())
        {
            const QSize legacySize = SettingsStorage::instance()->loadValue<QSize>(legacySizeKey);
            if (legacySize.isValid())
            {
                dialog->resize(legacySize);
                return RestoreResult::SizeOnly;
            }
        }

        return RestoreResult::None;
    }

    void save(QWidget *dialog, const QString &geometryKey)
    {
        SettingsStorage::instance()->storeValue(geometryKey, dialog->saveGeometry());
        SettingsStorage::instance()->storeValue(scaleKey(geometryKey), scaleOf(dialog));
    }
}
