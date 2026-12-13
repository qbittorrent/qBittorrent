/*
 * Bittorrent Client using Qt and libtorrent.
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

#include <QMessageBox>
#include <QPersistentModelIndex>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeView>

#include "base/global.h"
#include "base/logger.h"
#include "base/net/proxyconfigurationmanager.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/search/searchdownloadhandler.h"
#include "base/search/searchhandler.h"
#include "base/search/searchpluginmanager.h"
#include "base/settingsstorage.h"
#include "base/utils/foreignapps.h"
#include "base/utils/io.h"
#include "gui/search/searchjobwidget.h"
#include "gui/uithememanager.h"

class TestSearchJobWidget final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestSearchJobWidget)

public:
    TestSearchJobWidget() = default;

private slots:
    void initTestCase() const
    {
        QVERIFY(m_profile.isValid());
        Logger::initInstance();
        Profile::initInstance(Path(m_profile.path()), {}, false);
        SettingsStorage::initInstance();
        Preferences::initInstance();
        Net::ProxyConfigurationManager::initInstance();
        UIThemeManager::initInstance();
        SearchPluginManager::instance();

        const Path pluginPath = SearchPluginManager::pluginsLocation() / Path(u"testplugin.py"_s);
        QVERIFY(Utils::IO::saveToFile(pluginPath, QByteArrayLiteral(
            "class testplugin:\n"
            "    def download_torrent(self, url):\n"
            "        if url.endswith('/error'):\n"
            "            raise SystemExit('Connection closed')\n"
            "        print('invalid')\n")));
    }

    void cleanupTestCase() const
    {
        SearchPluginManager::freeInstance();
        UIThemeManager::freeInstance();
        Net::ProxyConfigurationManager::freeInstance();
        Preferences::freeInstance();
        SettingsStorage::freeInstance();
        Profile::freeInstance();
        Logger::freeInstance();
    }

    void testDownloadFailure_data() const
    {
        QTest::addColumn<QString>("fileUrl");
        QTest::addColumn<QString>("details");
        QTest::newRow("plugin error") << u"https://example.invalid/error"_s << u"Connection closed"_s;
        QTest::newRow("invalid output") << u"https://example.invalid/invalid"_s << QString();
    }

    void testDownloadFailure() const
    {
        if (!Utils::ForeignApps::pythonInfo().isSupportedVersion())
            QSKIP("A supported Python interpreter is required to run the test plugin.");

        QFETCH(const QString, fileUrl);
        QFETCH(const QString, details);

        SearchResult result;
        result.fileName = u"Alpha <b>Example</b>"_s;
        result.fileUrl = fileUrl;
        result.engineName = u"testplugin"_s;
        result.engineFullName = u"Test Engine"_s;
        SearchResult other = result;
        other.fileName = u"Beta"_s;
        SearchJobWidget widget {u"test"_s, {}, {other, result}, nullptr};
        widget.show();
        QTreeView *view = widget.findChild<QTreeView *>(u"resultsBrowser"_s);
        QVERIFY(view);
        view->sortByColumn(0, Qt::AscendingOrder);
        const QPersistentModelIndex index = view->model()->index(0, 0);
        QCOMPARE(index.data().toString(), result.fileName);
        const QVariant color = index.data(Qt::ForegroundRole);
        const QPoint pos = view->visualRect(index).center();
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, pos);
        QTest::mouseDClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, pos);
        QCOMPARE(index.data(Qt::ForegroundRole), color);
        view->sortByColumn(0, Qt::DescendingOrder);

        QTRY_VERIFY(widget.findChild<QMessageBox *>());
        const QMessageBox *warning = widget.findChild<QMessageBox *>();
        QVERIFY(warning->isVisible());
        QCOMPARE(warning->icon(), QMessageBox::Warning);
        QCOMPARE(warning->textFormat(), Qt::PlainText);
        QVERIFY(warning->text().contains(result.fileName));
        QVERIFY(warning->text().contains(result.engineFullName));
        QCOMPARE(warning->detailedText(), details);
        QCOMPARE(index.data(Qt::ForegroundRole), color);
    }

    void testMissingPython() const
    {
        Preferences::instance()->setPythonExecutablePath(Path(m_profile.filePath(u"missing"_s)));
        SearchDownloadHandler *handler = SearchPluginManager::instance()->downloadTorrent(
            u"testplugin"_s, u"https://example.invalid/"_s);
        QSignalSpy finished {handler, &SearchDownloadHandler::downloadFinished};
        Preferences::instance()->setPythonExecutablePath({});

        QTRY_COMPARE(finished.size(), 1);
        const auto &args = finished.constFirst();
        QVERIFY(args.at(0).toString().isEmpty());
        QVERIFY(!args.at(1).toString().isEmpty());
    }

private:
    QTemporaryDir m_profile;
};

QTEST_MAIN(TestSearchJobWidget)
#include "testsearchjobwidget.moc"
