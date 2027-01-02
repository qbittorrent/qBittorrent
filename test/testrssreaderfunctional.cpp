/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026 The qBittorrent project
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 2 or later.
 */

#include <algorithm>

#include <QAbstractTextDocumentLayout>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTemporaryDir>
#include <QTest>

#include "base/global.h"
#include "base/path.h"
#include "base/profile.h"
#include "gui/rss/htmlbrowser.h"

class TestRSSReaderFunctional final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestRSSReaderFunctional)

public:
    TestRSSReaderFunctional() = default;

private slots:
    void initTestCase()
    {
        QVERIFY(m_profileDir.isValid());
        Profile::initInstance(Path(m_profileDir.path()), u"rss-reader-test"_s, false);
    }

    void cleanupTestCase()
    {
        Profile::freeInstance();
    }

    void resolvesHtmlImageUrls()
    {
        HtmlBrowser browser;
        const QUrl base {u"https://example.invalid:8443/news/item.html"_s};
        browser.setHtml(u"<IMG SRC='pic/a.jpg'><img src=\"/root.jpg\"><img src=../parent.jpg>"
            u"<img src='//cdn.invalid/a.jpg'><img src='https://other.invalid/b.jpg'>"_s, base);
        browser.resize(600, 400);
        browser.show();
        browser.document()->documentLayout()->documentSize();
        const QList<QUrl> expected {
            QUrl(u"https://example.invalid:8443/news/pic/a.jpg"_s),
            QUrl(u"https://example.invalid:8443/root.jpg"_s),
            QUrl(u"https://example.invalid:8443/parent.jpg"_s),
            QUrl(u"https://cdn.invalid/a.jpg"_s),
            QUrl(u"https://other.invalid/b.jpg"_s)};
        const auto replies = browser.findChildren<QNetworkReply *>();
        QCOMPARE(replies.size(), expected.size());
        for (const QUrl &url : expected)
        {
            QVERIFY(std::ranges::any_of(replies, [&url](const QNetworkReply *reply)
            {
                return reply->request().url() == url;
            }));
        }
        QCOMPARE(browser.document()->baseUrl(), base);
        browser.setHtml(u"<p>Next article</p>"_s);
        QVERIFY(browser.document()->baseUrl().isEmpty());
    }

private:
    QTemporaryDir m_profileDir;
};

QTEST_MAIN(TestRSSReaderFunctional)
#include "testrssreaderfunctional.moc"
