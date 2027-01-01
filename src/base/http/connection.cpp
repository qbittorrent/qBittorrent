/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2014-2027  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2018  Mike Tzou (Chocobo1)
 * Copyright (C) 2006  Ishan Arora and Christophe Dumez <chris@qbittorrent.org>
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

#include "connection.h"

#include <QMetaObject>
#include <QTcpSocket>

#include "constants.h"
#include "environment.h"
#include "irequesthandler.h"
#include "requestparser.h"

Http::Connection::Connection(QTcpSocket *socket, IRequestHandler *requestHandler, QObject *parent)
    : QObject(parent)
    , m_socket {socket}
    , m_requestHandler {requestHandler}
    , m_responseWriter {ResponseWriterImpl(socket)}
{
    Q_ASSERT(socket);
    Q_ASSERT(requestHandler);

    m_socket->setParent(this);
    connect(m_socket, &QAbstractSocket::disconnected, this, &Connection::closed);

    // reserve common size for requests, don't use the max allowed size which is too big for
    // memory constrained platforms
    m_receivedData.reserve(1024 * 1024);

    // reset timer when there are activity
    m_idleTimer.start();
    connect(m_socket, &QIODevice::readyRead, this, [this]
    {
        m_idleTimer.start();
        m_isReadyRead = true;
        read();
    });
    connect(m_socket, &QIODevice::bytesWritten, this, [this]
    {
        m_idleTimer.start();
    });

    connect(&m_responseWriter, &ResponseWriter::failed, m_socket, &QAbstractSocket::abort);
}

void Http::Connection::read()
{
    if (m_isProcessingRequest)
        return;

    m_isReadyRead = false;

    const qint64 bytesAvailable = m_socket->bytesAvailable();
    if (bytesAvailable > 0)
    {
        // reuse existing buffer and avoid unnecessary memory allocation/relocation
        const qsizetype previousSize = m_receivedData.size();
        m_receivedData.resize(previousSize + bytesAvailable);
        const qint64 bytesRead = m_socket->read((m_receivedData.data() + previousSize), bytesAvailable);
        if (bytesRead < 0) [[unlikely]]
        {
            m_socket->close();
            return;
        }

        if (bytesRead < bytesAvailable) [[unlikely]]
            m_receivedData.chop(bytesAvailable - bytesRead);
    }

    while (!m_receivedData.isEmpty() && !m_isProcessingRequest)
    {
        if (!processRequest())
            return;
    }
}

bool Http::Connection::processRequest()
{
    Q_ASSERT(!m_isProcessingRequest);
    if (m_isProcessingRequest) [[unlikely]]
        return false;

    const RequestParser::ParseResult result = RequestParser::parse(m_receivedData);
    switch (result.status)
    {
    case RequestParser::ParseStatus::OK:
        {
            m_receivedData.slice(result.frameSize);

            const Environment env {m_socket->localAddress(), m_socket->localPort(), m_socket->peerAddress(), m_socket->peerPort()};

            m_responseWriter.prepare(result.request);
            m_requestHandler->processRequest(result.request, env, m_responseWriter);
            if (!m_responseWriter.isFinished())
            {
                m_isProcessingRequest = true;
                // need to use `Qt::QueuedConnection` to avoid possible recursion
                const auto connectionType = static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::SingleShotConnection);
                connect(&m_responseWriter, &ResponseWriter::finished, this, [this]
                {
                    Q_ASSERT(m_isProcessingRequest);
                    if (!m_isProcessingRequest) [[unlikely]]
                        return;

                    m_isProcessingRequest = false;

                    while (!m_receivedData.isEmpty() && !m_isProcessingRequest)
                    {
                        // try to fetch next request
                        if (!processRequest())
                            return;
                    }

                    if (m_isReadyRead)
                        read();
                }, connectionType);
            }
        }
        return true;

    case RequestParser::ParseStatus::Incomplete:
        if (const long bufferLimit = RequestParser::MAX_CONTENT_SIZE * 1.1; m_receivedData.size() > bufferLimit)  // some margin for headers
        {
            qWarning("%s", qUtf8Printable(tr("Http request size exceeds limitation, closing socket. Limit: %1, IP: %2")
                    .arg(QString::number(bufferLimit), m_socket->peerAddress().toString())));

            abort({413, u"Payload Too Large"_s});
        }
        else if (m_isReadyRead)
        {
            // need to use `Qt::QueuedConnection` to avoid possible recursion
            QMetaObject::invokeMethod(this, &Connection::read, Qt::QueuedConnection);
        }
        break;

    case RequestParser::ParseStatus::BadMethod:
        qWarning("%s", qUtf8Printable(tr("Bad Http request method, closing socket. IP: %1. Method: \"%2\"")
                .arg(m_socket->peerAddress().toString(), result.request.method)));

        abort({501, u"Not Implemented"_s});
        break;

    case RequestParser::ParseStatus::BadRequest:
        qWarning("%s", qUtf8Printable(tr("Bad Http request, closing socket. IP: %1")
                .arg(m_socket->peerAddress().toString())));

        abort({400, u"Bad Request"_s});
        break;
    }

    return false;
}

void Http::Connection::abort(const ResponseStatus &responseStatus)
{
    ResponseWriterImpl(m_socket, {}).setResponse({.status = responseStatus, .headers = {{HEADER_CONNECTION, u"close"_s}}});
    m_socket->close();
}

bool Http::Connection::hasExpired(const qint64 timeout) const
{
    return !m_isProcessingRequest
        && (m_socket->bytesAvailable() == 0)
        && (m_socket->bytesToWrite() == 0)
        && m_idleTimer.hasExpired(timeout);
}
