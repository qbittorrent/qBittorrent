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

#include "windowstaskbar.h"

#include <algorithm>
#include <limits>

#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>

#include <QCoreApplication>
#include <QEvent>
#include <QWidget>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/preferences.h"

namespace
{
    constexpr quint64 PROGRESS_MAX = 1000;

    quint64 scaleProgress(const quint64 completed, const quint64 total)
    {
        if (total == 0)
            return 0;

        if (completed >= total)
            return PROGRESS_MAX;

        const double ratio = std::clamp(static_cast<double>(completed) / static_cast<double>(total), 0.0, 1.0);
        return std::min(static_cast<quint64>(ratio * PROGRESS_MAX), PROGRESS_MAX);
    }
}

struct WindowsTaskbar::NativeState
{
    ITaskbarList3 *taskbarList = nullptr;
    UINT taskbarButtonCreatedMsg = 0;
    HWND filteredHwnd = nullptr;

    HWND windowHandle(const QWidget *window) const
    {
        if (!window)
            return nullptr;

        return reinterpret_cast<HWND>(window->internalWinId());
    }

    void allowTaskbarButtonMessage(const HWND hwnd)
    {
        if (!hwnd || (taskbarButtonCreatedMsg == 0) || (hwnd == filteredHwnd))
            return;

        ::ChangeWindowMessageFilterEx(hwnd, taskbarButtonCreatedMsg, MSGFLT_ALLOW, nullptr);
        filteredHwnd = hwnd;
    }
};

WindowsTaskbar::WindowsTaskbar(QWidget *window, QObject *parent)
    : QObject(parent)
    , m_native {std::make_unique<NativeState>()}
    , m_window {window}
{
    Q_ASSERT(m_window);
    if (!m_window)
        return;

    if (const auto *pref = Preferences::instance())
    {
        m_enabled = pref->isTaskbarProgressEnabled();
        connect(pref, &Preferences::changed, this, &WindowsTaskbar::onPreferencesChanged);
    }

    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(0);
    connect(&m_updateTimer, &QTimer::timeout, this, &WindowsTaskbar::update);

    m_native->taskbarButtonCreatedMsg = ::RegisterWindowMessageW(L"TaskbarButtonCreated");
    if (const HWND hwnd = m_native->windowHandle(m_window))
    {
        m_native->allowTaskbarButtonMessage(hwnd);
        if (m_window->isVisible())
            m_taskbarButtonCreated = true;
    }

    if (QCoreApplication *app = QCoreApplication::instance())
        app->installNativeEventFilter(this);

    m_window->installEventFilter(this);

    if (const auto *btSession = BitTorrent::Session::instance())
    {
        connect(btSession, &BitTorrent::Session::statsUpdated, this, &WindowsTaskbar::scheduleUpdate);
        connect(btSession, &BitTorrent::Session::torrentsUpdated, this, &WindowsTaskbar::scheduleUpdate);
        connect(btSession, &BitTorrent::Session::torrentsLoaded, this, &WindowsTaskbar::scheduleUpdate);
        connect(btSession, &BitTorrent::Session::torrentAdded, this, &WindowsTaskbar::scheduleUpdate);
        connect(btSession, &BitTorrent::Session::torrentAboutToBeRemoved, this, &WindowsTaskbar::scheduleUpdate);
        connect(btSession, &BitTorrent::Session::torrentFinished, this, &WindowsTaskbar::scheduleUpdate);
        connect(btSession, &BitTorrent::Session::torrentStarted, this, &WindowsTaskbar::scheduleUpdate);
        connect(btSession, &BitTorrent::Session::torrentStopped, this, &WindowsTaskbar::scheduleUpdate);
        connect(btSession, &BitTorrent::Session::paused, this, &WindowsTaskbar::scheduleUpdate);
        connect(btSession, &BitTorrent::Session::resumed, this, &WindowsTaskbar::scheduleUpdate);
    }

    if (m_enabled)
        scheduleUpdate();
}

WindowsTaskbar::~WindowsTaskbar()
{
    m_updateTimer.stop();

    if (m_window)
        m_window->removeEventFilter(this);

    if (QCoreApplication *app = QCoreApplication::instance())
        app->removeNativeEventFilter(this);

    m_currentProgress = {};
    applyProgress();

    releaseTaskbarList();

    if (m_comInitialized)
    {
        ::CoUninitialize();
        m_comInitialized = false;
    }
}

WindowsTaskbar::ProgressInfo WindowsTaskbar::calculateProgress()
{
    const auto *btSession = BitTorrent::Session::instance();
    if (!btSession)
        return {};

    bool hasDownloading = false;
    quint64 totalWanted = 0;
    quint64 totalCompleted = 0;

    const QList<BitTorrent::Torrent *> torrents = btSession->torrents();
    for (const BitTorrent::Torrent *torrent : torrents)
    {
        if (!torrent || torrent->isStopped() || !torrent->isDownloading())
            continue;

        hasDownloading = true;

        if (!torrent->hasMetadata())
            continue;

        const qlonglong wantedSize = torrent->wantedSize();
        if (wantedSize <= 0)
            continue;

        const auto wanted = static_cast<quint64>(wantedSize);
        const auto completed = static_cast<quint64>(std::clamp<qlonglong>(torrent->completedSize(), 0, wantedSize));

        constexpr quint64 maxU64 = std::numeric_limits<quint64>::max();
        totalWanted = (wanted > (maxU64 - totalWanted)) ? maxU64 : (totalWanted + wanted);
        totalCompleted = (completed > (maxU64 - totalCompleted)) ? maxU64 : (totalCompleted + completed);
    }

    if (!hasDownloading)
        return {};

    if (btSession->isPaused())
    {
        if (totalWanted == 0)
            return {};

        return {ProgressState::Paused, scaleProgress(totalCompleted, totalWanted)};
    }

    if (totalWanted == 0)
        return {ProgressState::Indeterminate, 0};

    return {ProgressState::Normal, scaleProgress(totalCompleted, totalWanted)};
}

bool WindowsTaskbar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window)
    {
        switch (event->type())
        {
        case QEvent::Show:
            if (const HWND hwnd = m_native->windowHandle(m_window))
                m_native->allowTaskbarButtonMessage(hwnd);
            m_hasAppliedProgress = false;
            if (m_enabled)
                scheduleUpdate();
            break;
        case QEvent::Hide:
            m_hasAppliedProgress = false;
            break;
        case QEvent::WinIdChange:
            m_taskbarButtonCreated = false;
            m_hasAppliedProgress = false;
            m_native->filteredHwnd = nullptr;
            if (const HWND hwnd = m_native->windowHandle(m_window))
                m_native->allowTaskbarButtonMessage(hwnd);
            break;
        case QEvent::Destroy:
            releaseTaskbarList();
            m_taskbarButtonCreated = false;
            m_hasAppliedProgress = false;
            m_native->filteredHwnd = nullptr;
            break;
        default:
            break;
        }
    }

    return QObject::eventFilter(watched, event);
}

bool WindowsTaskbar::nativeEventFilter(const QByteArray &eventType, void *message, [[maybe_unused]] qintptr *result)
{
    if ((m_native->taskbarButtonCreatedMsg == 0) || (eventType != "windows_generic_MSG"))
        return false;

    const auto *msg = static_cast<const MSG *>(message);
    const HWND hwnd = m_native->windowHandle(m_window);
    if (!msg || !hwnd || (msg->hwnd != hwnd) || (msg->message != m_native->taskbarButtonCreatedMsg))
        return false;

    m_taskbarButtonCreated = true;
    m_hasAppliedProgress = false;
    if (m_enabled)
    {
        if (!m_native->taskbarList)
            initializeTaskbarList();
        applyProgress();
    }

    return false;
}

void WindowsTaskbar::scheduleUpdate()
{
    if (!m_enabled || m_updateTimer.isActive())
        return;

    m_updateTimer.start();
}

void WindowsTaskbar::update()
{
    if (!m_enabled)
        return;

    if (m_taskbarButtonCreated && !m_native->taskbarList)
        initializeTaskbarList();

    m_currentProgress = calculateProgress();
    applyProgress();
}

void WindowsTaskbar::onPreferencesChanged()
{
    const auto *pref = Preferences::instance();
    if (!pref)
        return;

    const bool enabled = pref->isTaskbarProgressEnabled();
    if (enabled == m_enabled)
        return;

    m_enabled = enabled;
    if (m_enabled)
    {
        scheduleUpdate();
    }
    else
    {
        m_updateTimer.stop();
        m_currentProgress = {};
        applyProgress();
        releaseTaskbarList();
    }
}

void WindowsTaskbar::initializeTaskbarList()
{
    if (m_native->taskbarList)
        return;

    if (!m_comInitialized)
    {
        const HRESULT comHr = ::CoInitializeEx(nullptr, (COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
        if (SUCCEEDED(comHr))
        {
            m_comInitialized = true;
        }
        else if (comHr != RPC_E_CHANGED_MODE)
        {
            return;
        }
    }

    ITaskbarList3 *taskbarList = nullptr;
    const HRESULT createHr = ::CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&taskbarList));
    if (FAILED(createHr) || !taskbarList)
        return;

    if (FAILED(taskbarList->HrInit()))
    {
        taskbarList->Release();
        return;
    }

    m_native->taskbarList = taskbarList;
}

void WindowsTaskbar::releaseTaskbarList()
{
    if (!m_native->taskbarList)
        return;

    m_native->taskbarList->Release();
    m_native->taskbarList = nullptr;
}

void WindowsTaskbar::applyProgress()
{
    if (!m_taskbarButtonCreated || !m_native->taskbarList)
        return;

    const HWND hwnd = m_native->windowHandle(m_window);
    if (!hwnd)
        return;

    if (m_hasAppliedProgress && (m_appliedProgress == m_currentProgress))
        return;

    HRESULT hr = S_OK;
    switch (m_currentProgress.state)
    {
    case ProgressState::NoProgress:
        hr = m_native->taskbarList->SetProgressState(hwnd, TBPF_NOPROGRESS);
        break;
    case ProgressState::Indeterminate:
        hr = m_native->taskbarList->SetProgressState(hwnd, TBPF_INDETERMINATE);
        break;
    case ProgressState::Normal:
        hr = m_native->taskbarList->SetProgressValue(hwnd, m_currentProgress.value, PROGRESS_MAX);
        if (SUCCEEDED(hr))
            hr = m_native->taskbarList->SetProgressState(hwnd, TBPF_NORMAL);
        break;
    case ProgressState::Paused:
        hr = m_native->taskbarList->SetProgressValue(hwnd, m_currentProgress.value, PROGRESS_MAX);
        if (SUCCEEDED(hr))
            hr = m_native->taskbarList->SetProgressState(hwnd, TBPF_PAUSED);
        break;
    }

    if (SUCCEEDED(hr))
    {
        m_appliedProgress = m_currentProgress;
        m_hasAppliedProgress = true;
    }
}
