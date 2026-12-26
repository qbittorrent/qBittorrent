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

#include <chrono>
#include <utility>

#include <QDateTime>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QMap>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QTranslator>

#include "base/applicationcomponent.h"
#include "base/http/constants.h"
#include "base/http/environment.h"
#include "base/http/headermap.h"
#include "base/http/irequesthandler.h"
#include "base/http/request.h"
#include "base/path.h"
#include "base/utils/net.h"
#include "base/utils/version.h"
#include "api/apiresult.h"
#include "api/isessionmanager.h"

using namespace std::chrono_literals;
using namespace Qt::Literals::StringLiterals;

inline const Utils::Version<3, 2> API_VERSION {2, 17, 0};

class QNetworkCookie;

class APIController;
class AuthController;
class ClientDataStorage;
class HTTPError;
class SearchJobManager;
class WebSession;

enum class WebSessionType : qint8;

namespace BitTorrent
{
    class TorrentCreationManager;
}

class WebApplication final : public ApplicationComponent<QObject>
        , public Http::IRequestHandler, public ISessionManager
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(WebApplication)

public:
    explicit WebApplication(IApplication *app, QObject *parent = nullptr);
    ~WebApplication() override;

    void processRequest(const Http::Request &request, const Http::Environment &env, Http::ResponseWriter &responseWriter) override;

    const Http::Request &request() const;
    const Http::Environment &env() const;

    void setUsername(const QString &username);
    void setPasswordHash(const QByteArray &passwordHash);

private:
    QString clientId() const;
    ISession *session() override;
    void sessionStart() override;
    void sessionStartImpl(const QString &sessionId, WebSessionType sessionType);
    void sessionEnd() override;

    void processAPIRequest(const QString &endpoint, const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter);
    void processAPIResult(const nonstd::expected<std::variant<RegularAPIResult, StreamFileAPIResult>, APIError> &apiResult
            , const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter);
    void configure();

    void declarePublicAPI(const QString &apiPath);

    void sendFile(const Path &path, const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter);
    void sendWebUIFile(const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter);
    void sendHTTPError(const HTTPError &error, const Http::HeaderMap &commonHeaders, Http::ResponseWriter &responseWriter);

    void translateDocument(QString &data) const;

    // Session management
    QString generateSid() const;
    void setSessionCookie(Http::HeaderMap &headers);
    void cookieSessionInitialize(const QString &authScheme, const QString &authData);
    void apiKeySessionInitialize(const QString &apiKey);
    bool isAuthNeeded();
    void logUntrustedReverseProxy();
    void logAuthBypassMiss();
    bool isPublicAPI(const QString &scope, const QString &action) const;

    bool isOriginTrustworthy() const;
    QString requestTargetOrigin(const Http::Request &request) const;
    bool isCrossSiteRequest(const Http::Request &request) const;
    bool canRestartSessionViaBasicAuth() const;
    bool validateHostHeader() const;

    bool validateCredentials(QStringView username, QStringView password) const override;
    bool validateBasicAuth(QStringView credentials) const;
    bool isBanned() const;
    int failedAttemptsCount() const;
    void increaseFailedAttempts() const;

    // reverse proxy
    QHostAddress resolveClientAddress() const;

    // Persistent data
    QHash<QString, WebSession *> m_sessions;  // <session ID, session>

    // Current data
    WebSession *m_currentSession = nullptr;
    Http::Request m_request;
    Http::Environment m_env;
    const QString m_cacheID;

    enum class SessionStateChange
    {
        None,
        Start,
        End
    };

    SessionStateChange m_cookieBasedSessionStateChange = SessionStateChange::None;

    QSet<QString> m_publicAPIs;
    const QHash<std::pair<QString, QString>, QString> m_allowedMethod =
    {
        // <<controller name, action name>, HTTP method>
        {{u"app"_s, u"deleteAPIKey"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"app"_s, u"rotateAPIKey"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"app"_s, u"sendTestEmail"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"app"_s, u"setCookies"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"app"_s, u"setPreferences"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"app"_s, u"shutdown"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"auth"_s, u"login"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"auth"_s, u"logout"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"clientdata"_s, u"store"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"addFeed"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"addFolder"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"cloneRule"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"importRules"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"markAsRead"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"moveItem"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"refreshItem"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"removeItem"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"removeRule"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"renameRule"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"setFeedRefreshInterval"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"setFeedURL"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"rss"_s, u"setRule"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"search"_s, u"delete"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"search"_s, u"downloadTorrent"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"search"_s, u"enablePlugin"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"search"_s, u"installPlugin"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"search"_s, u"start"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"search"_s, u"stop"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"search"_s, u"uninstallPlugin"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"search"_s, u"updatePlugins"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrentcreator"_s, u"addTask"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrentcreator"_s, u"deleteTask"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"add"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"addPeers"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"addTags"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"addTrackers"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"addWebSeeds"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"bottomPrio"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"cancelFetchMetadata"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"createCategory"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"createTags"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"decreasePrio"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"delete"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"deleteTags"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"editCategory"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"editTracker"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"editWebSeed"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"fetchMetadata"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"filePrio"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"increasePrio"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"parseMetadata"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"reannounce"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"recheck"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"removeCategories"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"removeTags"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"removeTrackers"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"removeWebSeeds"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"rename"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"renameFile"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"renameFolder"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setAutoManagement"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setCategory"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setComment"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setDownloadLimit"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setDownloadPath"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setForceStart"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setLocation"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setSavePath"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setShareLimits"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setSSLParameters"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setSuperSeeding"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setTags"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"setUploadLimit"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"start"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"stop"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"toggleFirstLastPiecePrio"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"toggleSequentialDownload"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"torrents"_s, u"topPrio"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"transfer"_s, u"banPeers"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"transfer"_s, u"pauseSession"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"transfer"_s, u"resumeSession"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"transfer"_s, u"setDownloadLimit"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"transfer"_s, u"setSpeedLimits"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"transfer"_s, u"setSpeedLimitsMode"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"transfer"_s, u"setUploadLimit"_s}, Http::HEADER_REQUEST_METHOD_POST},
        {{u"transfer"_s, u"toggleSpeedLimitsMode"_s}, Http::HEADER_REQUEST_METHOD_POST},
    };
    bool m_isAltUIUsed = false;
    Path m_rootFolder;

    struct TranslatedFile
    {
        QByteArray data;
        QString mimeType;
        QDateTime lastModified;
    };
    QHash<Path, TranslatedFile> m_translatedFiles;
    const QRegularExpression m_trRegex;
    QString m_currentLocale;
    QTranslator m_translator;
    bool m_translationFileLoaded = false;

    AuthController *m_authController = nullptr;
    bool m_isLocalAuthEnabled = false;
    bool m_isAuthSubnetWhitelistEnabled = false;
    QList<Utils::Net::Subnet> m_authSubnetWhitelist;
    QSet<QHostAddress> m_loggedAuthBypassMisses;
    QSet<QHostAddress> m_loggedUntrustedReverseProxies;
    std::chrono::seconds m_sessionTimeout = 0s;
    int m_sessionsCountLimit = 0;
    QString m_sessionCookieName;
    QString m_apiKey;
    QString m_username;
    QByteArray m_passwordHash;

    // security related
    QList<QRegularExpression> m_serverDomains;
    bool m_isCSRFProtectionEnabled = true;
    bool m_isSecureCookieEnabled = true;
    bool m_isHostHeaderValidationEnabled = true;
    bool m_isHttpsEnabled = false;

    // Reverse proxy
    bool m_isReverseProxySupportEnabled = false;
    QList<Utils::Net::Subnet> m_trustedReverseProxyList;
    QHostAddress m_clientAddress;

    Http::HeaderMap m_prebuiltHeaders;

    BitTorrent::TorrentCreationManager *m_torrentCreationManager = nullptr;
    SearchJobManager *m_searchJobManager = nullptr;
    ClientDataStorage *m_clientDataStorage = nullptr;

    struct FailedLogin
    {
        int failedAttemptsCount = 0;
        QDeadlineTimer banTimer {-1};
    };
    mutable QHash<QString, FailedLogin> m_clientFailedLogins;
};
