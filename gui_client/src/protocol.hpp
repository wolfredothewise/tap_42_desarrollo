#ifndef PROTOCOL_HPP
#define PROTOCOL_HPP

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

struct Message
{
    enum Kind
    {
        Ok,
        Err,
        Evt,
        Other
    };

    Kind kind = Other;
    QString raw;
    QString body;
    int code = 0;
    QString error;
    QString scope;
    QString rest;
};

Message parseMessage(const QString &line);
QString firstWord(const QString &text, QString *rest);
QString humanizeId(const QString &id);
QJsonDocument parseJson(const QString &text);
QString valueOf(const QString &text, const QString &key);

#endif
