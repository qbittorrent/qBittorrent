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

#include "apicontroller.h"

#include <functional>

#include "base/utils/dict.h"

using namespace Qt::Literals::StringLiterals;

APIController::APIController(IApplication *app, QObject *parent)
    : ApplicationComponent(app, parent)
{
}

APIResultVariant APIController::run(const QString &action, const APIParams &params)
{
    const std::optional<ActionDescriptor> actionDescr = Utils::Dict::get(m_actions, action);
    if (actionDescr)
    {
        if (const auto checkResult = checkRequiredParams(*actionDescr, params); !checkResult)
        {
            return nonstd::unexpected(APIError(APIErrorType::BadParams
                    , tr("Missing required parameters: %1").arg(checkResult.error().join(u", "))));
        }

        return std::invoke(actionDescr->method, this, params);
    }

    return nonstd::unexpected(APIError(APIErrorType::NotFound, tr("Endpoint does not exist")));
}

void APIController::registerActions(QHash<QString, ActionDescriptor> actions)
{
    Q_ASSERT(m_actions.isEmpty());
    m_actions = std::move(actions);
}

nonstd::expected<void, QStringList> APIController::checkRequiredParams(const ActionDescriptor &actionDescr, const APIParams &params)
{
    QStringList missingParams;
    missingParams.reserve(actionDescr.requiredParams.size());

    for (const QString &requiredParam : actionDescr.requiredParams)
    {
        if (!params.contains(requiredParam))
            missingParams.append(requiredParam);
    }

    if (!missingParams.isEmpty())
        return nonstd::unexpected(missingParams);

    return {};
}
