/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  evil-raider <39806024+evil-raider@users.noreply.github.com>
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

#include <memory>

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QEvent;
class QWidget;

class WindowsTaskbar final : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(WindowsTaskbar)

public:
    enum class ProgressState
    {
        NoProgress,
        Indeterminate,
        Normal,
        Paused
    };

    struct ProgressInfo
    {
        ProgressState state = ProgressState::NoProgress;
        quint64 value = 0;

        bool operator==(const ProgressInfo &) const = default;
    };

    explicit WindowsTaskbar(QWidget *window, QObject *parent = nullptr);
    ~WindowsTaskbar() override;

    static ProgressInfo calculateProgress();

private:
    struct NativeState;

    bool eventFilter(QObject *watched, QEvent *event) override;
    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;

    void scheduleUpdate();
    void update();
    void onPreferencesChanged();

    void initializeTaskbarList();
    void releaseTaskbarList();
    void applyProgress();

    std::unique_ptr<NativeState> m_native;
    QPointer<QWidget> m_window;
    QTimer m_updateTimer;

    bool m_comInitialized = false;
    bool m_taskbarButtonCreated = false;
    bool m_enabled = false;

    ProgressInfo m_currentProgress;
    ProgressInfo m_appliedProgress;
    bool m_hasAppliedProgress = false;
};
