/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2011  Christophe Dumez <chris@qbittorrent.org>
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

#include "speedmonitor.h"

namespace
{
    // The interval between samples isn't constant (it depends on the session refresh interval and
    // torrent activity), so the averaging window is limited by time instead of the number of samples
    const std::chrono::seconds AVERAGING_WINDOW {45};
}

void SpeedMonitor::addSample(const SpeedSample &sample)
{
    const auto now = std::chrono::steady_clock::now();
    while (!m_speedSamples.isEmpty() && ((now - m_speedSamples.head().time) > AVERAGING_WINDOW))
        m_sum -= m_speedSamples.dequeue().speed;

    m_speedSamples.enqueue({.speed = sample, .time = now});
    m_sum += sample;
}

SpeedSampleAvg SpeedMonitor::average() const
{
    if (m_speedSamples.isEmpty())
        return {};

    const qreal k = qreal(1.) / m_speedSamples.size();
    return {m_sum.download * k, m_sum.upload * k};
}

void SpeedMonitor::reset()
{
    m_sum = SpeedSample();
    m_speedSamples.clear();
}
