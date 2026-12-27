// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <initializer_list>

class QColor;
class QWidget;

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
    void alignColumn(std::initializer_list<QWidget *> widgets);
    void installOptions(Ui::OptionsDialog *ui);
}
