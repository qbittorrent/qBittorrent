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

#include "speedlimitwidget.h"

#include <algorithm>
#include <cmath>

#include <QAccessible>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>

#include "base/unicodestrings.h"

namespace
{
    using namespace Qt::StringLiterals;

    constexpr int KIB_PER_MIB = 1024;
    constexpr int MAX_LIMIT = 2000000;
    constexpr int INITIAL_SCALE = 10 * KIB_PER_MIB;
    constexpr int LOW_STEP = 10;
    constexpr int STEPS_PER_MIB = 10;
    constexpr int LAST_LOW_SPEED = ((KIB_PER_MIB - 1) / LOW_STEP) * LOW_STEP;
    constexpr int FIRST_MIB_POSITION = (LAST_LOW_SPEED / LOW_STEP) + 1;

    int speedForPosition(const int position)
    {
        if (position < FIRST_MIB_POSITION)
            return position * LOW_STEP;

        const int tenths = STEPS_PER_MIB + position - FIRST_MIB_POSITION;
        return ((tenths * KIB_PER_MIB) + (STEPS_PER_MIB / 2)) / STEPS_PER_MIB;
    }

    int positionForSpeed(const int speed)
    {
        if (speed < ((LAST_LOW_SPEED + KIB_PER_MIB) / 2))
            return std::min(FIRST_MIB_POSITION - 1, (speed + (LOW_STEP / 2)) / LOW_STEP);

        const int tenths = ((speed * STEPS_PER_MIB) + (KIB_PER_MIB / 2)) / KIB_PER_MIB;
        return FIRST_MIB_POSITION + tenths - STEPS_PER_MIB;
    }

    QString speedText(const int speed, QLocale locale)
    {
        locale.setNumberOptions(locale.numberOptions() | QLocale::OmitGroupSeparator);
        if (speed < KIB_PER_MIB)
            return u"%1 KiB/s"_s.arg(locale.toString(speed));

        const double mib = static_cast<double>(speed) / KIB_PER_MIB;
        const double rounded = std::round(mib * STEPS_PER_MIB) / STEPS_PER_MIB;
        return u"%1 MiB/s"_s.arg(locale.toString(rounded, 'f', (rounded == std::floor(rounded)) ? 0 : 1));
    }

    class SpeedLimitSpinBox final : public QSpinBox
    {
    public:
        explicit SpeedLimitSpinBox(SpeedLimitWidget *parent)
            : QSpinBox {parent}
        {
            setRange(0, MAX_LIMIT);
            setSpecialValueText(C_INFINITY);
            setKeyboardTracking(false);
            setToolTip(SpeedLimitWidget::tr("Enter a speed in KiB/s or MiB/s. Without a unit, KiB/s is used."));
            connect(lineEdit(), &QLineEdit::textEdited, parent, &SpeedLimitWidget::edited);
        }

        void stepBy(const int steps) override
        {
            constexpr int positionOffset = KIB_PER_MIB - FIRST_MIB_POSITION;
            const int speed = value();
            const int position = (speed < KIB_PER_MIB) ? speed : positionForSpeed(speed) + positionOffset;
            const int maximumPosition = positionForSpeed(maximum()) + positionOffset;
            const int nextPosition = static_cast<int>(std::clamp<qint64>(static_cast<qint64>(position) + steps, 0, maximumPosition));
            if (nextPosition != position)
                setValue((nextPosition < KIB_PER_MIB) ? nextPosition : speedForPosition(nextPosition - positionOffset));
        }

    protected:
        QString textFromValue(const int value) const override
        {
            return speedText(value, locale());
        }

        int valueFromText(const QString &text) const override
        {
            int speed = value();
            parse(text, speed);
            return speed;
        }

        QValidator::State validate(QString &text, int &) const override
        {
            int speed = value();
            return parse(text, speed);
        }

    private:
        QValidator::State parse(const QString &text, int &speed) const
        {
            const QStringView input = QStringView {text}.trimmed();
            if (input == textFromValue(value()))
            {
                // Committing rounded display text must preserve the exact stored limit.
                speed = value();
                return QValidator::Acceptable;
            }

            qsizetype unitStart = 0;
            while ((unitStart < input.size()) && !input[unitStart].isLetter())
                ++unitStart;

            const QStringView number = input.first(unitStart).trimmed();
            const QStringView unit = input.sliced(unitStart);
            const bool isMiB = (unit.compare(u"MiB/s", Qt::CaseInsensitive) == 0);
            if (!unit.isEmpty() && !isMiB && (unit.compare(u"KiB/s", Qt::CaseInsensitive) != 0))
            {
                if (QStringView {u"KiB/s"}.startsWith(unit, Qt::CaseInsensitive)
                        || QStringView {u"MiB/s"}.startsWith(unit, Qt::CaseInsensitive))
                    return QValidator::Intermediate;

                return QValidator::Invalid;
            }

            if (number.isEmpty() || (number == locale().decimalPoint()))
                return QValidator::Intermediate;

            bool ok = false;
            const double kib = locale().toDouble(number, &ok) * (isMiB ? KIB_PER_MIB : 1);
            if (!ok || !std::isfinite(kib) || (kib < 0))
                return QValidator::Invalid;
            if (kib > MAX_LIMIT)
                return QValidator::Intermediate;

            speed = (kib == 0) ? 0 : std::max(1, static_cast<int>(std::round(kib)));
            return QValidator::Acceptable;
        }
    };
}

SpeedLimitWidget::SpeedLimitWidget(QWidget *parent)
    : QWidget {parent}
    , m_slider {new QSlider {Qt::Horizontal, this}}
    , m_scaleLabel {new QLabel {this}}
    , m_spinBox {new SpeedLimitSpinBox {this}}
{
    auto *layout = new QHBoxLayout {this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_slider, 1);
    layout->addWidget(m_scaleLabel);
    layout->addWidget(m_spinBox);
    setFocusProxy(m_spinBox);

    m_scaleLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_scaleLabel->setMinimumWidth(m_scaleLabel->fontMetrics().horizontalAdvance(speedText(MAX_LIMIT, locale())));

    connect(m_slider, &QSlider::valueChanged, this, [this](const int position)
    {
        // Keep the range and the handle stable while the slider supplies the value.
        const QSignalBlocker blocker {m_slider};
        m_spinBox->setValue(speedForPosition(position));
    });
    connect(m_slider, &QSlider::sliderReleased, this, [this]
    {
        if (m_slider->sliderPosition() == m_slider->maximum())
            syncSlider(m_spinBox->value());
    });
    connect(m_spinBox, &QSpinBox::valueChanged, this, [this](const int value)
    {
        if ((value >= 0) && (m_spinBox->minimum() < 0))
        {
            m_spinBox->setMinimum(0);
            m_spinBox->setSpecialValueText(C_INFINITY);
        }

        if (!m_slider->signalsBlocked())
            syncSlider(value);
        emit edited();
    });

    syncSlider(0);
}

int SpeedLimitWidget::value()
{
    m_spinBox->interpretText();
    return m_spinBox->value();
}

bool SpeedLimitWidget::event(QEvent *event)
{
    switch (event->type())
    {
    case QEvent::Polish:
    case QEvent::Show:
    {
        const QAccessibleInterface *accessibleInterface = QAccessible::queryAccessibleInterface(this);
        const QString name = accessibleInterface ? accessibleInterface->text(QAccessible::Name) : accessibleName();
        m_slider->setAccessibleName(name);
        m_spinBox->setAccessibleName(name);
        break;
    }
    default:
        break;
    }

    return QWidget::event(event);
}

void SpeedLimitWidget::setValue(const int value)
{
    m_spinBox->setValue(value);
}

void SpeedLimitWidget::setMixedValue()
{
    m_spinBox->setMinimum(-1);
    m_spinBox->setSpecialValueText(C_INEQUALITY);
    m_spinBox->setValue(-1);
}

void SpeedLimitWidget::syncSlider(const int value)
{
    int maximum = INITIAL_SCALE;
    while ((value >= maximum) && (maximum < MAX_LIMIT))
        maximum = std::min(2 * maximum, MAX_LIMIT);

    const QSignalBlocker blocker {m_slider};
    m_slider->setRange(0, positionForSpeed(maximum));
    m_slider->setValue(positionForSpeed((value < 0) ? (maximum / 2) : value));
    m_scaleLabel->setText(speedText(maximum, locale()));
}
