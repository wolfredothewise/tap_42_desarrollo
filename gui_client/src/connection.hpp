#ifndef CONNECTION_HPP
#define CONNECTION_HPP

#include <QByteArray>
#include <QObject>
#include <QQueue>
#include <QTcpSocket>

#include "protocol.hpp"

/**
 * @brief Canal TCP con el servidor TAP.
 *
 * Encapsula un QTcpSocket, gestiona el buffering de líneas entrantes,
 * empareja las respuestas con las peticiones pendientes y reemite los
 * eventos recibidos como señales Qt. Toda la comunicación sigue el
 * protocolo TAP descrito en protocol.hpp.
 *
 * La clase es puramente asíncrona: el usuario llama a #send y escucha las
 * señales #response, #eventReceived, #greeting, #opened, #closed, #failed,
 * #lineSent y #lineReceived.
 */
class TapConnection : public QObject
{
    Q_OBJECT

  public:
    /**
     * @brief Petición pendiente de respuesta por parte del servidor.
     *
     * Cada llamada a #send guarda un #Request en una cola interna; cuando
     * llega una respuesta `OK`/`ERR` se emite la señal #response junto con
     * la petición que la originó, de forma que el cliente pueda asociarla
     * con su comando.
     */
    struct Request
    {
        QString command;  ///< Comando tal y como se envió al servidor.
        QString tag;      ///< Etiqueta libre definida por el cliente.
    };

    /**
     * @brief Construye la conexión y enlaza las señales del socket.
     * @param parent Objeto padre de Qt (opcional).
     */
    explicit TapConnection(QObject *parent = nullptr);

    /**
     * @brief Inicia la conexión TCP con el servidor indicado.
     *
     * Limpia los buffers y la cola de peticiones pendientes y aborta
     * cualquier conexión anterior antes de lanzar la nueva.
     *
     * @param host Nombre o dirección del servidor.
     * @param port Puerto TCP del servidor.
     */
    void connectToServer(const QString &host, quint16 port);

    /**
     * @brief Solicita el cierre ordenado de la conexión.
     *
     * Emite #closed cuando el socket termina la desconexión.
     */
    void disconnectFromServer();

    /**
     * @brief Indica si el socket está conectado en este momento.
     * @return `true` si el estado es QAbstractSocket::ConnectedState.
     */
    bool isOpen() const;

    /**
     * @brief Envía un comando al servidor y registra la petición.
     *
     * Los caracteres `\n` y `\r` se sustituyen por espacios para no romper
     * el protocolo de líneas; se eliminan los espacios sobrantes y se añade
     * un salto de línea final. La petición se encola para emparejarla con la
     * próxima respuesta `OK`/`ERR`.
     *
     * @param command Comando a enviar (sin salto de línea).
     * @param tag Etiqueta libre que se devolverá junto con la respuesta.
     */
    void send(const QString &command, const QString &tag);

  signals:
    /// Emitida cuando el socket TCP queda conectado.
    void opened();

    /// Emitida cuando el socket se ha desconectado del servidor.
    void closed();

    /**
     * @brief Emitida ante un error de socket.
     * @param reason Descripción textual del error.
     */
    void failed(const QString &reason);

    /**
     * @brief Emitida cuando llega una línea `hello` antes de autenticarse.
     * @param line Línea completa del saludo del servidor.
     */
    void greeting(const QString &line);

    /**
     * @brief Emitida al recibir una respuesta `OK`/`ERR`.
     * @param req Petición que originó la respuesta.
     * @param msg Mensaje ya interpretado.
     */
    void response(const TapConnection::Request &req, const Message &msg);

    /**
     * @brief Emitida al recibir un evento asíncrono `EVT`.
     * @param msg Evento ya interpretado (scope y rest rellenos).
     */
    void eventReceived(const Message &msg);

    /**
     * @brief Emitida por cada línea completa recibida del servidor.
     * @param line Línea recibida (sin el salto de línea).
     */
    void lineReceived(const QString &line);

    /**
     * @brief Emitida por cada línea completa enviada al servidor.
     * @param line Línea enviada (sin el salto de línea).
     */
    void lineSent(const QString &line);

  private slots:
    /**
     * @brief Slot invocado cuando hay datos disponibles en el socket.
     *
     * Acumula los bytes en el buffer interno, extrae líneas completas y las
     * pasa a #handleLine. Si el buffer supera 4 MiB sin encontrar saltos de
     * línea, se descarta para evitar un crecimiento descontrolado.
     */
    void onReadyRead();

    /// Slot invocado ante un error del socket; reemite #failed.
    void onSocketError();

    /// Slot invocado al desconectarse; vacía la cola y reemite #closed.
    void onDisconnected();

  private:
    /**
     * @brief Procesa una línea completa y emite las señales adecuadas.
     *
     * Empareja las respuestas con las peticiones pendientes de la cola y
     * distingue entre saludo inicial, respuestas, eventos y mensajes
     * desconocidos.
     *
     * @param line Línea recibida (sin `\n` ni `\r`).
     */
    void handleLine(const QString &line);

    QTcpSocket socket_;       ///< Socket TCP subyacente.
    QByteArray buffer_;       ///< Buffer de datos entrantes sin procesar.
    QQueue<Request> pending_; ///< Cola FIFO de peticiones pendientes de respuesta.
};

#endif