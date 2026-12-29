/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2024  Vladimir Golovnev <glassez@yandex.ru>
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

#pragma once

#include <optional>
#include <variant>

#include <QWidget>

#include "base/bittorrent/sharelimits.h"

namespace Ui
{
    class TorrentShareLimitsWidget;
}

class TorrentShareLimitsWidget final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TorrentShareLimitsWidget)

public:
    enum class UsedDefaults
    {
        Global,
        Category
    };

    template <typename T>
    struct Adjustment
    {
        T value {};

        friend bool operator==(const Adjustment &lhs, const Adjustment &rhs) = default;
    };

    // Limit is represented by one of the following:
    // - T: value to set the limit to
    // - Adjustment<T>: amount to adjust the existing limit by
    template <typename T>
    using Limit = std::variant<T, Adjustment<T>>;

    explicit TorrentShareLimitsWidget(QWidget *parent = nullptr);
    ~TorrentShareLimitsWidget() override;

    void setRatioLimit(qreal ratioLimit);
    void setSeedingTimeLimit(int seedingTimeLimit);
    void setInactiveSeedingTimeLimit(int inactiveSeedingTimeLimit);
    void setMinSeedCountLimit(int minSeedCountLimit);
    void setShareLimitsMode(BitTorrent::ShareLimitsMode mode);
    void setShareLimitAction(BitTorrent::ShareLimitAction action);

    void setDefaults(UsedDefaults usedDefaults, const BitTorrent::ShareLimits &shareLimits);
    void enableAdjustment();

    std::optional<Limit<qreal>> ratioLimit() const;
    std::optional<Limit<int>> seedingTimeLimit() const;
    std::optional<Limit<int>> inactiveSeedingTimeLimit() const;
    std::optional<Limit<int>> minSeedCountLimit() const;
    std::optional<BitTorrent::ShareLimitsMode> shareLimitsMode() const;
    std::optional<BitTorrent::ShareLimitAction> shareLimitAction() const;

private:
    void onRatioLimitModeChanged(int currentIndex, int previousIndex);
    void onSeedingTimeLimitModeChanged(int currentIndex, int previousIndex);
    void onInactiveSeedingTimeLimitModeChanged(int currentIndex, int previousIndex);
    void onMinSeedCountLimitModeChanged(int currentIndex, int previousIndex);
    void resetDefaultItemsText();

    Ui::TorrentShareLimitsWidget *m_ui = nullptr;

    int m_seedingTimeLimit = 1440;
    int m_inactiveSeedingTimeLimit = 1440;
    int m_minSeedCountLimit = 10;
    qreal m_ratioLimit = 1;

    int m_defaultSeedingTimeLimit = -1;
    int m_defaultInactiveSeedingTimeLimit = -1;
    int m_defaultMinSeedCountLimit = -1;
    qreal m_defaultRatioLimit = -1;
    BitTorrent::ShareLimitsMode m_defaultShareLimitsMode = BitTorrent::ShareLimitsMode::Default;
    BitTorrent::ShareLimitAction m_defaultShareLimitAction = BitTorrent::ShareLimitAction::Default;

    UsedDefaults m_usedDefaults = UsedDefaults::Global;
};
