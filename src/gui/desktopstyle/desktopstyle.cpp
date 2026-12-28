// SPDX-License-Identifier: GPL-2.0-or-later
#include "desktopstyle.h"

#include <algorithm>

#include <QApplication>
#include <QColor>
#include <QFile>
#include <QFont>
#include <QFontInfo>
#include <QPalette>
#include <QWidget>

#include "base/settingsstorage.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    const QString MATERIAL_KEY = u"Appearance/MaterialStyle"_s;
    bool active = false;
    QColor accentColor;
}

QColor DesktopStyle::accent()
{
    return accentColor;
}

bool DesktopStyle::isActive()
{
    return active;
}

bool DesktopStyle::isEnabled()
{
#ifdef QBT_QUICK_MATERIAL
    return SettingsStorage::instance()->loadValue<bool>(MATERIAL_KEY, false);
#else
    return false;
#endif
}

void DesktopStyle::setEnabled(const bool enabled)
{
    SettingsStorage::instance()->storeValue(MATERIAL_KEY, enabled);
}

// Rows in separate layouts still need a common column boundary. Use the
// translated controls' preferred sizes, including the current style and font.
void DesktopStyle::alignColumn(const std::initializer_list<QWidget *> widgets)
{
    int width = 0;
    for (QWidget *widget : widgets)
    {
        widget->ensurePolished();
        width = std::max(width, widget->sizeHint().width());
    }
    for (QWidget *widget : widgets)
        widget->setMinimumWidth(width);
}

void DesktopStyle::apply()
{
    QFile sheet(u":/desktopstyle/widgets.qss"_s);
    if (!sheet.open(QIODevice::ReadOnly))
        return;

    active = true;
    QString rules = QString::fromUtf8(sheet.readAll());

    const QFont font = qApp->font();
    const QString sectionSize = (font.pixelSize() > 0)
        ? u"%1px"_s.arg(qRound(font.pixelSize() * 1.15))
        : u"%1pt"_s.arg(QFontInfo(font).pointSizeF() * 1.15);
    const QPalette palette = qApp->palette();
    const QColor base = palette.base().color();
    const QColor text = palette.text().color();
    const bool dark = qGray(base.rgb()) < qGray(text.rgb());
    const auto shade = [&base, &text](const int percent)
    {
        const auto blend = [percent](const int from, const int to)
        {
            return from + qRound((to - from) * percent / 100.0);
        };
        return QColor(blend(base.red(), text.red())
                , blend(base.green(), text.green())
                , blend(base.blue(), text.blue())).name();
    };

    // Keep selections and focus indicators consistent with the Material controls.
    accentColor = dark ? QColor(157, 202, 255) : QColor(19, 95, 169);
    qApp->setStyleSheet(rules
        .replace(u"@sectionFontSize@"_s, sectionSize)
        .replace(u"@inkSuffix@"_s, dark ? QString() : u"-inverse"_s)
        .replace(u"@accent@"_s, accentColor.name())
        .replace(u"@selection@"_s, dark ? u"#1c4268"_s : u"#dcecff"_s)
        .replace(u"@divider@"_s, shade(14))
        .replace(u"@hover@"_s, shade(7))
        .replace(u"@chrome@"_s, shade(4))
        .replace(u"@alternate@"_s, shade(2)));
}
