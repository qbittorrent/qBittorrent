/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Vladimir Golovnev <glassez@yandex.ru>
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

#include "aboutdialog.h"

#include <QClipboard>

#include "base/path.h"
#include "base/unicodestrings.h"
#include "base/utils/io.h"
#include "base/utils/misc.h"
#include "base/version.h"
#include "ui_aboutdialog.h"
#include "uithememanager.h"
#include "utils.h"

#ifdef ENABLE_PLUGINS
#include "base/plugins/pluginsengine.h"
#endif

using namespace Qt::Literals::StringLiterals;

#define SETTINGS_KEY(name) u"AboutDialog/" name

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
    , m_ui {new Ui::AboutDialog}
    , m_storeDialogSize {SETTINGS_KEY(u"Size"_s)}
{
    m_ui->setupUi(this);

    // Title
    m_ui->labelName->setText(QStringLiteral("<b><h2>qBittorrent " QBT_VERSION "</h2></b>"));

    m_ui->logo->setPixmap(UIThemeManager::instance()->getScaledPixmap(u"qbittorrent-tray"_s, 32));

    // About
    const QString aboutText =
        u"<p style=\"white-space: pre-wrap;\">"
        u"%1\n\n"
        u"%2\n\n"
        u"<table>"
        u"<tr><td>%3</td><td><a href=\"https://www.qbittorrent.org\">https://www.qbittorrent.org</a></td></tr>"
        u"<tr><td>%4</td><td><a href=\"https://forum.qbittorrent.org\">https://forum.qbittorrent.org</a></td></tr>"
        u"<tr><td>%5</td><td><a href=\"https://bugs.qbittorrent.org\">https://bugs.qbittorrent.org</a></td></tr>"
        u"<tr><td>%6</td><td><a href=\"https://www.qbittorrent.org/donate\">https://www.qbittorrent.org/donate</a></td></tr>"
        u"</table>"
        u"</p>"_s
        .arg(tr("An advanced BitTorrent client programmed in C++, based on Qt toolkit and libtorrent-rasterbar.")
                .replace(u"C++"_s, u"C\u2060+\u2060+"_s) // make C++ non-breaking
            , tr("Copyright %1 2006-2026 The qBittorrent project").arg(C_COPYRIGHT)
            , tr("Home Page:")
            , tr("Forum:")
            , tr("Bug Tracker:")
            , tr("Donate:"));
    m_ui->labelAbout->setText(aboutText);

    m_ui->labelMascot->setPixmap(Utils::Gui::scaledPixmap(Path(u":/icons/mascot.png"_s)));

    // Thanks
    if (const auto readResult = Utils::IO::readFile(Path(u":/thanks.html"_s), -1, QIODevice::Text))
    {
        m_ui->textBrowserThanks->setHtml(QString::fromUtf8(readResult.value()));
    }

    // Translation
    if (const auto readResult = Utils::IO::readFile(Path(u":/translators.html"_s), -1, QIODevice::Text))
    {
        m_ui->textBrowserTranslation->setHtml(QString::fromUtf8(readResult.value()));
    }

    // License
    if (const auto readResult = Utils::IO::readFile(Path(u":/gpl.html"_s), -1, QIODevice::Text))
    {
        m_ui->textBrowserLicense->setHtml(QString::fromUtf8(readResult.value()));
    }

    // Software Used
    m_ui->labelQtVer->setText(Utils::Misc::qtVersionString());
    m_ui->labelLibtVer->setText(Utils::Misc::libtorrentVersionString());
    m_ui->labelBoostVer->setText(Utils::Misc::boostVersionString());
    m_ui->labelOpensslVer->setText(Utils::Misc::opensslVersionString());
    m_ui->labelZlibVer->setText(Utils::Misc::zlibVersionString());

#ifdef ENABLE_PLUGINS
    const Qt::Alignment alignment = m_ui->labelZlib->alignment();
    const Qt::TextInteractionFlags interactionFlags = m_ui->labelZlibVer->textInteractionFlags();

    const int luaRow = m_ui->gridLayout->rowCount();
    auto *labelLua = new QLabel(m_ui->SoftwareUsedTab);
    labelLua->setObjectName("labelLua");
    labelLua->setAlignment(alignment);
    labelLua->setText(tr("Lua:"));
    m_ui->gridLayout->addWidget(labelLua, luaRow, 1);
    auto *labelLuaVer = new QLabel(m_ui->SoftwareUsedTab);
    labelLuaVer->setObjectName("labelLuaVer");
    labelLuaVer->setTextInteractionFlags(interactionFlags);
    labelLuaVer->setText(PluginsEngine::luaVersion().toString());
    m_ui->gridLayout->addWidget(labelLuaVer, luaRow, 2);

    const int luaBridgeRow = m_ui->gridLayout->rowCount();
    auto *labelLuaBridge = new QLabel(m_ui->SoftwareUsedTab);
    labelLuaBridge->setObjectName("labelLuaBridge");
    labelLuaBridge->setAlignment(alignment);
    labelLuaBridge->setText(tr("LuaBridge:"));
    m_ui->gridLayout->addWidget(labelLuaBridge, luaBridgeRow, 1);
    auto *labelLuaBridgeVer = new QLabel(m_ui->SoftwareUsedTab);
    labelLuaBridgeVer->setObjectName("labelLuaBridgeVer");
    labelLuaBridgeVer->setTextInteractionFlags(interactionFlags);
    labelLuaBridgeVer->setText(PluginsEngine::luaBridgeVersion().toString());
    m_ui->gridLayout->addWidget(labelLuaBridgeVer, luaBridgeRow, 2);
#endif

    connect(m_ui->btnCopyToClipboard, &QAbstractButton::clicked, this, &AboutDialog::copyVersionsToClipboard);

    const QString DBIPText = u"<html><head/><body><p>"
                             u"%1 (<a href=\"https://db-ip.com/\">https://db-ip.com/</a>)"
                             u"</p></body></html>"_s
                             .arg(tr("The free IP to Country Lite database by DB-IP is used for resolving the countries of peers. "
                                     "The database is licensed under the Creative Commons Attribution 4.0 International License"));
    m_ui->labelDBIP->setText(DBIPText);

    // Qt ignores hidden tabs when it checks whether the layout depends on word wrapping.
    // Let them count, so that the minimum height (see resizeEvent()) is the same on every tab.
    for (int i = 0; i < m_ui->tw_tabs->count(); ++i)
    {
        QWidget *tab = m_ui->tw_tabs->widget(i);
        QSizePolicy sizePolicy = tab->sizePolicy();
        sizePolicy.setRetainSizeWhenHidden(true);
        tab->setSizePolicy(sizePolicy);
    }

    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        resize(dialogSize);
    else
        adjustSize();
}

AboutDialog::~AboutDialog()
{
    m_storeDialogSize = size();
    delete m_ui;
}

void AboutDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);

    // The minimum height enforced by the layout doesn't take word wrapping into account,
    // so the dialog could be made (or restored) too small to show all of its text
    if (layout()->hasHeightForWidth())
        setMinimumHeight(layout()->totalMinimumHeightForWidth(width()));
}

void AboutDialog::copyVersionsToClipboard() const
{
#ifdef ENABLE_PLUGINS
    const QString versions = u"%1 %2\n%3 %4\n%5 %6\n%7 %8\n%9 %10\n%11 %12\n%13 %14\n"_s
#else
    const QString versions = u"%1 %2\n%3 %4\n%5 %6\n%7 %8\n%9 %10\n"_s
#endif
        .arg(m_ui->labelQt->text(), m_ui->labelQtVer->text()
            , m_ui->labelLibt->text(), m_ui->labelLibtVer->text()
            , m_ui->labelBoost->text(), m_ui->labelBoostVer->text()
            , m_ui->labelOpenssl->text(), m_ui->labelOpensslVer->text()
            , m_ui->labelZlib->text(), m_ui->labelZlibVer->text()
#ifdef ENABLE_PLUGINS
            , tr("Lua:"), PluginsEngine::luaVersion().toString()
            , tr("LuaBridge:"), PluginsEngine::luaBridgeVersion().toString()
#endif
        );
    qApp->clipboard()->setText(versions);
}
