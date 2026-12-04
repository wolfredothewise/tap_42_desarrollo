/**
 * @file connection.cpp
 * @brief Implementación de #TapConnection: gestión del socket TCP, buffering
 *        de líneas entrantes, encolado FIFO de peticiones pendientes y
 *        emparejamiento de respuestas con su petición original.
 */

#include "connection.hpp"

namespace
{
const int maxBuffer = 4 * 1024 * 1024;
}

TapConnection::TapConnection(QObject *parent) : QObject(parent)
{
    connect(&socket_, &QTcpSocket::connected, this, &TapConnection::opened);
    connect(&socket_, &QTcpSocket::readyRead, this,
            &TapConnection::onReadyRead);
    connect(&socket_, &QTcpSocket::disconnected, this,
            &TapConnection::onDisconnected);
    connect(&socket_, &QAbstractSocket::errorOccurred, this,
            &TapConnection::onSocketError);
}

void TapConnection::connectToServer(const QString &host, quint16 port)
{
    buffer_.clear();
    pending_.clear();
    socket_.abort();
    socket_.connectToHost(host, port);
}

void TapConnection::disconnectFromServer()
{
    socket_.disconnectFromHost();
}

bool TapConnection::isOpen() const
{
    return socket_.state() == QAbstractSocket::ConnectedState;
}

void TapConnection::send(const QString &command, const QString &tag)
{
    QString clean = command;

    if (!isOpen())
        return;
    clean.replace(QLatin1Char('\n'), QLatin1Char(' '));
    clean.replace(QLatin1Char('\r'), QLatin1Char(' '));
    clean = clean.trimmed();
    socket_.write(clean.toUtf8() + '\n');
    pending_.enqueue({clean, tag});
    emit lineSent(clean);
}

void TapConnection::onReadyRead()
{
    int nl;

    buffer_ += socket_.readAll();
    while ((nl = buffer_.indexOf('\n')) >= 0)
    {
        QByteArray raw = buffer_.left(nl);
        buffer_.remove(0, nl + 1);
        if (raw.endsWith('\r'))
            raw.chop(1);
        handleLine(QString::fromUtf8(raw));
    }
    if (buffer_.size() > maxBuffer)
        buffer_.clear();
}

void TapConnection::handleLine(const QString &line)
{
    const Message msg = parseMessage(line);

    emit lineReceived(line);
    if (msg.kind == Message::Evt)
        return emit eventReceived(msg);
    if (msg.kind == Message::Other)
        return;
    if (pending_.isEmpty() && msg.body.startsWith(QLatin1String("hello")))
        return emit greeting(line);
    if (pending_.isEmpty())
        return emit response(Request{QString(), QStringLiteral("none")}, msg);
    emit response(pending_.dequeue(), msg);
}

void TapConnection::onSocketError()
{
    emit failed(socket_.errorString());
}

void TapConnection::onDisconnected()
{
    pending_.clear();
    emit closed();
}
