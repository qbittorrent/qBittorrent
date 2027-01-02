/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2014-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2024  Radu Carpa <radu.carpa@cern.ch>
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

#include <functional>

#include <QHash>
#include <QObject>
#include <QUrl>

#include "base/http/response.h"
#include "base/types.h"

namespace Http
{
    struct Request;
    class ResponseWriter;
}

class Oidc final : public QObject
{
public:
    explicit Oidc(QObject *parent);
    ~Oidc() override;
    void cancel();
    void cancelBrowserAttempts(const QStringMap &cookies);
    bool isEnabled() const;
    bool matchesOrigin(const QString &host, const QString &prefix) const;
    void start(const QString &clientAddress, const QString &logoutMarker, Http::Response response, Http::ResponseWriter &writer);
    void callback(const Http::Request &request, const QStringMap &cookies, const QString &logoutMarker, Http::Response response,
            Http::ResponseWriter &writer, const std::function<void(Http::HeaderMap &)> &createSession);

private:
    class Attempt;
    const QString m_issuer;
    const QUrl m_issuerUrl;
    const QString m_client;
    const QString m_subject;
    const QString m_base;
    const QUrl m_baseUrl;
    QHash<QString, Attempt *> m_pending;
    QHash<QString, int> m_attemptsByAddress;
    int m_count = 0;
    int m_discoveries = 0;
};
