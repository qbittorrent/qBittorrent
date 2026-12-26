// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

class QTreeView;

namespace DesktopStyle
{
    bool isActive();
    bool isEnabled();
    void setEnabled(bool enabled);
    void apply();
    void installSortHeader(QTreeView *view);
}
