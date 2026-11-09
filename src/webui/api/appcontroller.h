/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2018-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006-2012  Christophe Dumez <chris@qbittorrent.org>
 * Copyright (C) 2006-2012  Ishan Arora <ishan@qbittorrent.org>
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

#include "apicontroller.h"

class AppController : public APIController
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(AppController)

public:
    explicit AppController(IApplication *app, QObject *parent = nullptr);

private slots:
    APIResult webapiVersionAction(const APIParams &params);
    APIResult versionAction(const APIParams &params);
    APIResult buildInfoAction(const APIParams &params);
    APIResult processInfoAction(const APIParams &params);
    APIResult shutdownAction(const APIParams &params);
    APIResult preferencesAction(const APIParams &params);
    APIResult setPreferencesAction(const APIParams &params);
    APIResult defaultSavePathAction(const APIParams &params);
    APIResult sendTestEmailAction(const APIParams &params);
    APIResult getDirectoryContentAction(const APIParams &params);
    APIResult getFreeSpaceAtPathAction(const APIParams &params);
    APIResult cookiesAction(const APIParams &params);
    APIResult setCookiesAction(const APIParams &params);
    APIResult rotateAPIKeyAction(const APIParams &params);
    APIResult deleteAPIKeyAction(const APIParams &params);

    APIResult networkInterfaceListAction(const APIParams &params);
    APIResult networkInterfaceAddressListAction(const APIParams &params);
};
