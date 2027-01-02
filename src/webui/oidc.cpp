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

#include "oidc.h"

#include <algorithm>
#include <memory>
#include <utility>

#include <QAbstractOAuthReplyHandler>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkCookie>
#include <QNetworkReply>
#include <QOAuth2AuthorizationCodeFlow>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimer>
#include <jwt.h>

#include "base/http/constants.h"
#include "base/http/httperror.h"
#include "base/http/request.h"
#include "base/http/responsewriter.h"

using namespace Qt::Literals::StringLiterals;
using namespace std::chrono_literals;

namespace
{
    constexpr auto TIMEOUT = 10s;
    constexpr auto LIFETIME = 2min;
    constexpr int MAX_ATTEMPTS = 32;
    constexpr int MAX_ATTEMPTS_PER_ADDRESS = 4;
    constexpr int MAX_DISCOVERIES = 8;
    constexpr int MAX_RESPONSE_SIZE = 256 * 1024;

    QByteArray randomValue()
    {
        quint32 words[8];
        QRandomGenerator::system()->fillRange(words);
        return QByteArray(reinterpret_cast<const char *>(words), sizeof(words))
                .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    }

    bool isHttps(const QUrl &url)
    {
        return url.isValid() && (url.scheme() == u"https") && !url.host().isEmpty()
            && url.userInfo().isEmpty() && !url.hasFragment();
    }

    class Network final : public QNetworkAccessManager
    {
        QNetworkReply *createRequest(Operation operation, const QNetworkRequest &original, QIODevice *body) override
        {
            QNetworkRequest request = original;
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
            request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
            request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
            request.setTransferTimeout(TIMEOUT);
            auto *reply = QNetworkAccessManager::createRequest(operation, request, body);
            reply->setReadBufferSize(MAX_RESPONSE_SIZE + 1);
            connect(reply, &QNetworkReply::readyRead, reply, [reply]
            {
                if (reply->bytesAvailable() > MAX_RESPONSE_SIZE)
                    reply->abort();
            });
            return reply;
        }
    };

    QJsonObject readJson(QNetworkReply *reply)
    {
        if ((reply->error() != QNetworkReply::NoError)
            || (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
            || (reply->bytesAvailable() > MAX_RESPONSE_SIZE))
            return {};

        return QJsonDocument::fromJson(reply->readAll()).object();
    }

    bool verify(const QByteArray &token, const QByteArray &keys, const QString &issuer,
            const QString &client, const QString &subject, const QString &nonce)
    {
        const auto parts = token.split('.');
        if ((parts.size() != 3) || token.contains('\0'))
            return false;

        const std::unique_ptr<jwk_set_t, decltype(&jwks_free)> ring {jwks_create(keys.constData()), jwks_free};
        const std::unique_ptr<jwt_checker_t, decltype(&jwt_checker_free)> checker {jwt_checker_new(), jwt_checker_free};
        if (!ring || jwks_error(ring.get()) || !checker)
            return false;

        const auto header = QJsonDocument::fromJson(QByteArray::fromBase64(parts[0],
                QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors)).object();
        const auto kid = header.value(u"kid"_s).toString().toUtf8();
        if (kid.contains('\0') || (header.value(u"alg"_s).toString() != u"RS256"))
            return false;

        const auto *key = kid.isEmpty()
            ? (jwks_item_get(ring.get(), 1) ? nullptr : jwks_item_get(ring.get(), 0))
            : jwks_find_bykid(ring.get(), kid.constData());
        if (!key || jwks_item_error(key) || jwks_item_is_private(key)
            || jwt_checker_setkey(checker.get(), JWT_ALG_RS256, key)
            || jwt_checker_verify(checker.get(), token.constData()))
            return false;

        const auto claims = QJsonDocument::fromJson(QByteArray::fromBase64(parts[1],
                QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors)).object();
        const auto audience = claims.value(u"aud"_s);
        const auto azp = claims.value(u"azp"_s);
        const auto now = QDateTime::currentSecsSinceEpoch();
        const auto issued = claims.value(u"iat"_s).toInteger();
        const auto expires = claims.value(u"exp"_s).toInteger();
        return (claims.value(u"iss"_s).toString() == issuer)
            && (claims.value(u"sub"_s).toString() == subject)
            && (claims.value(u"nonce"_s).toString() == nonce)
            && ((audience.toString() == client) || (audience.toArray() == QJsonArray {client}))
            && (azp.isUndefined() || (azp.toString() == client))
            && (issued >= (now - 150)) && (issued <= now) && (expires > now)
            && (!claims.contains(u"nbf"_s) || (claims.value(u"nbf"_s).toInteger(now + 1) <= now));
    }
}

class Oidc::Attempt final : public QAbstractOAuthReplyHandler
{
public:
    Attempt(Oidc *owner, const QString &logoutMarker)
        : QAbstractOAuthReplyHandler(owner)
        , oidc {owner}
        , flow {owner->m_client, &network}
        , logoutMarker {logoutMarker}
    {
        flow.setReplyHandler(this);
        flow.setState(QString::fromLatin1(randomValue()));
        flow.setRequestedScopeTokens({"openid"});
        flow.setPkceMethod(QOAuth2AuthorizationCodeFlow::PkceMethod::S256);
        flow.setNonceMode(QAbstractOAuth2::NonceMode::Enabled);
        connect(&network, &QNetworkAccessManager::finished, this, [](QNetworkReply *reply)
        {
            reply->deleteLater();
        });
        QTimer::singleShot(LIFETIME, this, [this]
        {
            finish(false);
        });
    }

    QString callback() const override
    {
        return oidc->m_base + u"api/v2/auth/oidcCallback"_s;
    }

    void networkReplyFinished(QNetworkReply *reply) override
    {
        const auto tokens = readJson(reply);
        const QByteArray token = tokens.value(u"id_token"_s).toString().toUtf8();
        if (token.isEmpty() || tokens.contains(u"error"_s)
            || (tokens.value(u"token_type"_s).toString().compare(u"Bearer", Qt::CaseInsensitive) != 0)
            || tokens.value(u"access_token"_s).toString().isEmpty())
            return finish(false);

        fetch(jwks, [this, token](const QJsonObject &keys)
        {
            finish(!deadline.hasExpired() && verify(token, QJsonDocument(keys).toJson(QJsonDocument::Compact),
                    oidc->m_issuer, oidc->m_client, oidc->m_subject, flow.nonce()));
        });
    }

    void fetch(const QUrl &url, const std::function<void(const QJsonObject &)> &handle)
    {
        auto *reply = network.get(QNetworkRequest {url});
        connect(reply, &QNetworkReply::finished, this, [reply, handle] { handle(readJson(reply)); });
    }

    void finish(bool allowed)
    {
        if (oidc->m_pending.value(flow.state()) == this)
            oidc->m_pending.remove(flow.state());
        if (std::exchange(discovering, false))
            --oidc->m_discoveries;
        if (complete)
            std::exchange(complete, {})(allowed);
        deleteLater();
    }

    QString cookieName() const
    {
        return u"__Host-QBT_OIDC_"_s + flow.state();
    }

    void watch(Http::ResponseWriter &writer)
    {
        // A callback can use a different connection from the initial redirect.
        disconnect(writerDestroyed);
        writerDestroyed = connect(&writer, &QObject::destroyed, this, [this]
        {
            if (complete)
            {
                complete = {};
                finish(false);
            }
        });
    }

    Oidc *oidc;
    Network network;
    QOAuth2AuthorizationCodeFlow flow;
    const QString logoutMarker;
    QUrl jwks;
    const QByteArray browserSecret = randomValue();
    QDeadlineTimer deadline {LIFETIME};
    bool discovering = true;
    QMetaObject::Connection writerDestroyed;
    std::function<void(bool)> complete;
};

Oidc::Oidc(QObject *parent)
    : QObject(parent)
    , m_issuer {qEnvironmentVariable("QBT_OIDC_ISSUER")}
    , m_issuerUrl {m_issuer, QUrl::StrictMode}
    , m_client {qEnvironmentVariable("QBT_OIDC_CLIENT_ID")}
    , m_subject {qEnvironmentVariable("QBT_OIDC_SUBJECT")}
    , m_base {qEnvironmentVariable("QBT_OIDC_WEBUI_URL")}
    , m_baseUrl {m_base, QUrl::StrictMode}
{
}

Oidc::~Oidc()
{
    // Attempt destruction updates the address counters, which must still be alive.
    qDeleteAll(children());
}

void Oidc::cancel()
{
    m_pending.clear();
    for (QObject *child : children())
    {
        auto *attempt = static_cast<Attempt *>(child);
        attempt->finish(false);
    }
}

void Oidc::cancelBrowserAttempts(const QStringMap &cookies)
{
    for (QObject *child : children())
    {
        auto *attempt = static_cast<Attempt *>(child);
        if (cookies.value(attempt->cookieName()).toLatin1() == attempt->browserSecret)
            attempt->finish(false);
    }
}

bool Oidc::isEnabled() const
{
    static const QRegularExpression pathPattern {u"^/(?:[A-Za-z0-9._~-]+/)*$"_s};
    return isHttps(m_issuerUrl) && !m_issuerUrl.hasQuery() && !m_client.isEmpty() && !m_subject.isEmpty()
        && (m_issuerUrl.adjusted(QUrl::NormalizePathSegments) == m_issuerUrl)
        && (m_issuerUrl.toString(QUrl::FullyEncoded) == m_issuer)
        && (m_subject.size() <= 255)
        && std::ranges::all_of(m_subject, [](QChar c) { return c.unicode() <= 0x7f; })
        && isHttps(m_baseUrl) && !m_baseUrl.hasQuery()
        && pathPattern.match(m_baseUrl.path(QUrl::FullyEncoded)).hasMatch()
        && (m_baseUrl.adjusted(QUrl::NormalizePathSegments) == m_baseUrl)
        && (m_baseUrl.toString(QUrl::FullyEncoded) == m_base);
}

bool Oidc::matchesOrigin(const QString &host, const QString &prefix) const
{
    return (m_baseUrl.authority().compare(host, Qt::CaseInsensitive) == 0)
        && (m_baseUrl.path(QUrl::FullyEncoded) == prefix);
}

void Oidc::start(const QString &clientAddress, const QString &logoutMarker, Http::Response response, Http::ResponseWriter &writer)
{
    if ((m_count >= MAX_ATTEMPTS) || (m_discoveries >= MAX_DISCOVERIES)
        || (m_attemptsByAddress.value(clientAddress) >= MAX_ATTEMPTS_PER_ADDRESS))
        throw ForbiddenHTTPError();

    auto *attempt = new Attempt(this, logoutMarker);
    ++m_count;
    ++m_discoveries;
    ++m_attemptsByAddress[clientAddress];
    connect(attempt, &QObject::destroyed, this, [this, clientAddress]
    {
        --m_count;
        if (--m_attemptsByAddress[clientAddress] == 0)
            m_attemptsByAddress.remove(clientAddress);
    });
    attempt->complete = [&writer, response](bool) { writer.setResponse(response); };
    attempt->watch(writer);
    connect(&attempt->flow, &QAbstractOAuth::authorizeWithBrowser, &writer,
            [this, attempt, &writer, response](const QUrl &url) mutable
    {
        const QString state = attempt->flow.state();
        if (state.isEmpty() || attempt->flow.nonce().isEmpty() || m_pending.contains(state))
            return attempt->finish(false);

        m_pending.insert(state, attempt);
        attempt->complete = {};
        QNetworkCookie cookie {attempt->cookieName().toLatin1(), attempt->browserSecret};
        cookie.setPath(u"/"_s);
        cookie.setHttpOnly(true);
        cookie.setSecure(true);
        cookie.setSameSitePolicy(QNetworkCookie::SameSite::Lax);
        cookie.setExpirationDate(QDateTime::currentDateTimeUtc().addDuration(LIFETIME));
        response.headers.insert(Http::HEADER_SET_COOKIE, QString::fromLatin1(cookie.toRawForm()));
        response.headers.insert(u"location"_s, url.toString(QUrl::FullyEncoded));
        response.status = {302, u"Found"_s};
        writer.setResponse(response);
        if (!writer.isFinished())
            attempt->finish(false);
    });

    // Keep escaped separators in the issuer path intact.
    QString issuer = m_issuer;
    if (issuer.endsWith(u'/'))
        issuer.chop(1);
    const QUrl discovery {issuer + u"/.well-known/openid-configuration"_s, QUrl::StrictMode};
    attempt->fetch(discovery,
            [this, attempt](const QJsonObject &metadata)
    {
        if (!std::exchange(attempt->discovering, false))
            return;
        --m_discoveries;
        const QUrl authorization {metadata.value(u"authorization_endpoint"_s).toString(), QUrl::StrictMode};
        const QUrl token {metadata.value(u"token_endpoint"_s).toString(), QUrl::StrictMode};
        attempt->jwks = QUrl(metadata.value(u"jwks_uri"_s).toString(), QUrl::StrictMode);
        if ((metadata.value(u"issuer"_s).toString() != m_issuer)
            || !metadata.value(u"code_challenge_methods_supported"_s).toArray().contains(u"S256"_s)
            || !isHttps(authorization) || authorization.hasQuery() || !isHttps(token) || !isHttps(attempt->jwks))
            return attempt->finish(false);

        attempt->flow.setAuthorizationUrl(authorization);
        attempt->flow.setTokenUrl(token);
        attempt->flow.grant();
    });
}

void Oidc::callback(const Http::Request &request, const QStringMap &cookies, const QString &logoutMarker, Http::Response response,
        Http::ResponseWriter &writer, const std::function<void(Http::HeaderMap &)> &createSession)
{
    const auto &query = request.query;
    const auto state = query.value(u"state"_s);
    if (request.hasDuplicateQueryParameters || state.isEmpty())
        throw ForbiddenHTTPError();

    const QString key = QString::fromLatin1(state);
    Attempt *attempt = m_pending.value(key);
    if (!attempt || (attempt->browserSecret != cookies.value(attempt->cookieName()).toLatin1())
        || (attempt->logoutMarker != logoutMarker))
        throw ForbiddenHTTPError();
    m_pending.remove(key);

    const auto code = query.value(u"code"_s);
    if (attempt->deadline.hasExpired() || query.contains(u"error"_s) || code.isEmpty()
        || (query.contains(u"iss"_s) && (query.value(u"iss"_s) != m_issuer.toUtf8())))
    {
        attempt->deleteLater();
        throw ForbiddenHTTPError();
    }

    attempt->complete = [this, &writer, response, createSession](bool allowed) mutable
    {
        if (allowed)
        {
            createSession(response.headers);
            response.status = {303, u"See Other"_s};
            response.headers.insert(u"location"_s, m_base);
        }
        writer.setResponse(response);
    };
    attempt->watch(writer);
    // Qt treats a code containing '%' as already form-encoded.
    const QString encodedCode = QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(code)));
    emit attempt->callbackReceived({{u"state"_s, key}, {u"code"_s, encodedCode}});
}
