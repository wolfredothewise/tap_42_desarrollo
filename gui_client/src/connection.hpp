#ifndef CONNECTION_HPP
#define CONNECTION_HPP

#include <QByteArray>
#include <QObject>
#include <QQueue>
#include <QTcpSocket>

#include "protocol.hpp"

class TapConnection : public QObject
{
    Q_OBJECT

  public:
    struct Request
    {
        QString command;
        QString tag;
    };

    explicit TapConnection(QObject *parent = nullptr);

    void connectToServer(const QString &host, quint16 port);
    void disconnectFromServer();
    bool isOpen() const;
    void send(const QString &command, const QString &tag);

  signals:
    void opened();
    void closed();
    void failed(const QString &reason);
    void greeting(const QString &line);
    void response(const TapConnection::Request &req, const Message &msg);
    void eventReceived(const Message &msg);
    void lineReceived(const QString &line);
    void lineSent(const QString &line);

  private slots:
    void onReadyRead();
    void onSocketError();
    void onDisconnected();

  private:
    void handleLine(const QString &line);

    QTcpSocket socket_;
    QByteArray buffer_;
    QQueue<Request> pending_;
};

#endif
