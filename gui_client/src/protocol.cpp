/**
 * @file protocol.cpp
 * @brief Implementación de los parsers del protocolo TAP:
 *        interpretación de líneas `OK`/`ERR`/`EVT`, extracción del primer
 *        token, humanización de IDs y utilidades de JSON y `clave=valor`.
 */

#include "protocol.hpp"

#include <QJsonParseError>
#include <QStringList>

QString firstWord(const QString &text, QString *rest)
{
    const QString trimmed = text.trimmed();
    const int space = trimmed.indexOf(QLatin1Char(' '));

    if (space < 0)
    {
        if (rest)
            rest->clear();
        return trimmed;
    }
    if (rest)
        *rest = trimmed.mid(space + 1).trimmed();
    return trimmed.left(space);
}

Message parseMessage(const QString &line)
{
    Message m;
    QString rest;
    QString text;

    m.raw = line.trimmed();
    const QString word = firstWord(m.raw, &rest);
    if (word == QLatin1String("OK"))
    {
        m.kind = Message::Ok;
        m.body = rest;
    }
    else if (word == QLatin1String("ERR"))
    {
        m.kind = Message::Err;
        m.code = firstWord(rest, &text).toInt();
        m.error = text;
    }
    else if (word == QLatin1String("EVT"))
    {
        m.kind = Message::Evt;
        m.scope = firstWord(rest, &m.rest);
    }
    return m;
}

QString humanizeId(const QString &id)
{
    QString name = id.mid(id.lastIndexOf(QLatin1Char('.')) + 1);

    name.replace(QLatin1Char('_'), QLatin1Char(' '));
    if (!name.isEmpty())
        name[0] = name[0].toUpper();
    return name;
}

QJsonDocument parseJson(const QString &text)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &err);

    if (err.error != QJsonParseError::NoError)
        return QJsonDocument();
    return doc;
}

QString valueOf(const QString &text, const QString &key)
{
    const QString prefix = key + QLatin1Char('=');
    const QStringList tokens = text.split(QLatin1Char(' '));

    for (const QString &token : tokens)
    {
        if (token.startsWith(prefix))
            return token.mid(prefix.size());
    }
    return QString();
}
