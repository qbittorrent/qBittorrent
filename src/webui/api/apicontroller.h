/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2018-2026  Vladimir Golovnev <glassez@yandex.ru>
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

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

#include "base/3rdparty/expected.hpp"
#include "base/applicationcomponent.h"
#include "apiparams.h"
#include "apiresult.h"

class APIController : public ApplicationComponent<QObject>
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(APIController)

public:
    explicit APIController(IApplication *app, QObject *parent = nullptr);

    APIResultVariant run(const QString &action, const APIParams &params);

protected:
    using ActionMethod = APIResultVariant (APIController::*)(const APIParams &);

    struct ActionDescriptor
    {
        ActionMethod method;
        QStringList requiredParams;
    };

    template <typename T>
    static constexpr ActionMethod wrapAction(APIResultVariant (T::* method)(const APIParams &))
    {
        return static_cast<APIResultVariant (APIController::*)(const APIParams &)>(method);
    }

    template <typename T>
    ActionDescriptor makeActionDescriptor(APIResultVariant (T::* method)(const APIParams &), const QStringList &requiredParams = {})
    {
        return {.method = wrapAction(method), .requiredParams = requiredParams};
    }

    void registerActions(QHash<QString, ActionDescriptor> actions);

private:
    nonstd::expected<void, QStringList> checkRequiredParams(const ActionDescriptor &actionDescr, const APIParams &params);

    QHash<QString, ActionDescriptor> m_actions;
};
