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

#include "webapplication.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMetaObject>
#include <QMimeDatabase>
#include <QMimeType>
#include <QNetworkCookie>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QThread>
#include <QUrl>

#include "base/algorithm.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrentcreationmanager.h"
#include "base/http/httperror.h"
#include "base/http/response.h"
#include "base/http/responsewriter.h"
#include "base/logger.h"
#include "base/preferences.h"
#include "base/types.h"
#include "base/utils/apikey.h"
#include "base/utils/fs.h"
#include "base/utils/io.h"
#include "base/utils/misc.h"
#include "base/utils/password.h"
#include "base/utils/random.h"
#include "base/utils/string.h"
#include "api/apierror.h"
#include "api/appcontroller.h"
#include "api/clientdatacontroller.h"
#include "api/logcontroller.h"
#include "api/rsscontroller.h"
#include "api/searchcontroller.h"
#include "api/synccontroller.h"
#include "api/torrentcreatorcontroller.h"
#include "api/torrentscontroller.h"
#include "api/transfercontroller.h"
#include "clientdatastorage.h"
#include "requestorigin.h"
#include "searchjobmanager.h"
#include "translationutils.h"
#include "websession.h"
#ifdef QBT_OIDC
#include "oidc.h"
#endif

const int MAX_ALLOWED_FILESIZE = 10 * 1024 * 1024;
const int MAX_LOGGED_CLIENT_DIAGNOSTICS = 128;  // distinct client addresses reported per diagnostic before further reports are suppressed
const QString SESSION_COOKIE_NAME_PREFIX = u"QBT_SID_"_s;
const QString SIGNED_OUT_COOKIE_PREFIX = u"signed-out-"_s;  // outside the Base64 session ID alphabet

const QString WWW_FOLDER = u":/www"_s;
const QString PUBLIC_FOLDER = u"/public"_s;
const QString PRIVATE_FOLDER = u"/private"_s;
const QString INDEX_HTML = u"/index.html"_s;

const QString BASIC_AUTH = u"Basic"_s;
const QString BEARER_AUTH = u"Bearer"_s;
const QString BEARER_AUTH_CHALLENGE = u"Bearer realm=\"qBittorrent\", error=\"invalid_token\""_s;

const QString API_PATH = u"/api/v2/"_s;

namespace
{
    QStringMap parseCookie(const QStringView cookieStr)
    {
        // [rfc6265] 4.2.1. Syntax
        QStringMap ret;
        const QList<QStringView> cookies = cookieStr.split(u';', Qt::SkipEmptyParts);

        for (const QStringView cookie : cookies)
        {
            const qsizetype idx = cookie.indexOf(u'=');
            if (idx < 0)
                continue;

            const QString name = cookie.first(idx).trimmed().toString();
            const QString value = Utils::String::unquote(cookie.sliced(idx + 1).trimmed()).toString();
            ret.insert(name, value);
        }
        return ret;
    }

    std::tuple<QString, QString> parseAPIEndpoint(const QString &endpoint)
    {
        const QRegularExpression apiEndpointPattern {u"^(?<scope>[A-Za-z_][A-Za-z_0-9]*)/(?<action>[A-Za-z_][A-Za-z_0-9]*)$"_s};
        if (const QRegularExpressionMatch match = apiEndpointPattern.match(endpoint); match.hasMatch())
            return std::make_tuple(match.captured(u"scope"), match.captured(u"action"));

        return {};
    }

    std::tuple<QString, QString> parseAuthorizationHeader(const QString &authHeader)
    {
        const QRegularExpression authHeaderPattern {u"^(?<scheme>\\S+)\\s+(?<value>.+)$"_s, QRegularExpression::DotMatchesEverythingOption};
        if (const QRegularExpressionMatch match = authHeaderPattern.match(authHeader); match.hasMatch())
            return std::make_tuple(match.captured(u"scheme"), match.captured(u"value"));

        return {};
    }

    QString getCachingInterval(QString contentType)
    {
        contentType = contentType.toLower();

        if (contentType.startsWith(u"image/"))
            return u"private, max-age=604800"_s;  // 1 week

        if ((contentType == Http::CONTENT_TYPE_CSS) || (contentType == Http::CONTENT_TYPE_JS))
        {
            // short interval in case of program update
            return u"private, max-age=43200"_s;  // 12 hrs
        }

        return u"no-store"_s;
    }

    QString createLanguagesOptionsHtml()
    {
        // List language files
        const QStringList langFiles = QDir(u":/www/translations"_s)
            .entryList({u"webui_*.qm"_s}, QDir::Files, QDir::Name);

        QStringList languages;
        languages.reserve(langFiles.size());

        for (const QString &langFile : langFiles)
        {
            const auto langCode = QStringView(langFile).sliced(6).chopped(3); // remove "webui_" and ".qm"
            const QString entry = u"<option value=\"%1\">%2</option>"_s
                .arg(langCode, Utils::Misc::languageToLocalizedString(langCode));
            languages.append(entry);
        }

        return languages.join(u'\n');
    }

    bool canLogClientDiagnostic(const QSet<QHostAddress> &loggedAddresses, const QHostAddress &clientAddress)
    {
        return (loggedAddresses.size() < MAX_LOGGED_CLIENT_DIAGNOSTICS) && !loggedAddresses.contains(clientAddress);
    }

    void markClientDiagnosticLogged(QSet<QHostAddress> &loggedAddresses, const QHostAddress &clientAddress)
    {
        loggedAddresses.insert(clientAddress);
        if (loggedAddresses.size() == MAX_LOGGED_CLIENT_DIAGNOSTICS)
        {
            LogMsg(WebApplication::tr("WebUI: Further reports of this kind are suppressed until settings are next applied, because too many distinct client addresses have been reported.")
                    , Log::WARNING);
        }
    }
}

WebApplication::WebApplication(IApplication *app, QObject *parent)
    : ApplicationComponent(app, parent)
    , m_cacheID {QString::number(Utils::Random::rand(), 36)}
    , m_isOidcRequired {qgetenv("QBT_OIDC_REQUIRED") == "1"}
    , m_trRegex {u"QBT_TR_(HTML|JS)\\((([^\\)]|\\)(?!QBT_TR))+)\\)QBT_TR\\[CONTEXT=([a-zA-Z_][a-zA-Z0-9_]*)\\]"_s}
    , m_torrentCreationManager {new BitTorrent::TorrentCreationManager(app, this)}
    , m_searchJobManager {new SearchJobManager(this)}
    , m_clientDataStorage {new ClientDataStorage(this)}
{
    configure();
    connect(Preferences::instance(), &Preferences::changed, this, &WebApplication::configure);
}

WebApplication::~WebApplication()
{
    // cleanup sessions data
    qDeleteAll(m_sessions);
}

void WebApplication::sendWebUIFile(const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter)
{
    if (request().path.contains(u'\\'))
        throw BadRequestHTTPError();

    if (const QList<QStringView> pathItems = QStringView(request().path).split(u'/', Qt::SkipEmptyParts)
            ; pathItems.contains(u".") || pathItems.contains(u".."))
    {
        throw BadRequestHTTPError();
    }

    const QString path = (request().path != u"/")
        ? request().path
        : INDEX_HTML;

    Path localPath = m_rootFolder
            / Path(m_currentSession ? PRIVATE_FOLDER : PUBLIC_FOLDER)
            / Path(path);
    if (!localPath.exists() && m_currentSession)
    {
        // try to send public file if there is no private one
        localPath = m_rootFolder / Path(PUBLIC_FOLDER) / Path(path);
    }

    if (m_isAltUIUsed)
    {
        if (!Utils::Fs::isRegularFile(localPath))
        {
#ifdef DISABLE_GUI
            if (path == INDEX_HTML)
            {
                auto *preferences = Preferences::instance();
                preferences->setAltWebUIEnabled(false);
                preferences->apply();
            }
#endif
            throw InternalServerErrorHTTPError(tr("Unacceptable file type, only regular file is allowed."));
        }

        const QString rootFolder = m_rootFolder.data();

        QFileInfo fileInfo {localPath.parentPath().data()};
        while (fileInfo.path() != rootFolder)
        {
            if (fileInfo.isSymLink())
            {
#ifdef DISABLE_GUI
                if (path == INDEX_HTML)
                {
                    auto *preferences = Preferences::instance();
                    preferences->setAltWebUIEnabled(false);
                    preferences->apply();
                }
#endif
                throw InternalServerErrorHTTPError(tr("Symlinks inside alternative UI folder are forbidden."));
            }

            fileInfo.setFile(fileInfo.path());
        }
    }

    sendFile(localPath, commonHeaders, responseWriter);
}

void WebApplication::translateDocument(QString &data) const
{
    QString login;
#ifdef QBT_OIDC
    if (m_oidc->isEnabled())
        login = u"<a href=\"api/v2/auth/oidc\">QBT_TR_HTML(Sign in with OpenID Connect)QBT_TR[CONTEXT=Login]</a>"_s;
#endif
    data.replace(u"${OIDC_LOGIN}"_s, login);
    data.replace(u"${LANG}"_s, m_currentLocale.left(2));
    data.replace(u"${CACHEID}"_s, m_cacheID);

    qsizetype i = 0;
    bool found = true;
    while ((i < data.size()) && found)
    {
        QRegularExpressionMatch regexMatch;
        i = data.indexOf(m_trRegex, i, &regexMatch);
        if (i >= 0)
        {
            const QStringView mode = regexMatch.capturedView(1);
            const QStringView sourceText = regexMatch.capturedView(2);
            const QStringView context = regexMatch.capturedView(4);

            const QString loadedText = m_translationFileLoaded
                ? m_translator.translate(context.toUtf8().constData(), sourceText.toUtf8().constData())
                : QString();
            // `loadedText` is empty when translation is not provided
            // it should fallback to `sourceText`
            QString translation = loadedText.isEmpty() ? sourceText.toString() : loadedText;

            translation = (mode == u"HTML")
                ? TranslationUtils::escapeHTML(translation)
                : TranslationUtils::escapeJSString(translation);

            data.replace(i, regexMatch.capturedLength(), translation);
            i += translation.length();
        }
        else
        {
            found = false; // no more translatable strings
        }
    }
}

const Http::Request &WebApplication::request() const
{
    return m_request;
}

const Http::Environment &WebApplication::env() const
{
    return m_env;
}

void WebApplication::setUsername(const QString &username)
{
    m_username = username;
}

void WebApplication::setPasswordHash(const QByteArray &passwordHash)
{
    if (passwordHash == m_passwordHash)
        return;

    m_passwordHash = passwordHash;

    // terminate all other sessions
    Algorithm::removeIf(m_sessions, [this](const QString &, const WebSession *session)
    {
        if ((session != m_currentSession) && (session->type() == WebSessionType::CookieBased))
        {
            delete session;
            return true;
        }

        return false;
    });
}

void WebApplication::processAPIRequest(const QString &endpoint, const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter)
{
    if (!m_currentSession && (endpoint != u"auth/login"))
        throw ForbiddenHTTPError();

    const auto [scope, action] = parseAPIEndpoint(endpoint);
    if (scope.isEmpty())
        throw NotFoundHTTPError();

    const bool isAuthRequest = (scope == u"auth");

    // Find matching API
    APIController *controller = nullptr;
    if (!isAuthRequest)
    {
        Q_ASSERT(m_currentSession);

        controller = m_currentSession->getAPIController(scope);
        if (!controller)
            throw NotFoundHTTPError();
    }

    // Filter HTTP methods
    const QSet<QString> defaultAllowedMethods {
            Http::HEADER_REQUEST_METHOD_GET,
            Http::HEADER_REQUEST_METHOD_POST,
            Http::HEADER_REQUEST_METHOD_HEAD};
    const auto allowedMethodIter = m_allowedMethod.constFind({scope, action});
    if (allowedMethodIter == m_allowedMethod.cend())
    {
        // by default allow GET, POST and HEAD methods
        if (!defaultAllowedMethods.contains(m_request.method))
            throw MethodNotAllowedHTTPError();
    }
    else
    {
        if (*allowedMethodIter != m_request.method)
            throw MethodNotAllowedHTTPError();
    }

    QHash<QString, QString> params;
    if ((m_request.method == Http::HEADER_REQUEST_METHOD_GET)
        || (m_request.method == Http::HEADER_REQUEST_METHOD_HEAD))
    {
        params.reserve(m_request.query.size());
        for (auto iter = m_request.query.cbegin(); iter != m_request.query.cend(); ++iter)
            params.insert(iter.key(), QString::fromUtf8(iter.value()));
    }
    else
    {
        params = m_request.posts;
    }

    if (isAuthRequest)
    {
        processAuthRequest(action, params, commonHeaders, responseWriter);
        return;
    }

    try
    {
        const APIResult apiResult = controller->run(action, params, request().files);
        if (std::holds_alternative<StreamFileAPIResult>(apiResult))
        {
            const auto result = std::get<StreamFileAPIResult>(apiResult);
            responseWriter.streamFile(result.filePath, commonHeaders);
            return;
        }

        Http::Response response {.headers = commonHeaders};

        const auto result = std::get<RegularAPIResult>(apiResult);
        if (result.data.isNull())
        {
            response.status = {.code = 204};
        }
        else
        {
            switch (result.status)
            {
            case APIStatus::Async:
                response.status = {.code = 202};
                break;
            case APIStatus::Ok:
                response.status = {.code = 200};
                break;
            }

            switch (result.data.userType())
            {
            case QMetaType::QJsonDocument:
                response.headers.insert(Http::HEADER_CONTENT_TYPE, Http::CONTENT_TYPE_JSON);
                response.content = result.data.toJsonDocument().toJson(QJsonDocument::Compact);
                break;
            case QMetaType::QByteArray:
                response.headers.insert(Http::HEADER_CONTENT_TYPE, (!result.mimeType.isEmpty() ? result.mimeType : Http::CONTENT_TYPE_TXT));
                if (!result.filename.isEmpty())
                    response.headers.insert(Http::HEADER_CONTENT_DISPOSITION, u"attachment; filename=\"%1\""_s.arg(result.filename));
                response.content = result.data.toByteArray();
                break;
            case QMetaType::QString:
            default:
                response.headers.insert(Http::HEADER_CONTENT_TYPE, Http::CONTENT_TYPE_TXT);
                response.content = result.data.toString().toUtf8();
                break;
            }
        }

        responseWriter.setResponse(response);
    }
    catch (const APIError &error)
    {
        // re-throw as HTTPError
        switch (error.type())
        {
        case APIErrorType::AccessDenied:
            throw ForbiddenHTTPError(error.message());
        case APIErrorType::BadData:
            throw UnsupportedMediaTypeHTTPError(error.message());
        case APIErrorType::BadParams:
            throw BadRequestHTTPError(error.message());
        case APIErrorType::Conflict:
            throw ConflictHTTPError(error.message());
        case APIErrorType::NotFound:
            throw NotFoundHTTPError(error.message());
        case APIErrorType::Unauthorized:
            throw UnauthorizedHTTPError(error.message());
        default:
            Q_UNREACHABLE();
            break;
        }
    }
}

void WebApplication::processAuthRequest(const QString &action, const QHash<QString, QString> &params
        , const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter)
{
    if (action == u"login")
    {
        if (m_isOidcRequired)
            throw ForbiddenHTTPError();

        if (m_currentSession)
        {
            responseWriter.setResponse({.status = {.code = 204}, .headers = commonHeaders});
            return;
        }

        if (!validateCredentials(params[u"username"_s], params[u"password"_s]))
            throw UnauthorizedHTTPError();

        createSession(generateSid(), WebSessionType::CookieBased);
        Http::Response response {.status = {.code = 204}, .headers = commonHeaders};
        setSessionCookie(response.headers);
        responseWriter.setResponse(response);

        return;
    }

    if (action == u"logout")
    {
        Q_ASSERT(m_currentSession);

        // TODO: Should return 204.
        Http::Response response {.status = {.code = 200}, .headers = commonHeaders};
        if (m_currentSession->type() == WebSessionType::CookieBased)
        {
            QNetworkCookie cookie {m_sessionCookieName.toLatin1()};
            cookie.setPath(u"/"_s);
            if (m_isOidcRequired)
            {
                // Suppress automatic sign-in after logout, even if the provider session is still active.
#ifdef QBT_OIDC
                m_oidc->cancelBrowserAttempts(parseCookie(request().headers.value(Http::HEADER_COOKIE)));
#endif
                cookie.setValue((SIGNED_OUT_COOKIE_PREFIX + generateSid()).toLatin1());
                cookie.setSecure(true);
                cookie.setHttpOnly(true);
                cookie.setSameSitePolicy(QNetworkCookie::SameSite::Lax);
            }
            else
            {
                cookie.setSecure(m_isSecureCookieEnabled && isOriginTrustworthy());
                cookie.setExpirationDate(QDateTime::currentDateTime().addDays(-1));
            }
            response.headers.insert(Http::HEADER_SET_COOKIE, QString::fromLatin1(cookie.toRawForm()));
        }

        delete m_sessions.take(m_currentSession->id());
        m_currentSession = nullptr;

        responseWriter.setResponse(response);
        return;
    }

    throw NotFoundHTTPError(tr("Endpoint does not exist"));
}

void WebApplication::configure()
{
    const auto *pref = Preferences::instance();
#ifdef QBT_OIDC
    // Invalidate pending logins when their security settings change.
    if (m_oidc)
        m_oidc->cancel();
    else
        m_oidc = new Oidc(this);
#endif

    const bool isAltUIUsed = pref->isAltWebUIEnabled();
    const Path rootFolder = (!isAltUIUsed ? Path(WWW_FOLDER) : pref->getWebUIRootFolder());
    if ((isAltUIUsed != m_isAltUIUsed) || (rootFolder != m_rootFolder))
    {
        m_isAltUIUsed = isAltUIUsed;
        m_rootFolder = rootFolder;
        m_translatedFiles.clear();
        if (!m_isAltUIUsed)
            LogMsg(tr("Using built-in WebUI."));
        else
            LogMsg(tr("Using custom WebUI. Location: \"%1\".").arg(m_rootFolder.toString()));
    }

    const QString newLocale = pref->getLocale();
    if (m_currentLocale != newLocale)
    {
        m_currentLocale = newLocale;
        m_translatedFiles.clear();

        m_translationFileLoaded = m_translator.load((m_rootFolder / Path(u"translations/webui_"_s) + newLocale).data());
        if (m_translationFileLoaded)
        {
            LogMsg(tr("WebUI translation for selected locale (%1) has been successfully loaded.")
                   .arg(newLocale));
        }
        else
        {
            LogMsg(tr("Couldn't load WebUI translation for selected locale (%1).").arg(newLocale), Log::WARNING);
        }
    }

    m_isLocalAuthEnabled = pref->isWebUILocalAuthEnabled();
    m_isAuthSubnetWhitelistEnabled = pref->isWebUIAuthSubnetWhitelistEnabled();
    m_authSubnetWhitelist = pref->getWebUIAuthSubnetWhitelist();
    m_loggedAuthBypassMisses.clear();
    m_loggedUntrustedReverseProxies.clear();
    m_sessionTimeout = std::chrono::seconds(pref->getWebUISessionTimeout());
    m_sessionsCountLimit = std::max(0, pref->getWebUISessionsCountLimit());
    m_sessionCookieName = SESSION_COOKIE_NAME_PREFIX + QString::number(pref->getWebUIPort());

    // all sessions need to update the cookie expiration date
    for (WebSession *session : asConst(m_sessions))
    {
        if (session->type() == WebSessionType::CookieBased)
            static_cast<CookieBasedWebSession *>(session)->setCookieRefreshTime(0s);
    }

    m_serverDomains.clear();
    const QStringList domains = pref->getServerDomains().split(u';', Qt::SkipEmptyParts);
    m_serverDomains.reserve(domains.size());
    for (const QString &domain : domains)
    {
        // regex must be anchored
        const QString expr = QRegularExpression::wildcardToRegularExpression(domain.trimmed(), QRegularExpression::NonPathWildcardConversion);
        m_serverDomains.emplace_back(expr, QRegularExpression::CaseInsensitiveOption);
    }

    m_isCSRFProtectionEnabled = pref->isWebUICSRFProtectionEnabled();
    m_isSecureCookieEnabled = pref->isWebUISecureCookieEnabled();
    m_isHostHeaderValidationEnabled = pref->isWebUIHostHeaderValidationEnabled();
    m_isHttpsEnabled = pref->isWebUIHttpsEnabled();

    m_prebuiltHeaders.clear();
    m_prebuiltHeaders.insert(Http::HEADER_X_XSS_PROTECTION, u"1; mode=block"_s);
    m_prebuiltHeaders.insert(Http::HEADER_X_CONTENT_TYPE_OPTIONS, u"nosniff"_s);

    if (!m_isAltUIUsed)
    {
        m_prebuiltHeaders.insert(Http::HEADER_CROSS_ORIGIN_OPENER_POLICY, u"same-origin"_s);
        m_prebuiltHeaders.insert(Http::HEADER_REFERRER_POLICY, u"same-origin"_s);
    }

    const bool isClickjackingProtectionEnabled = pref->isWebUIClickjackingProtectionEnabled();
    if (isClickjackingProtectionEnabled)
        m_prebuiltHeaders.insert(Http::HEADER_X_FRAME_OPTIONS, u"SAMEORIGIN"_s);

    const QString contentSecurityPolicy =
        (m_isAltUIUsed
            ? QString()
            : u"default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; script-src 'self' 'unsafe-inline'; object-src 'none'; form-action 'self'; frame-src 'self' blob:;"_s)
        + (isClickjackingProtectionEnabled ? u" frame-ancestors 'self';"_s : QString())
        + (m_isHttpsEnabled ? u" upgrade-insecure-requests;"_s : QString());
    if (!contentSecurityPolicy.isEmpty())
        m_prebuiltHeaders.insert(Http::HEADER_CONTENT_SECURITY_POLICY, contentSecurityPolicy);

    if (pref->isWebUICustomHTTPHeadersEnabled())
    {
        const QString customHeaders = pref->getWebUICustomHTTPHeaders();
        const QList<QStringView> customHeaderLines = QStringView(customHeaders).trimmed().split(u'\n', Qt::SkipEmptyParts);

        for (const QStringView line : customHeaderLines)
        {
            const qsizetype idx = line.indexOf(u':');
            if (idx < 0)
            {
                // require separator `:` to be present even if `value` field can be empty
                LogMsg(tr("Missing ':' separator in WebUI custom HTTP header: \"%1\"").arg(line.toString()), Log::WARNING);
                continue;
            }

            const QString header = line.first(idx).trimmed().toString();
            const QString value = line.sliced(idx + 1).trimmed().toString();
            m_prebuiltHeaders.insert(header, value);
        }
    }

    m_isReverseProxySupportEnabled = pref->isWebUIReverseProxySupportEnabled();
    if (m_isReverseProxySupportEnabled)
    {
        const QStringList proxyList = pref->getWebUITrustedReverseProxiesList().split(u';', Qt::SkipEmptyParts);

        m_trustedReverseProxyList.clear();
        m_trustedReverseProxyList.reserve(proxyList.size());

        for (QString proxy : proxyList)
        {
            if (!proxy.contains(u'/'))
            {
                const QAbstractSocket::NetworkLayerProtocol protocol = QHostAddress(proxy).protocol();
                if (protocol == QAbstractSocket::IPv4Protocol)
                {
                    proxy.append(u"/32");
                }
                else if (protocol == QAbstractSocket::IPv6Protocol)
                {
                    proxy.append(u"/128");
                }
            }

            const std::optional<Utils::Net::Subnet> subnet = Utils::Net::parseSubnet(proxy);
            if (subnet)
                m_trustedReverseProxyList.push_back(subnet.value());
            else
                LogMsg(tr("WebUI: Invalid trusted reverse proxy: \"%1\"").arg(proxy), Log::WARNING);
        }

        if (m_trustedReverseProxyList.isEmpty())
        {
            m_isReverseProxySupportEnabled = false;
            LogMsg(tr("WebUI: Reverse proxy support is disabled because the trusted proxy list has no valid entries."), Log::WARNING);
        }
    }

    if (const QString apiKey = pref->getWebUIApiKey(); apiKey.isEmpty() || Utils::APIKey::isValid(apiKey))
        m_apiKey = apiKey;
}

void WebApplication::sendFile(const Path &path, const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter)
{
    const QDateTime lastModified = Utils::Fs::lastModified(path);

    Http::Response response {.status = {.code = 200}, .headers = commonHeaders};

    // find translated file in cache
    if (const auto it = m_translatedFiles.constFind(path);
        (it != m_translatedFiles.constEnd()) && (lastModified <= it->lastModified))
    {
        response.headers.insert(Http::HEADER_CONTENT_TYPE, it->mimeType);
        response.headers.insert(Http::HEADER_CACHE_CONTROL, getCachingInterval(it->mimeType));
        response.content = it->data;
        responseWriter.setResponse(response);
        return;
    }

    const auto readResult = Utils::IO::readFile(path, MAX_ALLOWED_FILESIZE);
    if (!readResult)
    {
        const QString message = tr("Web server error. %1").arg(readResult.error().message);

        switch (readResult.error().status)
        {
        case Utils::IO::ReadError::NotExist:
            qDebug("%s", qUtf8Printable(message));
            // don't write log messages here to avoid exhausting the disk space
            throw NotFoundHTTPError();

        case Utils::IO::ReadError::ExceedSize:
            qWarning("%s", qUtf8Printable(message));
            LogMsg(message, Log::WARNING);
            throw InternalServerErrorHTTPError(readResult.error().message);

        case Utils::IO::ReadError::Failed:
        case Utils::IO::ReadError::SizeMismatch:
            LogMsg(message, Log::WARNING);
            throw InternalServerErrorHTTPError(readResult.error().message);
        }

        throw InternalServerErrorHTTPError(tr("Web server error. Unknown error."));
    }

    QByteArray data = readResult.value();
    const QMimeType mimeType = QMimeDatabase().mimeTypeForFileNameAndData(path.data(), data);
    const bool isTranslatable = mimeType.inherits(u"text/plain"_s);

    if (isTranslatable)
    {
        auto dataStr = QString::fromUtf8(data);
        // Translate the file
        translateDocument(dataStr);

        // Add the language options
        if (path == (m_rootFolder / Path(PRIVATE_FOLDER) / Path(u"views/preferences.html"_s)))
            dataStr.replace(u"${LANGUAGE_OPTIONS}"_s, createLanguagesOptionsHtml());

        data = dataStr.toUtf8();
        m_translatedFiles[path] = {data, mimeType.name(), lastModified}; // caching translated file
    }

    response.headers.insert(Http::HEADER_CONTENT_TYPE, mimeType.name());
    response.headers.insert(Http::HEADER_CACHE_CONTROL, getCachingInterval(mimeType.name()));
    response.content = data;
    responseWriter.setResponse(response);
}

void WebApplication::processRequest(const Http::Request &request, const Http::Environment &env, Http::ResponseWriter &responseWriter)
{
    Q_ASSERT(!m_currentSession);
    // clear the 'current session' pointer when the request is processed
    [[maybe_unused]] const auto currentSessionGuard = qScopeGuard([this] { m_currentSession = nullptr; });

    m_request = request;
    m_env = env;

    const QString authHeader = m_request.headers.value(Http::HEADER_AUTHORIZATION);
    const auto [authScheme, authData] = parseAuthorizationHeader(authHeader);
    const QString apiKeyHeader = m_request.headers.value(Http::HEADER_X_API_KEY);
    const bool isUsingApiKey = !apiKeyHeader.isEmpty() || (authScheme.compare(BEARER_AUTH, Qt::CaseInsensitive) == 0);

    Http::HeaderMap commonHeaders = m_prebuiltHeaders;

    try
    {
        // block suspicious requests
        // Allow cross-origin hyperlinks to load the root document. Starting OIDC
        // from the root requires a separate origin check.
        const bool isWebRoot = (request.path == u"/") || (request.path == INDEX_HTML);
        bool isOidcCallback = false;
#ifdef QBT_OIDC
        const bool oidcEnabled = m_oidc->isEnabled();
        isOidcCallback = oidcEnabled && (request.path == u"/api/v2/auth/oidcCallback");
#endif
        if ((!isUsingApiKey && m_isCSRFProtectionEnabled && !isWebRoot && !isOidcCallback && isCrossSiteRequest(m_request))
            || (m_isHostHeaderValidationEnabled && !validateHostHeader()))
        {
            throw UnauthorizedHTTPError();
        }

        // reverse proxy resolve client address
        m_clientAddress = resolveClientAddress();
        if (m_isReverseProxySupportEnabled)
        {
            const bool isUntrustedReverseProxy = !m_request.headers.value(Http::HEADER_X_FORWARDED_FOR).isEmpty()
                && !Utils::Net::isIPInSubnets(m_env.clientAddress, m_trustedReverseProxyList);
            if (isUntrustedReverseProxy)
                logUntrustedReverseProxy();
        }

        const bool requiredOidcRoot = m_isOidcRequired && isWebRoot && !isUsingApiKey;
        if (requiredOidcRoot)
            cookieSessionInitialize(authScheme, authData);
        const bool needsOidcRedirect = requiredOidcRoot && !m_currentSession;

#ifdef QBT_OIDC
        if (oidcEnabled && (needsOidcRedirect || isOidcCallback || (request.path == u"/api/v2/auth/oidc")))
        {
            if (request.hasEncodedPath)
                throw ForbiddenHTTPError();

            const QString prefix = m_isReverseProxySupportEnabled
                ? request.headers.value(u"x-forwarded-prefix"_s, u"/"_s)
                : u"/"_s;
            const bool https = m_isReverseProxySupportEnabled
                ? (request.headers.value(Http::HEADER_X_FORWARDED_PROTO).compare(u"https", Qt::CaseInsensitive) == 0)
                : m_isHttpsEnabled;
            if (isUsingApiKey || !authHeader.isEmpty() || (request.method != Http::HEADER_REQUEST_METHOD_GET)
                || !m_isCSRFProtectionEnabled || !m_isHostHeaderValidationEnabled || !m_isSecureCookieEnabled
                || (m_isReverseProxySupportEnabled && !Utils::Net::isIPInSubnets(m_env.clientAddress, m_trustedReverseProxyList))
                || !https || !m_oidc->matchesOrigin(requestTargetOrigin(request), prefix))
                throw ForbiddenHTTPError();

            Http::Response response {.status = {403, u"Forbidden"_s}, .headers = commonHeaders};
            response.headers.insert(Http::HEADER_CACHE_CONTROL, u"no-store"_s);
            response.headers.insert(Http::HEADER_REFERRER_POLICY, u"no-referrer"_s);
            const auto cookies = parseCookie(request.headers.value(Http::HEADER_COOKIE));
            const QString sessionId = cookies.value(m_sessionCookieName);
            const QString logoutMarker = (m_isOidcRequired && sessionId.startsWith(SIGNED_OUT_COOKIE_PREFIX))
                ? sessionId
                : QString();
            if (isOidcCallback)
            {
                m_oidc->callback(request, cookies, logoutMarker, response, responseWriter,
                        [this, sessionId](Http::HeaderMap &headers)
                {
                    if (const auto *previous = m_sessions.value(sessionId);
                        previous && (previous->type() == WebSessionType::CookieBased))
                    {
                        delete m_sessions.take(sessionId);
                    }
                    createSession(generateSid(), WebSessionType::CookieBased);
                    setSessionCookie(headers, true);
                    m_currentSession = nullptr;
                });
            }
            else if (needsOidcRedirect && ((RequestOrigin::classify(request, requestTargetOrigin(request)).type
                    == RequestOrigin::Type::CrossOrigin) || !logoutMarker.isEmpty()))
            {
                response.status = {.code = 200};
                response.headers.insert(Http::HEADER_CONTENT_TYPE, u"text/html; charset=utf-8"_s);
                response.content = u"<!DOCTYPE html><html><meta charset=\"utf-8\"><title>%1</title>"
                        "<p><a href=\"api/v2/auth/oidc\">%1</a></p></html>"_s
                        .arg(tr("Sign in with OpenID Connect").toHtmlEscaped()).toUtf8();
                responseWriter.setResponse(response);
            }
            else
            {
                m_oidc->start(clientId(), logoutMarker, response, responseWriter);
            }
            return;
        }
#endif
        if (needsOidcRedirect)
        {
            commonHeaders.insert(Http::HEADER_CACHE_CONTROL, u"no-store"_s);
            throw HTTPError({503, u"Service Unavailable"_s}, tr("OpenID Connect sign-in is unavailable."));
        }

        if (isUsingApiKey)
        {
            apiKeySessionInitialize(!apiKeyHeader.isEmpty() ? apiKeyHeader : authData);
            if (!m_currentSession)
            {
                commonHeaders.insert(Http::HEADER_WWW_AUTHENTICATE, BEARER_AUTH_CHALLENGE);
                throw UnauthorizedHTTPError();
            }
        }
        else
        {
            if (!requiredOidcRoot)
                cookieSessionInitialize(authScheme, authData);
            // A delayed response must not replace the required-mode logout cookie.
            if (m_currentSession && !m_isOidcRequired)
                setSessionCookie(commonHeaders);
        }

        if (request.path.startsWith(API_PATH))
        {
            const QString endpoint = request.path.sliced(API_PATH.size());

            if (isUsingApiKey && (endpoint.startsWith(u"auth/")))
                throw ForbiddenHTTPError();

            processAPIRequest(endpoint, commonHeaders, responseWriter);
        }
        else
        {
            if (isUsingApiKey)
                throw NotFoundHTTPError();
            if (m_isOidcRequired && !m_currentSession)
                throw ForbiddenHTTPError();

            sendWebUIFile(commonHeaders, responseWriter);
        }
    }
    catch (const HTTPError &error)
    {
        const Http::ResponseStatus &errorStatus = error.status();
        Http::Response response {.status = errorStatus, .headers = commonHeaders};
        response.headers.insert(Http::HEADER_CONTENT_TYPE, Http::CONTENT_TYPE_TXT);
        response.content = (!error.message().isEmpty() ? error.message() : errorStatus.text).toUtf8();
        responseWriter.setResponse(response);
    }
}

QString WebApplication::clientId() const
{
    return m_clientAddress.toString();
}

void WebApplication::setSessionCookie(Http::HeaderMap &headers, const bool secure)
{
    Q_ASSERT(m_currentSession && (m_currentSession->type() == WebSessionType::CookieBased));

    auto *currentSession = static_cast<CookieBasedWebSession *>(m_currentSession);
    if (currentSession->shouldRefreshCookie())
    {
        QNetworkCookie cookie {m_sessionCookieName.toLatin1(), currentSession->id().toLatin1()};
        if (!m_isOidcRequired)
        {
            // Persist legacy cookies between browser sessions, even when the server session has no timeout.
            const std::chrono::seconds cookieExpireDuration = (m_sessionTimeout > 0s) ? m_sessionTimeout : std::chrono::years(1);
            cookie.setExpirationDate(QDateTime::currentDateTime().addDuration(cookieExpireDuration));
            currentSession->setCookieRefreshTime(cookieExpireDuration);
        }
        cookie.setHttpOnly(true);
        cookie.setSecure(secure || (m_isSecureCookieEnabled && isOriginTrustworthy()));  // [rfc6265] 4.1.2.5. The Secure Attribute
        cookie.setPath(u"/"_s);
        if (m_isCSRFProtectionEnabled)
            cookie.setSameSitePolicy(QNetworkCookie::SameSite::Lax);
        else if (cookie.isSecure())
            cookie.setSameSitePolicy(QNetworkCookie::SameSite::None);
        headers.insert(Http::HEADER_SET_COOKIE, QString::fromLatin1(cookie.toRawForm()));
    }
}

void WebApplication::cookieSessionInitialize(const QString &authScheme, const QString &authData)
{
    Q_ASSERT(!m_currentSession);

    bool hasStaleSessionCookie = false;
    if (const QString sessionId = parseCookie(m_request.headers.value(Http::HEADER_COOKIE)).value(m_sessionCookieName);
        !sessionId.isEmpty() && !sessionId.startsWith(SIGNED_OUT_COOKIE_PREFIX))
    {
        if (WebSession *session = m_sessions.value(sessionId))
        {
            Q_ASSERT(session->type() == WebSessionType::CookieBased);
            if (session->type() != WebSessionType::CookieBased) [[unlikely]]
                return;

            if (!session->hasExpired(m_sessionTimeout))
            {
                m_currentSession = session;
                m_currentSession->updateTimestamp();
            }
            else
            {
                // session is outdated - removing it
                delete m_sessions.take(sessionId);
            }
        }

        hasStaleSessionCookie = !m_currentSession;
    }

    if (!m_currentSession && !m_isOidcRequired)
    {
        if (!isAuthNeeded())
        {
            createSession(generateSid(), WebSessionType::CookieBased);
        }
        else if (authScheme.compare(BASIC_AUTH, Qt::CaseInsensitive) == 0)
        {
            // clients that ignore 'Set-Cookie' must log in again, or they start a new session on every request
            if (hasStaleSessionCookie && !canRestartSessionViaBasicAuth())
                return;

            if (!validateBasicAuth(authData))
                throw UnauthorizedHTTPError();

            createSession(generateSid(), WebSessionType::CookieBased);
        }
    }
}

void WebApplication::apiKeySessionInitialize(const QString &apiKey)
{
    Q_ASSERT(!m_currentSession);

    if (m_apiKey.isEmpty())
        return;

    if (Utils::Password::slowEquals(apiKey.toLatin1(), m_apiKey.toLatin1()))
    {
        if (WebSession *session = m_sessions.value(apiKey))
        {
            Q_ASSERT(session->type() == WebSessionType::APIKeyBased);
            if (session->type() != WebSessionType::APIKeyBased) [[unlikely]]
                return;

            m_currentSession = session;
            m_currentSession->updateTimestamp();
        }
        else
        {
            createSession(apiKey, WebSessionType::APIKeyBased);
        }
    }
}

QString WebApplication::generateSid() const
{
    QString sid;

    do
    {
        const quint32 tmp[] = {Utils::Random::rand(), Utils::Random::rand(), Utils::Random::rand()
                , Utils::Random::rand(), Utils::Random::rand(), Utils::Random::rand()};
        sid = QString::fromLatin1(QByteArray::fromRawData(reinterpret_cast<const char *>(tmp), sizeof(tmp)).toBase64());
    }
    while (m_sessions.contains(sid));

    return sid;
}

bool WebApplication::isAuthNeeded()
{
    if (!m_isLocalAuthEnabled && m_clientAddress.isLoopback())
        return false;
    if (m_isAuthSubnetWhitelistEnabled)
    {
        if (Utils::Net::isIPInSubnets(m_clientAddress, m_authSubnetWhitelist))
            return false;

        logAuthBypassMiss();
    }
    return true;
}

void WebApplication::logUntrustedReverseProxy()
{
    if (!canLogClientDiagnostic(m_loggedUntrustedReverseProxies, m_clientAddress))
        return;

    LogMsg(tr("WebUI: The forwarded client address was ignored. Request source IP: '%1'. Reason: Request source IP is not in the trusted reverse proxy list.")
            .arg(m_env.clientAddress.toString()), Log::WARNING);
    markClientDiagnosticLogged(m_loggedUntrustedReverseProxies, m_clientAddress);
}

void WebApplication::logAuthBypassMiss()
{
    if (!canLogClientDiagnostic(m_loggedAuthBypassMisses, m_clientAddress))
        return;

    const QString msg = (m_clientAddress == m_env.clientAddress)
        ? tr("WebUI: Authentication is required. Client address: '%1'. Reason: Client address does not match any whitelisted IP subnet.").arg(clientId())
        : tr("WebUI: Authentication is required. Client address: '%1'. Reverse proxy: '%2'. Reason: Client address does not match any whitelisted IP subnet.")
            .arg(clientId(), m_env.clientAddress.toString());
    LogMsg(msg);
    markClientDiagnosticLogged(m_loggedAuthBypassMisses, m_clientAddress);
}

void WebApplication::createSession(const QString &sessionId, const WebSessionType sessionType)
{
    Q_ASSERT(!m_currentSession);

    // remove outdated sessions
    Algorithm::removeIf(m_sessions, [this](const QString &, const WebSession *session)
    {
        if (session->hasExpired(m_sessionTimeout))
        {
            delete session;
            return true;
        }

        return false;
    });

    if (m_sessionsCountLimit > 0)
    {
        while (m_sessions.size() >= m_sessionsCountLimit)
        {
            const auto coldSessionIter = std::ranges::min_element(m_sessions
                    , [](const WebSession *lhs, const WebSession *rhs)
            {
                return lhs->timestamp() < rhs->timestamp();
            });
            delete *coldSessionIter;
            m_sessions.erase(coldSessionIter);
        }
    }

    m_currentSession = WebSession::create(sessionType, sessionId);
    m_sessions[m_currentSession->id()] = m_currentSession;

    m_currentSession->registerAPIController(u"app"_s, [app = app(), parent = m_currentSession] { return new AppController(app, parent); });
    m_currentSession->registerAPIController(u"log"_s, [app = app(), parent = m_currentSession] { return new LogController(app, parent); });
    m_currentSession->registerAPIController(u"rss"_s, [app = app(), parent = m_currentSession] { return new RSSController(app, parent); });
    m_currentSession->registerAPIController(u"torrents"_s, [app = app(), parent = m_currentSession] { return new TorrentsController(app, parent); });
    m_currentSession->registerAPIController(u"transfer"_s, [app = app(), parent = m_currentSession] { return new TransferController(app, parent); });
    m_currentSession->registerAPIController(u"clientdata"_s
            , [app = app(), parent = m_currentSession, clientDataStorage = m_clientDataStorage]
    {
        return new ClientDataController(clientDataStorage, app, parent);
    });
    m_currentSession->registerAPIController(u"torrentcreator"_s
            , [app = app(), parent = m_currentSession, torrentCreationManager = m_torrentCreationManager]
    {
        return new TorrentCreatorController(torrentCreationManager, app, parent);
    });
    m_currentSession->registerAPIController(u"search"_s
            , [app = app(), parent = m_currentSession, searchJobManager = m_searchJobManager]
    {
        return new SearchController(searchJobManager, app, parent);
    });
    m_currentSession->registerAPIController(u"sync"_s
            , [app = app(), parent = m_currentSession, btSession = BitTorrent::Session::instance()]
    {
        auto *syncController = new SyncController(app, parent);
        syncController->updateFreeDiskSpace(btSession->freeDiskSpace());
        connect(btSession, &BitTorrent::Session::freeDiskSpaceChecked, syncController, &SyncController::updateFreeDiskSpace);
        return syncController;
    });
}

bool WebApplication::isOriginTrustworthy() const
{
    // https://w3c.github.io/webappsec-secure-contexts/#is-origin-trustworthy

    if (m_isReverseProxySupportEnabled)
    {
        const QString forwardedProto = request().headers.value(Http::HEADER_X_FORWARDED_PROTO);
        if (forwardedProto.compare(u"https", Qt::CaseInsensitive) == 0)
            return true;
    }

    if (m_isHttpsEnabled)
        return true;

    return false;
}

QString WebApplication::requestTargetOrigin(const Http::Request &request) const
{
    return m_isReverseProxySupportEnabled
        ? request.headers.value(Http::HEADER_X_FORWARDED_HOST, request.headers.value(Http::HEADER_HOST))
        : request.headers.value(Http::HEADER_HOST);
}

bool WebApplication::isCrossSiteRequest(const Http::Request &request) const
{
    // https://www.owasp.org/index.php/Cross-Site_Request_Forgery_(CSRF)_Prevention_Cheat_Sheet#Verifying_Same_Origin_with_Standard_Headers

    const QString targetOrigin = requestTargetOrigin(request);

    // owasp.org recommends to block requests without any of these headers, but doing so will inevitably lead Web API users
    // to spoof headers so let's be permissive here (Web API clients don't send any of these headers)
    const RequestOrigin::Result origin = RequestOrigin::classify(request, targetOrigin);
    if (origin.type != RequestOrigin::Type::CrossOrigin)
        return false;

    switch (origin.header)
    {
    case RequestOrigin::Header::SecFetchSite:
        LogMsg(tr("WebUI: Cross-site request blocked. Source IP: '%1'. Sec-Fetch-Site header: '%2'. Target origin: '%3'")
               .arg(m_env.clientAddress.toString(), origin.headerValue, targetOrigin)
               , Log::WARNING);
        break;
    case RequestOrigin::Header::Origin:
        LogMsg(tr("WebUI: Origin header & Target origin mismatch! Source IP: '%1'. Origin header: '%2'. Target origin: '%3'")
               .arg(m_env.clientAddress.toString(), origin.headerValue, targetOrigin)
               , Log::WARNING);
        break;
    case RequestOrigin::Header::Referer:
        LogMsg(tr("WebUI: Referer header & Target origin mismatch! Source IP: '%1'. Referer header: '%2'. Target origin: '%3'")
               .arg(m_env.clientAddress.toString(), origin.headerValue, targetOrigin)
               , Log::WARNING);
        break;
    case RequestOrigin::Header::None:
        break;
    }

    return true;
}

bool WebApplication::canRestartSessionViaBasicAuth() const
{
    if (!m_request.path.startsWith(API_PATH))
        return true;

    if (m_request.path.sliced(API_PATH.size()) == u"auth/login")
        return true;

    // browsers always store the renewed session cookie
    return (RequestOrigin::classify(m_request, requestTargetOrigin(m_request)).type == RequestOrigin::Type::SameOrigin);
}

bool WebApplication::validateHostHeader() const
{
    const QUrl hostHeader = RequestOrigin::urlFromHostHeader(m_request.headers[Http::HEADER_HOST]);
    const QString requestHost = hostHeader.host();

    // (if present) try matching host header's port with local port
    const int requestPort = hostHeader.port();
    if ((requestPort != -1) && (m_env.localPort != requestPort))
    {
        LogMsg(tr("WebUI: Invalid Host header, port mismatch. Request source IP: '%1'. Server port: '%2'. Received Host header: '%3'")
               .arg(m_env.clientAddress.toString()).arg(m_env.localPort)
               .arg(m_request.headers[Http::HEADER_HOST])
                , Log::WARNING);
        return false;
    }

    // try matching host header with local address
    const bool sameAddr = m_env.localAddress.isEqual(QHostAddress(requestHost));
    if (sameAddr)
        return true;

    // try matching host header with domain list
    const bool hasMatch = std::ranges::any_of(asConst(m_serverDomains), [&requestHost](const QRegularExpression &expr)
    {
        return requestHost.contains(expr);
    });
    if (hasMatch)
        return true;

    LogMsg(tr("WebUI: Invalid Host header. Request source IP: '%1'. Received Host header: '%2'")
           .arg(m_env.clientAddress.toString(), m_request.headers[Http::HEADER_HOST])
            , Log::WARNING);
    return false;
}

QHostAddress WebApplication::resolveClientAddress() const
{
    if (!m_isReverseProxySupportEnabled)
        return m_env.clientAddress;

    const QString forwardedFor = m_request.headers.value(Http::HEADER_X_FORWARDED_FOR);
    return Utils::Net::resolveForwardedClientAddress(m_env.clientAddress, forwardedFor, m_trustedReverseProxyList);
}

bool WebApplication::validateCredentials(const QStringView username, const QStringView password) const
{
    const QString clientAddr = clientId();

    if (isBanned())
    {
        LogMsg(tr("WebAPI login failure. Reason: IP has been banned, IP: %1, username: %2")
                .arg(clientAddr, username)
            , Log::WARNING);
        throw ForbiddenHTTPError(tr("Your IP address has been banned after too many failed authentication attempts."));
    }

    const bool usernameEqual = Utils::Password::slowEquals(username.toUtf8(), m_username.toUtf8());
    const bool passwordEqual = Utils::Password::PBKDF2::verify(m_passwordHash, password);

    if (usernameEqual && passwordEqual)
    {
        m_clientFailedLogins.remove(clientAddr);
        LogMsg(tr("WebAPI login success. IP: %1").arg(clientAddr));
        return true;
    }

    const auto *pref = Preferences::instance();
    if (pref->getWebUIMaxAuthFailCount() > 0)
        increaseFailedAttempts();

    LogMsg(tr("WebAPI login failure. Reason: invalid credentials, attempt count: %1, IP: %2, username: %3")
            .arg(QString::number(failedAttemptsCount()), clientAddr, username)
        , Log::WARNING);
    return false;
}

bool WebApplication::validateBasicAuth(const QStringView credentials) const
{
    const QString decodedCredentials = QString::fromUtf8(QByteArray::fromBase64(credentials.toLatin1()));
    const auto usernamePassword = QStringView(decodedCredentials);
    if (const qsizetype idx = usernamePassword.indexOf(u':'); idx > 0)
    {
        const QStringView username = usernamePassword.first(idx);
        const QStringView password = usernamePassword.sliced(idx + 1);
        return validateCredentials(username, password);
    }

    return false;
}

bool WebApplication::isBanned() const
{
    const auto failedLoginIter = m_clientFailedLogins.constFind(clientId());
    if (failedLoginIter == m_clientFailedLogins.cend())
        return false;

    bool isBanned = (failedLoginIter->banTimer.remainingTime() >= 0);
    if (isBanned && failedLoginIter->banTimer.hasExpired())
    {
        m_clientFailedLogins.erase(failedLoginIter);
        isBanned = false;
    }

    return isBanned;
}

int WebApplication::failedAttemptsCount() const
{
    return m_clientFailedLogins.value(clientId()).failedAttemptsCount;
}

void WebApplication::increaseFailedAttempts() const
{
    Q_ASSERT(Preferences::instance()->getWebUIMaxAuthFailCount() > 0);

    FailedLogin &failedLogin = m_clientFailedLogins[clientId()];
    ++failedLogin.failedAttemptsCount;

    if (failedLogin.failedAttemptsCount >= Preferences::instance()->getWebUIMaxAuthFailCount())
    {
        // Max number of failed attempts reached
        // Start ban period
        failedLogin.banTimer.setRemainingTime(Preferences::instance()->getWebUIBanDuration());
    }
}
