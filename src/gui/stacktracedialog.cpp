/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015 The qBittorrent project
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
 *
 */

#include "stacktracedialog.h"

#include <QString>
#include <QStringView>
#include <QSysInfo>

#include "base/utils/misc.h"
#include "base/version.h"
#include "ui_stacktracedialog.h"

using namespace Qt::Literals::StringLiterals;

StacktraceDialog::StacktraceDialog(QWidget *parent)
    : QDialog(parent)
    , m_ui(new Ui::StacktraceDialog)
{
    m_ui->setupUi(this);

    const QString crashMessage = tr("qBittorrent has crashed");
    const QString fileReportMessage = tr("Please file a bug report at %1 and provide the following information:")
        .arg(u"<a href=\"https://bugs.qbittorrent.org\">https://bugs.qbittorrent.org</a>"_s);
    const QString body = QStringLiteral(
        "<p align=center><font size=7 color=red><b>%1</b></font></p>"
        "<p><font size=4>%2</font></p><br/>"
        "<hr>"
        "<p align=center><font size=4>"
        "qBittorrent version: " QBT_VERSION " %3<br/>"
        "Libtorrent version: %4<br/>"
        "Qt version: %5<br/>"
        "Boost version: %6<br/>"
        "OpenSSL version: %7<br/>"
        "zlib version: %8<br/>"
        "OS version: %9"
        "</font></p>").arg(
            crashMessage
            , fileReportMessage
            , QSysInfo::buildCpuArchitecture()
            , Utils::Misc::libtorrentVersionString()
            , Utils::Misc::qtVersionString()
            , Utils::Misc::boostVersionString()
            , Utils::Misc::opensslVersionString()
            , Utils::Misc::zlibVersionString()
            , Utils::Misc::osName());
    m_ui->errorText->setHtml(body);
}

StacktraceDialog::~StacktraceDialog()
{
    delete m_ui;
}

void StacktraceDialog::appendInfo(const QStringView signalName, const QStringView stacktrace)
{
    const QString message = QStringLiteral(
        "<p align=center><font size=4>Caught signal: %1</font></p>"
        "<pre><code>```\n%2\n```</code></pre>"
        "<hr><br/>")
            .arg(signalName, stacktrace);
    m_ui->errorText->append(message);
}
