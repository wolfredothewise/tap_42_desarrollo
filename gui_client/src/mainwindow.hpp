#ifndef MAINWINDOW_HPP
#define MAINWINDOW_HPP

#include <QHash>
#include <QMainWindow>
#include <QStringList>
#include <QTimer>
#include <functional>

#include "connection.hpp"

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QTabWidget;
class QTextBrowser;
class QToolBar;
class QWidget;

/**
 * @brief Ventana principal del cliente TAP.
 *
 * Construye y gestiona toda la interfaz gráfica (habitación, chat,
 * inventario, estado, quests, grupo y logs) y actúa como coordinador entre
 * la interfaz y la conexión #TapConnection. Toda la interacción con el
 * servidor pasa por #run, que delega en #conn_ y etiqueta la petición para
 * que #onResponse sepa cómo interpretar la respuesta.
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

  public:
    /**
     * @brief Banderas usadas para agrupar refrescos pendientes.
     *
     * #requestRefresh acumula peticiones de refresco que se ejecutan juntas
     * en #flushRefresh para evitar ráfagas de comandos.
     */
    enum Refresh
    {
        RefreshLook = 1,      ///< Solicitar `LOOK` (habitación, items, NPCs).
        RefreshInventory = 2, ///< Solicitar `INVENTORY`.
        RefreshQuests = 4,    ///< Solicitar `QUESTS`.
        RefreshStatus = 8     ///< Solicitar `STATUS`.
    };

    /**
     * @brief Construye la ventana principal y toda la interfaz.
     * @param parent Widget padre (opcional).
     */
    explicit MainWindow(QWidget *parent = nullptr);

    /**
     * @brief Conecta al servidor TAP indicado con el nombre de usuario dado.
     *
     * Guarda los parámetros y delega la conexión en #conn_.
     *
     * @param host Nombre o IP del servidor.
     * @param port Puerto TCP del servidor.
     * @param name Nombre de usuario a usar al autenticarse.
     */
    void connectTo(const QString &host, quint16 port, const QString &name);

  public slots:
    /// Muestra el diálogo modal de conexión (host, puerto y usuario).
    void showConnectDialog();

  private slots:
    /// Slot invocado cuando el socket queda conectado; arranca el saludo.
    void onOpened();

    /// Slot invocado al desconectarse; detiene timers y desactiva la UI.
    void onClosed();

    /**
     * @brief Slot invocado ante un error de conexión.
     * @param reason Descripción textual del error.
     */
    void onFailed(const QString &reason);

    /// Slot invocado al recibir el saludo `hello` del servidor.
    void onGreeting();

    /**
     * @brief Procesa las respuestas `OK`/`ERR` del servidor.
     *
     * Según la etiqueta de la petición aplica los datos a la interfaz o
     * dispara nuevas acciones.
     *
     * @param req Petición original.
     * @param msg Respuesta interpretada.
     */
    void onResponse(const TapConnection::Request &req, const Message &msg);

    /**
     * @brief Procesa un evento asíncrono `EVT` y lo enruta a su handler.
     * @param msg Evento interpretado.
     */
    void onEvent(const Message &msg);

    /// Timer periódico que refresca `STATUS` (y `WHO` cada tercer tick).
    void pollStatus();

    /// Envía el contenido del campo de chat al ámbito seleccionado.
    void sendChat();

    /// Ejecuta los refrescos pendientes acumulados en #refreshFlags_.
    void flushRefresh();

  private:
    /**
     * @brief Crea un QPushButton conectado a una lambda.
     * @param text Texto visible del botón.
     * @param name `objectName` del botón (útil para tests/QSS).
     * @param fn Acción a ejecutar al pulsarlo.
     * @return Puntero al botón creado.
     */
    QPushButton *makeButton(const QString &text, const QString &name,
                            const std::function<void()> &fn);

    /// Construye el panel izquierdo (habitación, salidas, items, NPCs).
    QWidget *buildLeft();

    /// Construye el panel central (chat y pestañas de log).
    QWidget *buildCenter();

    /// Construye el panel derecho (estado, inventario, quests, grupo).
    QWidget *buildRight();

    /// Construye la barra de herramientas superior.
    void buildToolbar();

    /// Construye el menú de conexión.
    void buildMenu();

    /**
     * @brief Envía un comando al servidor con la etiqueta indicada.
     * @param command Comando TAP (sin salto de línea).
     * @param tag Etiqueta para #onResponse.
     */
    void run(const QString &command, const QString &tag);

    /**
     * @brief Acumula un refresco para ejecutarlo en el siguiente ciclo.
     * @param flags Combinación de valores de #Refresh.
     */
    void requestRefresh(int flags);

    /// Envía el comando `CONNECT <me_>` si aún no se ha enviado.
    void sendConnect();

    /// Lanza un refresco completo tras autenticarse.
    void refreshAll();

    /**
     * @brief Activa o desactiva la interfaz según el estado de autenticación.
     * @param authed `true` cuando el usuario está autenticado.
     */
    void setAuthed(bool authed);

    /**
     * @brief Añade una línea al log de juego con marca de tiempo.
     * @param text Texto del mensaje.
     * @param color Color HTML (por defecto gris informativo).
     */
    void logMsg(const QString &text, const QString &color = QString());

    /**
     * @brief Añade una línea de chat a una vista concreta.
     * @param view Vista destino.
     * @param who Nombre del emisor.
     * @param text Contenido del mensaje.
     * @param color Color HTML del mensaje.
     */
    void chatMsg(QTextBrowser *view, const QString &who, const QString &text,
                 const QString &color);

    /**
     * @brief Gestiona un mensaje de error `ERR` del servidor.
     * @param msg Mensaje de error interpretado.
     * @param req Petición que originó el error.
     */
    void showError(const Message &msg, const TapConnection::Request &req);

    /**
     * @brief Aplica la respuesta de `LOOK` a la interfaz.
     * @param obj Objeto JSON con la habitación, items, NPCs y jugadores.
     */
    void applyLook(const QJsonObject &obj);

    /**
     * @brief Rellena la lista de inventario.
     * @param arr Array JSON con los items (strings u objetos `{id,name}`).
     */
    void applyInventory(const QJsonArray &arr);

    /**
     * @brief Actualiza HP y estado del jugador.
     * @param obj Objeto JSON con `hp`, `max_hp` y `status`.
     */
    void applyStatus(const QJsonObject &obj);

    /**
     * @brief Procesa el resultado de una acción de combate.
     * @param obj Objeto JSON con el resultado (`status`, `damage`, etc.).
     * @param tag Etiqueta de la acción (`attack`, `defend` o `flee`).
     */
    void applyCombat(const QJsonObject &obj, const QString &tag);

    /**
     * @brief Muestra el resultado de una acción de quest.
     * @param obj Objeto JSON de la quest.
     */
    void applyQuest(const QJsonObject &obj);

    /**
     * @brief Rellena la lista de quests del jugador.
     * @param arr Array JSON de quests.
     */
    void applyQuests(const QJsonArray &arr);

    /**
     * @brief Aplica la respuesta de `WHO` a los contadores.
     * @param msg Mensaje interpretado con el recuento de jugadores.
     */
    void applyWho(const Message &msg);

    /**
     * @brief Muestra el diálogo de un NPC en el panel de diálogo.
     * @param npc Identificador o nombre del NPC.
     * @param msg Mensaje interpretado con el texto del diálogo.
     */
    void applyTalk(const QString &npc, const Message &msg);

    /**
     * @brief Aplica el resultado de una operación de grupo.
     * @param tag Etiqueta de la petición (`group:leave`, etc.).
     * @param msg Respuesta del servidor.
     */
    void applyGroup(const QString &tag, const Message &msg);

    /**
     * @brief Reconstruye los botones de salidas a partir del JSON `exits`.
     * @param exits Objeto JSON con pares `dirección → habitación destino`.
     */
    void rebuildExits(const QJsonObject &exits);

    /// Actualiza los contadores de jugadores en sala y en el servidor.
    void refreshCounters();

    /**
     * @brief Actualiza la barra de HP y la etiqueta de estado.
     * @param hp Puntos de vida actuales.
     * @param maxHp Puntos de vida máximos.
     * @param status Estado textual del jugador.
     */
    void setHp(int hp, int maxHp, const QString &status);

    /**
     * @brief Actualiza la información del grupo actual.
     * @param name Nombre del grupo (cadena vacía para "sin grupo").
     */
    void setGroup(const QString &name);

    /**
     * @brief Procesa un evento `EVT ROOM ...`.
     * @param rest Resto de la línea con los datos del evento.
     */
    void onRoomEvent(const QString &rest);

    /**
     * @brief Procesa un evento `EVT GROUP ...`.
     * @param rest Resto de la línea con los datos del evento.
     */
    void onGroupEvent(const QString &rest);

    /**
     * @brief Devuelve el nombre legible de un item.
     * @param id Identificador interno.
     * @return Nombre registrado o su versión humanizada.
     */
    QString itemLabel(const QString &id) const;

    /**
     * @brief Devuelve el nombre legible de un NPC.
     * @param id Identificador interno.
     * @return Nombre registrado o su versión humanizada.
     */
    QString npcLabel(const QString &id) const;

    /**
     * @brief Devuelve el ID asociado al item seleccionado en una lista.
     * @param list Lista a consultar.
     * @return ID del item actual o cadena vacía.
     */
    QString selectedId(QListWidget *list) const;

    /**
     * @brief Devuelve el item elegido por el usuario.
     *
     * Prioriza el texto introducido en #itemField_; si está vacío, cae al
     * elemento seleccionado en @p fallback.
     *
     * @param fallback Lista a consultar cuando el campo está vacío.
     * @return Identificador o nombre del item elegido.
     */
    QString chosenItem(QListWidget *fallback);

    /**
     * @brief Devuelve el NPC seleccionado (o el único si sólo hay uno).
     * @return Identificador del NPC o cadena vacía.
     */
    QString chosenNpc() const;

    TapConnection conn_;       ///< Conexión TCP con el servidor.
    QTimer greetTimer_;        ///< Timer de cortesía antes de enviar `CONNECT`.
    QTimer pollTimer_;         ///< Timer de sondeo periódico.
    QTimer refreshTimer_;      ///< Timer que agrupa peticiones de refresco.
    int refreshFlags_ = 0;     ///< Banderas de #Refresh pendientes.
    QString host_;             ///< Último host utilizado.
    quint16 port_ = 0;         ///< Último puerto utilizado.
    QString me_;               ///< Nombre de usuario del jugador local.
    bool authed_ = false;      ///< `true` si ya se ha completado el login.
    bool connectSent_ = false; ///< `true` si ya se envió el comando `CONNECT`.
    int ticks_ = 0;            ///< Contador de ticks del sondeo periódico.

    QString roomId_;                   ///< ID de la habitación actual.
    QStringList players_;              ///< Jugadores presentes en la sala.
    int serverCount_ = -1;             ///< Jugadores en el servidor (-1 = desconocido).
    QHash<QString, QString> itemNames_;///< Caché de nombres legibles de items.
    QHash<QString, QString> npcNames_; ///< Caché de nombres legibles de NPCs.
    QHash<QString, QString> npcRoles_; ///< Roles de NPCs (p. ej. `enemy`).
    QString groupName_;                ///< Nombre del grupo actual.
    QStringList groupMembers_;         ///< Miembros conocidos del grupo.

    QWidget *central_ = nullptr;          ///< Widget central de la ventana.
    QLabel *title_ = nullptr;             ///< Título de la habitación.
    QTextBrowser *desc_ = nullptr;        ///< Descripción de la habitación.
    QLabel *counters_ = nullptr;          ///< Contadores de jugadores.
    QListWidget *playersList_ = nullptr;  ///< Lista de jugadores en la sala.
    QWidget *exitsBox_ = nullptr;         ///< Contenedor de los botones de salida.
    QGridLayout *exitsLayout_ = nullptr;  ///< Layout de las salidas.
    QListWidget *itemsList_ = nullptr;    ///< Items presentes en la sala.
    QListWidget *npcList_ = nullptr;      ///< NPCs presentes en la sala.
    QListWidget *inventoryList_ = nullptr;///< Inventario del jugador.
    QListWidget *questsList_ = nullptr;   ///< Quests del jugador.
    QTabWidget *chatTabs_ = nullptr;      ///< Pestañas de chat.
    QTextBrowser *chatGlobal_ = nullptr;  ///< Vista del chat global.
    QTextBrowser *chatRoom_ = nullptr;    ///< Vista del chat de sala.
    QTextBrowser *chatGroup_ = nullptr;   ///< Vista del chat de grupo.
    QComboBox *chatScope_ = nullptr;      ///< Ámbito del chat a enviar.
    QLineEdit *chatInput_ = nullptr;      ///< Campo de entrada del chat.
    QTextBrowser *log_ = nullptr;         ///< Log de juego.
    QTextBrowser *protocolLog_ = nullptr; ///< Log del protocolo (líneas crudas).
    QTextBrowser *dialogue_ = nullptr;    ///< Diálogo con NPCs.
    QProgressBar *hpBar_ = nullptr;       ///< Barra de HP.
    QLabel *statusLabel_ = nullptr;       ///< Etiqueta de estado del jugador.
    QLineEdit *itemField_ = nullptr;      ///< Campo para escribir items por ID/nombre.
    QLineEdit *groupField_ = nullptr;     ///< Campo para nombres de jugador/grupo.
    QLabel *groupLabel_ = nullptr;        ///< Etiqueta con el estado del grupo.
    QToolBar *toolbar_ = nullptr;         ///< Barra de herramientas superior.
    QAction *connectAction_ = nullptr;    ///< Acción "Connect...".
    QAction *disconnectAction_ = nullptr; ///< Acción "Disconnect".
};

#endif