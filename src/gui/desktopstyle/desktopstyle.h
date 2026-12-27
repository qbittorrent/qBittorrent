// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

class QColor;

namespace Ui
{
    class OptionsDialog;
}

namespace DesktopStyle
{
    QColor accent();
    bool isActive();
    bool isEnabled();
    void setEnabled(bool enabled);
    void apply();
    void installOptions(Ui::OptionsDialog *ui);
}
