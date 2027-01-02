/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2022  Mike Tzou (Chocobo1)
 * Copyright (C) 2014  Vladimir Golovnev <glassez@yandex.ru>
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

#include "signalhandler.h"

#include <QtSystemDetection>

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdlib>

#ifdef Q_OS_UNIX
#include <signal.h>
#include <unistd.h>
#ifdef Q_OS_MACOS
#include <fcntl.h>
#endif
#elif defined Q_OS_WIN
#include <io.h>
#endif

#include <QCoreApplication>
#include <QMetaObject>
#include <QSysInfo>

#if defined(STACKTRACE) && defined(Q_OS_MACOS)
#include <QDateTime>
#endif

#include "base/version.h"

#ifdef STACKTRACE
#include "base/utils/misc.h"
#include "stacktrace.h"

#ifdef Q_OS_MACOS
#include "base/path.h"
#include "base/profile.h"
#include "base/utils/fs.h"
#endif

#if !defined(DISABLE_GUI) && !defined(Q_OS_MACOS)
#include "gui/stacktracedialog.h"
#endif
#endif //STACKTRACE

using namespace Qt::Literals::StringLiterals;

namespace
{
#ifdef STACKTRACE
    QByteArray abnormalExitMessage;
    std::atomic_flag isHandlingAbnormalExit {};
#ifdef Q_OS_MACOS
    QByteArray crashReportPath;
#endif
#endif

    // sys_signame[] is only defined in BSD
    const char *const sysSigName[] =
    {
#ifdef Q_OS_WIN
        "", "", "SIGINT", "", "SIGILL", "", "SIGABRT_COMPAT", "", "SIGFPE", "",
        "", "SIGSEGV", "", "", "", "SIGTERM", "", "", "", "",
        "", "SIGBREAK", "SIGABRT", "", "", "", "", "", "", "",
        "", ""
#else
        "", "SIGHUP", "SIGINT", "SIGQUIT", "SIGILL", "SIGTRAP", "SIGABRT", "SIGBUS", "SIGFPE", "SIGKILL",
        "SIGUSR1", "SIGSEGV", "SIGUSR2", "SIGPIPE", "SIGALRM", "SIGTERM", "SIGSTKFLT", "SIGCHLD", "SIGCONT", "SIGSTOP",
        "SIGTSTP", "SIGTTIN", "SIGTTOU", "SIGURG", "SIGXCPU", "SIGXFSZ", "SIGVTALRM", "SIGPROF", "SIGWINCH", "SIGIO",
        "SIGPWR", "SIGUNUSED"
#endif
    };

#ifdef Q_OS_UNIX
    bool safeWrite(const int fd, const char *str)
    {
        if ((fd < 0) || !str)
            return false;

        size_t remaining = strlen(str);
        const char *ptr = str;
        while (remaining > 0)
        {
            const ssize_t written = write(fd, ptr, remaining);
            if (written <= 0)
                return false;
            ptr += written;
            remaining -= static_cast<size_t>(written);
        }
        return true;
    }
#endif

    void safePrint(const char *str)
    {
#ifdef Q_OS_WIN
        const size_t strLen = strlen(str);
        if (_write(_fileno(stderr), str, static_cast<unsigned int>(strLen)) < static_cast<int>(strLen))
            std::ignore = _write(_fileno(stdout), str, static_cast<unsigned int>(strLen));
#else
        if (!safeWrite(STDERR_FILENO, str))
            std::ignore = safeWrite(STDOUT_FILENO, str);
#endif
    }

    void normalExitHandler(const int signum)
    {
        const char *msgs[] = {"Catching signal: ", sysSigName[signum], "\nExiting cleanly\n"};
        std::ranges::for_each(msgs, safePrint);
        signal(signum, SIG_DFL);
        QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(); }, Qt::QueuedConnection);  // unsafe, but exit anyway
    }

#ifdef STACKTRACE
    [[noreturn]] void terminateWithDefaultSignal(const int signum)
    {
        signal(signum, SIG_DFL);
#ifdef Q_OS_UNIX
        // Unblock signum so raise() delivers the fatal signal immediately
        // instead of leaving it pending while executing inside the handler.
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, signum);
        pthread_sigmask(SIG_UNBLOCK, &set, nullptr);
#endif
        raise(signum);
#ifdef Q_OS_UNIX
        _exit(128 + signum);
#else
        std::_Exit(128 + signum);
#endif
    }

    void abnormalExitHandler(const int signum)
    {
        signal(SIGABRT, SIG_DFL);
        signal(SIGSEGV, SIG_DFL);

        if (isHandlingAbnormalExit.test_and_set(std::memory_order_acq_rel))
            terminateWithDefaultSignal(signum);

#ifdef Q_OS_MACOS
        const int crashFd = !crashReportPath.isEmpty()
            ? open(crashReportPath.constData(), (O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC), 0600)
            : -1;
        if (crashFd >= 0)
        {
            const char *pathMsgs[] = {"\nCrash report written to: ", crashReportPath.constData(), "\n"};
            std::ranges::for_each(pathMsgs, safePrint);
        }
#endif

        const char *sigName = sysSigName[signum];
        // Write the pre-allocated header before calling getStacktrace(), which
        // may allocate memory and deadlock if the crash held an allocator lock.
        const char *headerMsgs[] = {abnormalExitMessage.constData(), sigName, "\n```\n"};
        std::ranges::for_each(headerMsgs, safePrint);
#ifdef Q_OS_MACOS
        if (crashFd >= 0)
            std::ranges::for_each(headerMsgs, [crashFd](const char *str) { safeWrite(crashFd, str); });
#endif

        const std::string stacktrace = getStacktrace();
        const char *bodyMsgs[] = {stacktrace.c_str(), "```\n\n"};
        std::ranges::for_each(bodyMsgs, safePrint);
#ifdef Q_OS_MACOS
        if (crashFd >= 0)
        {
            std::ranges::for_each(bodyMsgs, [crashFd](const char *str) { safeWrite(crashFd, str); });
            close(crashFd);
        }
#endif

        // Skip the in-signal modal dialog on macOS because running a nested
        // Cocoa/AppKit event loop inside a POSIX signal handler can re-trigger
        // accessibility IPC or fault handlers and hang the process.
#if !defined(DISABLE_GUI) && !defined(Q_OS_MACOS)
        StacktraceDialog dlg;  // unsafe
        dlg.setText(QString::fromLatin1(sigName), QString::fromStdString(stacktrace));
        dlg.exec();
#endif

        terminateWithDefaultSignal(signum);
    }
#endif // STACKTRACE
}

void registerSignalHandlers()
{
    signal(SIGINT, normalExitHandler);
    signal(SIGTERM, normalExitHandler);

#ifdef STACKTRACE
    // initialize resources beforehand
    const QString crashMessage = QCoreApplication::translate("signalHandler", "qBittorrent has crashed");
    const QString fileReportMessage = QCoreApplication::translate("signalHandler", "Please file a bug report at %1 and provide the following information:")
        .arg(u"https://bug.qbittorrent.org"_s);
    abnormalExitMessage = QStringLiteral(
        "\n\n*************************************************************\n"
        "%1\n"
        "%2\n\n"
        "qBittorrent version: " QBT_VERSION " %3\n"
        "Libtorrent version: %4\n"
        "Qt version: %5\n"
        "Boost version: %6\n"
        "OpenSSL version: %7\n"
        "zlib version: %8\n"
        "OS version: %9\n\n"
        "Caught signal: ").arg(
                crashMessage
                , fileReportMessage
                , QSysInfo::buildCpuArchitecture()
                , Utils::Misc::libtorrentVersionString()
                , Utils::Misc::qtVersionString()
                , Utils::Misc::boostVersionString()
                , Utils::Misc::opensslVersionString()
                , Utils::Misc::zlibVersionString()
                , Utils::Misc::osName())
            .toUtf8();

#ifdef Q_OS_MACOS
    if (Profile::instance())
    {
        const Path logsDir = specialFolderLocation(SpecialFolder::Data) / Path(u"logs"_s);
        if (Utils::Fs::mkpath(logsDir))
        {
            const QString fileName = u"crash_started_%1_%2.log"_s.arg(
                QDateTime::currentDateTimeUtc().toString(u"yyyyMMdd_HHmmss"_s),
                QString::number(QCoreApplication::applicationPid()));
            crashReportPath = (logsDir / Path(fileName)).data().toUtf8();
        }
    }
#endif

    signal(SIGABRT, abnormalExitHandler);
    signal(SIGSEGV, abnormalExitHandler);
#endif
}
