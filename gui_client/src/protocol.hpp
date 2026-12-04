#ifndef PROTOCOL_HPP
#define PROTOCOL_HPP

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

/**
 * @brief Representa una línea del protocolo TAP ya interpretada.
 *
 * El protocolo distingue tres tipos de respuesta: confirmaciones (`OK`),
 * errores (`ERR`) y eventos asíncronos (`EVT`). Cualquier otra línea se
 * clasifica como #Other.
 */
struct Message
{
    /**
     * @brief Tipo de mensaje recibido del servidor.
     */
    enum Kind
    {
        Ok,    ///< Confirmación `OK <cuerpo>`.
        Err,   ///< Error `ERR <código> <descripción>`.
        Evt,   ///< Evento asíncrono `EVT <ámbito> <datos>`.
        Other  ///< Cualquier otra línea no reconocida.
    };

    Kind kind = Other;  ///< Tipo del mensaje.
    QString raw;        ///< Línea original recibida (recortada por los extremos).
    QString body;       ///< Cuerpo del mensaje (resto tras `OK`).
    int code = 0;       ///< Código de error (sólo para #Err).
    QString error;      ///< Texto descriptivo del error (sólo para #Err).
    QString scope;      ///< Ámbito del evento (sólo para #Evt).
    QString rest;       ///< Resto de datos del evento (sólo para #Evt).
};

/**
 * @brief Interpreta una línea del protocolo TAP.
 *
 * Determina el tipo de mensaje (`OK`, `ERR`, `EVT` u otro) y rellena los
 * campos correspondientes de la estructura resultante.
 *
 * @param line Línea de texto recibida del servidor (sin el `\n` final).
 * @return Estructura #Message con el tipo y los campos rellenados.
 */
Message parseMessage(const QString &line);

/**
 * @brief Separa la primera palabra de una cadena.
 *
 * Divide @p text por el primer espacio y devuelve la primera palabra. Si se
 * proporciona @p rest, se escribe en él el resto de la cadena ya recortada
 * (o una cadena vacía si no hay más texto).
 *
 * @param text Cadena a dividir.
 * @param rest Puntero opcional donde se almacena el resto de la cadena.
 * @return Primera palabra de @p text.
 */
QString firstWord(const QString &text, QString *rest);

/**
 * @brief Convierte un identificador interno en un nombre legible.
 *
 * Toma la parte final del identificador (después del último `.`), sustituye
 * los guiones bajos por espacios y capitaliza la primera letra.
 *
 * Ejemplo: `item.healing_herbs` → `Healing herbs`.
 *
 * @param id Identificador interno (por ejemplo `npc.blacksmith`).
 * @return Nombre legible del identificador.
 */
QString humanizeId(const QString &id);

/**
 * @brief Interpreta una cadena como documento JSON.
 *
 * @param text Cadena con contenido JSON.
 * @return Documento JSON válido, o un documento nulo si hubo un error de
 *         análisis.
 */
QJsonDocument parseJson(const QString &text);

/**
 * @brief Extrae el valor asociado a una clave en un texto `clave=valor`.
 *
 * Recorre los tokens separados por espacios buscando uno que comience por
 * `<key>=` y devuelve el valor asociado. Si la clave no aparece, se devuelve
 * una cadena vacía.
 *
 * @param text Texto donde buscar.
 * @param key Clave a localizar (sin el `=`).
 * @return Valor asociado a @p key, o una cadena vacía si no existe.
 */
QString valueOf(const QString &text, const QString &key);

#endif