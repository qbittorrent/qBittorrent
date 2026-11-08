/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2024-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2018  Thomas Piccirello <thomas@piccirello.com>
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

#include "searchcontroller.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>

#include "base/addtorrentmanager.h"
#include "base/global.h"
#include "base/interfaces/iapplication.h"
#include "base/logger.h"
#include "base/search/searchdownloadhandler.h"
#include "base/search/searchhandler.h"
#include "base/utils/datetime.h"
#include "base/utils/foreignapps.h"
#include "base/utils/string.h"
#include "apierror.h"
#include "isessionmanager.h"
#include "webui/searchjobmanager.h"

namespace
{
    /**
    * Returns the search categories in JSON format.
    *
    * The return value is an array of dictionaries.
    * The dictionary keys are:
    *   - "id"
    *   - "name"
    */
    QJsonArray getPluginCategories(QStringList categories)
    {
        QJsonArray categoriesInfo
        {QJsonObject {
            {u"id"_s, u"all"_s},
            {u"name"_s, SearchPluginManager::categoryFullName(u"all"_s)}
        }};

        categories.sort(Qt::CaseInsensitive);
        for (const QString &category : categories)
        {
            categoriesInfo << QJsonObject
            {
                {u"id"_s, category},
                {u"name"_s, SearchPluginManager::categoryFullName(category)}
            };
        }

        return categoriesInfo;
    }

    QJsonObject jobInfoToJSON(const SearchJobManager::JobInfo &jobInfo)
    {
        return {
            {u"id"_s, jobInfo.id},
            {u"status"_s, jobInfo.active ? u"Running"_s : u"Stopped"_s},
            {u"pattern"_s, jobInfo.pattern},
            {u"category"_s, jobInfo.category},
            {u"plugins"_s, QJsonArray::fromStringList(jobInfo.plugins)},
            {u"total"_s, jobInfo.results.size()}
        };
    }
}

SearchController::SearchController(SearchJobManager *searchJobManager, IApplication *app, QObject *parent)
    : APIController(app, parent)
    , m_searchJobManager {searchJobManager}
{
    registerActions({
        {u"start"_s, makeActionDescriptor(this, &SearchController::startAction, {u"pattern"_s, u"category"_s, u"plugins"_s})},
        {u"stop"_s, makeActionDescriptor(this, &SearchController::stopAction, {u"id"_s})},
        {u"status"_s, makeActionDescriptor(this, &SearchController::statusAction)},
        {u"results"_s, makeActionDescriptor(this, &SearchController::resultsAction, {u"id"_s})},
        {u"delete"_s, makeActionDescriptor(this, &SearchController::deleteAction, {u"id"_s})},
        {u"downloadTorrent"_s, makeActionDescriptor(this, &SearchController::downloadTorrentAction, {u"torrentUrl"_s, u"pluginName"_s})},
        {u"plugins"_s, makeActionDescriptor(this, &SearchController::pluginsAction)},
        {u"installPlugin"_s, makeActionDescriptor(this, &SearchController::installPluginAction, {u"sources"_s})},
        {u"uninstallPlugin"_s, makeActionDescriptor(this, &SearchController::uninstallPluginAction, {u"names"_s})},
        {u"enablePlugin"_s, makeActionDescriptor(this, &SearchController::enablePluginAction, {u"names"_s, u"enable"_s})},
        {u"updatePlugins"_s, makeActionDescriptor(this, &SearchController::updatePluginsAction)},
    });
}

APIResultVariant SearchController::startAction(const APIParams &params)
{
    if (!Utils::ForeignApps::pythonInfo().isValid())
        return nonstd::unexpected(APIError(APIErrorType::Conflict, tr("Python must be installed to use the Search Engine.")));

    const QString pattern = params[u"pattern"_s].trimmed();
    const QString category = params[u"category"_s].trimmed();
    const QStringList plugins = params[u"plugins"_s].split(u'|');

    QStringList pluginsToUse;
    if (plugins.size() == 1)
    {
        const QString pluginsLower = plugins[0].toLower();
        if (pluginsLower == u"all")
            pluginsToUse = SearchPluginManager::instance()->allPlugins();
        else if ((pluginsLower == u"enabled") || (pluginsLower == u"multi"))
            pluginsToUse = SearchPluginManager::instance()->enabledPlugins();
        else
            pluginsToUse << plugins;
    }
    else
    {
        pluginsToUse << plugins;
    }

    const auto startSearchResult = m_searchJobManager->startSearch(pattern, category, pluginsToUse);
    if (!startSearchResult)
        return nonstd::unexpected(APIError(APIErrorType::Conflict, startSearchResult.error()));

    const QJsonObject result = {{u"id"_s, *startSearchResult}};
    return makeAPIResult(result);
}

APIResultVariant SearchController::stopAction(const APIParams &params)
{
    const int id = params[u"id"_s].toInt();

    if (!m_searchJobManager->stopSearch(id))
        return nonstd::unexpected(APIError(APIErrorType::NotFound));

    return makeAPIResult(QString());
}

APIResultVariant SearchController::statusAction(const APIParams &params)
{
    const int id = params[u"id"_s].toInt();

    if (id != 0)
    {
        const auto jobInfo = m_searchJobManager->getJobInfo(id);
        if (!jobInfo)
            return nonstd::unexpected(APIError(APIErrorType::NotFound));

        const QJsonArray statusArray {jobInfoToJSON(*jobInfo)};
        return makeAPIResult(statusArray);
    }

    QJsonArray statusArray;
    for (const auto &jobInfo : asConst(m_searchJobManager->getAllJobInfos()))
        statusArray << jobInfoToJSON(jobInfo);

    return makeAPIResult(statusArray);
}

APIResultVariant SearchController::resultsAction(const APIParams &params)
{
    const int id = params[u"id"_s].toInt();
    int limit = params[u"limit"_s].toInt();
    int offset = params[u"offset"_s].toInt();

    const auto jobInfo = m_searchJobManager->getJobInfo(id);
    if (!jobInfo)
        return nonstd::unexpected(APIError(APIErrorType::NotFound));

    const QList<SearchResult> &searchResults = jobInfo->results;
    const qsizetype size = searchResults.size();

    if (offset > size)
        return nonstd::unexpected(APIError(APIErrorType::Conflict, tr("Offset is out of range")));

    // normalize values
    if (offset < 0)
        offset = size + offset;
    if (offset < 0)  // check again
        return nonstd::unexpected(APIError(APIErrorType::Conflict, tr("Offset is out of range")));
    if (limit <= 0)
        limit = -1;

    if ((limit > 0) || (offset > 0))
        return makeAPIResult(getResults(searchResults.mid(offset, limit), jobInfo->active, size));
    else
        return makeAPIResult(getResults(searchResults, jobInfo->active, size));
}

APIResultVariant SearchController::deleteAction(const APIParams &params)
{
    const int id = params[u"id"_s].toInt();

    if (!m_searchJobManager->deleteSearch(id))
        return nonstd::unexpected(APIError(APIErrorType::NotFound));

    return makeAPIResult(QString());
}

APIResultVariant SearchController::downloadTorrentAction(const APIParams &params)
{
    const QString torrentUrl = params[u"torrentUrl"_s];
    const QString pluginName = params[u"pluginName"_s];

    if (torrentUrl.startsWith(u"magnet:", Qt::CaseInsensitive))
    {
        app()->addTorrentManager()->addTorrent(torrentUrl);
    }
    else
    {
        SearchDownloadHandler *downloadHandler = SearchPluginManager::instance()->downloadTorrent(pluginName, torrentUrl);
        connect(downloadHandler, &SearchDownloadHandler::downloadFinished, this
            , [this, downloadHandler](const QString &source, [[maybe_unused]] const QString &errorMessage)
        {
            app()->addTorrentManager()->addTorrent(source);
            downloadHandler->deleteLater();
        });
    }

    return makeAPIResult(QString());
}

APIResultVariant SearchController::pluginsAction(const APIParams &)
{
    const QStringList allPlugins = SearchPluginManager::instance()->allPlugins();
    return makeAPIResult(getPluginsInfo(allPlugins));
}

APIResultVariant SearchController::installPluginAction(const APIParams &params)
{
    const QStringList sources = params[u"sources"_s].split(u'|');
    for (const QString &source : sources)
        SearchPluginManager::instance()->installPlugin(source);

    return makeAPIResult(QString());
}

APIResultVariant SearchController::uninstallPluginAction(const APIParams &params)
{
    const QStringList names = params[u"names"_s].split(u'|');
    for (const QString &name : names)
        SearchPluginManager::instance()->uninstallPlugin(name.trimmed());

    return makeAPIResult(QString());
}

APIResultVariant SearchController::enablePluginAction(const APIParams &params)
{
    const QStringList names = params[u"names"_s].split(u'|');
    const bool enable = Utils::String::parseBool(params[u"enable"_s].trimmed()).value_or(false);

    for (const QString &name : names)
        SearchPluginManager::instance()->enablePlugin(name.trimmed(), enable);

    return makeAPIResult(QString());
}

APIResultVariant SearchController::updatePluginsAction(const APIParams &)
{
    SearchPluginManager *const pluginManager = SearchPluginManager::instance();

    connect(pluginManager, &SearchPluginManager::checkForUpdatesFinished, this, &SearchController::checkForUpdatesFinished);
    connect(pluginManager, &SearchPluginManager::checkForUpdatesFailed, this, &SearchController::checkForUpdatesFailed);
    pluginManager->checkForUpdates();

    return makeAPIResult(QString());
}

void SearchController::checkForUpdatesFinished(const QHash<QString, SearchPluginVersion> &updateInfo)
{
    if (updateInfo.isEmpty())
    {
        LogMsg(tr("All plugins are already up to date."), Log::INFO);
        return;
    }

    LogMsg(tr("Updating %1 plugins").arg(updateInfo.size()), Log::INFO);

    SearchPluginManager *const pluginManager = SearchPluginManager::instance();
    for (const QString &pluginName : asConst(updateInfo.keys()))
    {
        LogMsg(tr("Updating plugin %1").arg(pluginName), Log::INFO);
        pluginManager->updatePlugin(pluginName);
    }
}

void SearchController::checkForUpdatesFailed(const QString &reason)
{
    LogMsg(tr("Failed to check for plugin updates: %1").arg(reason), Log::INFO);
}

/**
 * Returns the search results in JSON format.
 *
 * The return value is an object with a status and an array of dictionaries.
 * The dictionary keys are:
 *   - "fileName"
 *   - "fileUrl"
 *   - "fileSize"
 *   - "nbSeeders"
 *   - "nbLeechers"
 *   - "engineName"
 *   - "engineFullName"
 *   - "siteUrl"
 *   - "descrLink"
 *   - "pubDate"
 */
QJsonObject SearchController::getResults(const QList<SearchResult> &searchResults, const bool isSearchActive, const int totalResults) const
{
    QJsonArray searchResultsArray;
    for (const SearchResult &searchResult : searchResults)
    {
        searchResultsArray << QJsonObject
        {
            {u"fileName"_s, searchResult.fileName},
            {u"fileUrl"_s, searchResult.fileUrl},
            {u"fileSize"_s, searchResult.fileSize},
            {u"nbSeeders"_s, searchResult.nbSeeders},
            {u"nbLeechers"_s, searchResult.nbLeechers},
            {u"engineName"_s, searchResult.engineName},
            {u"engineFullName"_s, searchResult.engineFullName},
            {u"siteUrl"_s, searchResult.siteUrl},
            {u"descrLink"_s, searchResult.descrLink},
            {u"pubDate"_s, Utils::DateTime::toSecsSinceEpoch(searchResult.pubDate)}
        };
    }

    const QJsonObject result =
    {
        {u"status"_s, isSearchActive ? u"Running"_s : u"Stopped"_s},
        {u"results"_s, searchResultsArray},
        {u"total"_s, totalResults}
    };

    return result;
}

/**
 * Returns the search plugins in JSON format.
 *
 * The return value is an array of dictionaries.
 * The dictionary keys are:
 *   - "name"
 *   - "version"
 *   - "fullName"
 *   - "url"
 *   - "supportedCategories"
 *   - "iconPath"
 *   - "enabled"
 */
QJsonArray SearchController::getPluginsInfo(const QStringList &plugins) const
{
    QJsonArray pluginsArray;

    for (const QString &plugin : plugins)
    {
        const SearchPluginInfo *const pluginInfo = SearchPluginManager::instance()->pluginInfo(plugin);

        pluginsArray << QJsonObject
        {
            {u"name"_s, pluginInfo->name},
            {u"version"_s, pluginInfo->version.toString()},
            {u"fullName"_s, pluginInfo->fullName},
            {u"url"_s, pluginInfo->url},
            {u"supportedCategories"_s, getPluginCategories(pluginInfo->supportedCategories)},
            {u"enabled"_s, pluginInfo->enabled}
        };
    }

    return pluginsArray;
}
