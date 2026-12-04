/**
 * @file handlers.cpp
 * @brief Handlers de #MainWindow que interpretan las respuestas `OK`/`ERR` y
 *        los eventos `EVT` del servidor y actualizan la interfaz en
 *        consecuencia (habitación, inventario, quests, chat, combate, grupo).
 */

#include <QComboBox>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QStatusBar>
#include <QTextBrowser>

#include "mainwindow.hpp"

namespace
{
const char *const colInfo = "#b0b0b0";
const char *const colGood = "#7fd18b";
const char *const colWarn = "#e0b050";
const char *const colBad = "#e06c6c";
const char *const colCombat = "#e08a5a";
const char *const colChat = "#6cc6e0";
const char *const colQuest = "#e6c84f";

/**
 * @brief Normaliza una lista JSON de entradas (items o NPCs) a IDs.
 *
 * Acepta tanto cadenas sueltas como objetos `{ "id": ..., "name": ... }`. Si
 * se pasa @p names, los nombres encontrados se añaden al mapa para cachearlos.
 *
 * @param v Valor JSON (se espera un array).
 * @param names Mapa opcional donde acumular `id → nombre`.
 * @return Lista de identificadores en el mismo orden que el array original.
 */
QStringList readEntries(const QJsonValue &v, QHash<QString, QString> *names)
{
    QStringList ids;

    for (const QJsonValue &e : v.toArray())
    {
        if (e.isString())
            ids << e.toString();
        else if (e.isObject())
        {
            const QJsonObject o = e.toObject();
            const QString id = o.value(QStringLiteral("id")).toString();

            if (id.isEmpty())
                continue;
            ids << id;
            if (names && o.contains(QStringLiteral("name")))
                names->insert(id, o.value(QStringLiteral("name")).toString());
        }
    }
    return ids;
}

/**
 * @brief Fusiona un objeto JSON `{id: nombre}` en el mapa de nombres.
 * @param v Valor JSON (se espera un objeto).
 * @param names Mapa destino.
 */
void mergeNames(const QJsonValue &v, QHash<QString, QString> *names)
{
    const QJsonObject obj = v.toObject();

    for (auto it = obj.begin(); it != obj.end(); ++it)
        names->insert(it.key(), it.value().toString());
}

/**
 * @brief Extrae la lista de nombres de jugadores de un array JSON.
 *
 * Admite tanto cadenas como objetos con la clave `name`.
 *
 * @param v Valor JSON (array).
 * @return Lista de nombres de jugador.
 */
QStringList readPlayers(const QJsonValue &v)
{
    QStringList out;

    for (const QJsonValue &e : v.toArray())
    {
        if (e.isString())
            out << e.toString();
        else if (e.isObject())
            out << e.toObject().value(QStringLiteral("name")).toString();
    }
    return out;
}

/**
 * @brief Capitaliza la primera letra de una cadena.
 * @param s Cadena de entrada (se devuelve por valor).
 * @return Cadena con la primera letra en mayúscula.
 */
QString capitalized(QString s)
{
    if (!s.isEmpty())
        s[0] = s[0].toUpper();
    return s;
}
} // namespace

void MainWindow::onResponse(const TapConnection::Request &req,
                            const Message &msg)
{
    const QString &tag = req.tag;
    const QJsonDocument doc = parseJson(msg.body);

    if (msg.kind == Message::Err)
        return showError(msg, req);
    if (tag == QLatin1String("connect"))
    {
        setAuthed(true);
        logMsg(QStringLiteral("Logged in as %1.").arg(me_), colGood);
        statusBar()->showMessage(QStringLiteral("Connected"), 4000);
        return refreshAll();
    }
    if (tag == QLatin1String("look") && doc.isObject())
        applyLook(doc.object());
    else if (tag == QLatin1String("inventory") && doc.isArray())
        applyInventory(doc.array());
    else if (tag == QLatin1String("status") && doc.isObject())
        applyStatus(doc.object());
    else if (tag == QLatin1String("attack") ||
             tag == QLatin1String("defend") || tag == QLatin1String("flee"))
        applyCombat(doc.object(), tag);
    else if (tag.startsWith(QLatin1String("quest:")) && doc.isObject())
        applyQuest(doc.object());
    else if (tag == QLatin1String("quests") && doc.isArray())
        applyQuests(doc.array());
    else if (tag == QLatin1String("who"))
        applyWho(msg);
    else if (tag.startsWith(QLatin1String("talk:")))
        applyTalk(tag.mid(5), msg);
    else if (tag.startsWith(QLatin1String("group:")))
        applyGroup(tag, msg);
    else if (tag == QLatin1String("quit"))
        conn_.disconnectFromServer();
    else if (tag == QLatin1String("move") || tag == QLatin1String("take") ||
             tag == QLatin1String("drop"))
    {
        const QString what =
            tag == QLatin1String("move")
                ? humanizeId(valueOf(msg.body, QStringLiteral("room")))
                : itemLabel(
                      valueOf(msg.body, tag == QLatin1String("take")
                                            ? QStringLiteral("taken")
                                            : QStringLiteral("dropped")));
        logMsg(QStringLiteral("%1: %2").arg(capitalized(tag), what), colGood);
        requestRefresh(RefreshLook);
        if (tag == QLatin1String("move"))
            dialogue_->clear();
        else
        {
            requestRefresh(RefreshInventory);
            requestRefresh(RefreshQuests);
        }
    }
}

void MainWindow::showError(const Message &msg,
                           const TapConnection::Request &req)
{
    const QString text = QStringLiteral("Error %1 %2 (%3)")
                             .arg(msg.code)
                             .arg(msg.error, req.command);

    logMsg(text, colBad);
    statusBar()->showMessage(text, 5000);
    if (req.tag == QLatin1String("connect"))
    {
        QMessageBox::warning(this, QStringLiteral("Cannot log in"),
                             QStringLiteral("The server refused the name "
                                            "'%1': %2")
                                 .arg(me_, msg.error));
        conn_.disconnectFromServer();
    }
}

void MainWindow::applyLook(const QJsonObject &obj)
{
    const QJsonObject room = obj.value(QStringLiteral("room")).toObject();
    const QStringList items =
        readEntries(obj.value(QStringLiteral("items")), &itemNames_);
    const QStringList npcs =
        readEntries(obj.value(QStringLiteral("npcs")), &npcNames_);

    mergeNames(obj.value(QStringLiteral("item_names")), &itemNames_);
    mergeNames(obj.value(QStringLiteral("npc_names")), &npcNames_);
    mergeNames(obj.value(QStringLiteral("npc_roles")), &npcRoles_);
    roomId_ = room.value(QStringLiteral("id")).toString();
    title_->setText(
        room.value(QStringLiteral("name")).toString(humanizeId(roomId_)));
    desc_->setPlainText(room.value(QStringLiteral("description")).toString());
    rebuildExits(room.value(QStringLiteral("exits")).toObject());
    players_ = readPlayers(obj.value(QStringLiteral("players")));
    itemsList_->clear();
    for (const QString &id : items)
    {
        auto *it = new QListWidgetItem(itemLabel(id), itemsList_);
        it->setData(Qt::UserRole, id);
        it->setToolTip(id);
    }
    npcList_->clear();
    for (const QString &id : npcs)
    {
        const QString role = npcRoles_.value(id);
        auto *it = new QListWidgetItem(
            role.isEmpty()
                ? npcLabel(id)
                : QStringLiteral("%1  [%2]").arg(npcLabel(id), role),
            npcList_);
        it->setData(Qt::UserRole, id);
        it->setToolTip(id);
        if (role == QLatin1String("enemy"))
            it->setForeground(QColor(colBad));
    }
    refreshCounters();
}

void MainWindow::rebuildExits(const QJsonObject &exits)
{
    static const QHash<QString, QPair<int, int>> positions = {
        {QStringLiteral("north"), {0, 1}}, {QStringLiteral("west"), {1, 0}},
        {QStringLiteral("east"), {1, 2}},  {QStringLiteral("south"), {2, 1}},
        {QStringLiteral("up"), {0, 2}},    {QStringLiteral("down"), {2, 2}}};
    int extra = 3;

    while (QLayoutItem *item = exitsLayout_->takeAt(0))
    {
        delete item->widget();
        delete item;
    }
    for (auto it = exits.begin(); it != exits.end(); ++it)
    {
        const QString dir = it.key();
        const QString target = it.value().toString();
        auto *button = new QPushButton(QStringLiteral("%1\n%2").arg(
            capitalized(dir), humanizeId(target)));
        const QPair<int, int> pos =
            positions.value(dir.toLower(), qMakePair(extra++, 0));

        button->setObjectName(QStringLiteral("exit_") + dir);
        button->setToolTip(QStringLiteral("MOVE ") + dir +
                           QStringLiteral(" -> ") + target);
        connect(button, &QPushButton::clicked, this,
                [this, dir]() {
                    run(QStringLiteral("MOVE ") + dir, QStringLiteral("move"));
                });
        exitsLayout_->addWidget(button, pos.first, pos.second);
    }
}

void MainWindow::refreshCounters()
{
    playersList_->clear();
    for (const QString &name : players_)
        playersList_->addItem(name == me_ ? name + QStringLiteral(" (you)")
                                          : name);
    counters_->setText(
        QStringLiteral("Players in room: %1   |   On server: %2")
            .arg(players_.size())
            .arg(serverCount_ < 0 ? QStringLiteral("?")
                                  : QString::number(serverCount_)));
}

void MainWindow::applyInventory(const QJsonArray &arr)
{
    QStringList ids;

    inventoryList_->clear();
    for (const QJsonValue &v : arr)
    {
        if (v.isString())
            ids << v.toString();
        else if (v.isObject())
            ids << v.toObject().value(QStringLiteral("id")).toString();
    }
    for (const QString &id : ids)
    {
        auto *it = new QListWidgetItem(itemLabel(id), inventoryList_);
        it->setData(Qt::UserRole, id);
        it->setToolTip(id);
    }
}

void MainWindow::setHp(int hp, int maxHp, const QString &status)
{
    const int top = maxHp > 0 ? maxHp : 100;
    const double ratio = static_cast<double>(hp) / top;
    const char *color = ratio > 0.6   ? "#3c9d5d"
                        : ratio > 0.3 ? "#c9962b"
                                      : "#c24b4b";

    hpBar_->setMaximum(top);
    hpBar_->setValue(qBound(0, hp, top));
    hpBar_->setFormat(QStringLiteral("HP %v / %m"));
    hpBar_->setStyleSheet(QStringLiteral("QProgressBar::chunk{background:%1;}"
                                         "QProgressBar{text-align:center;}")
                              .arg(QLatin1String(color)));
    statusLabel_->setText(QStringLiteral("State: ") + status);
}

void MainWindow::applyStatus(const QJsonObject &obj)
{
    setHp(obj.value(QStringLiteral("hp")).toInt(),
          obj.value(QStringLiteral("max_hp")).toInt(100),
          obj.value(QStringLiteral("status")).toString(QStringLiteral("?")));
}

void MainWindow::applyCombat(const QJsonObject &obj, const QString &tag)
{
    const QString status = obj.value(QStringLiteral("status")).toString();
    const QString target =
        npcLabel(obj.value(QStringLiteral("target")).toString());
    const int damage = obj.value(QStringLiteral("damage")).toInt();
    const int counter = obj.value(QStringLiteral("counter")).toInt();
    QString text;

    if (tag == QLatin1String("attack"))
        text = QStringLiteral("You hit %1 for %2 (its HP: %3).")
                   .arg(target)
                   .arg(damage)
                   .arg(obj.value(QStringLiteral("target_hp")).toInt());
    else
        text = QStringLiteral("You %1.").arg(
            tag == QLatin1String("flee") ? QStringLiteral("try to flee")
                                         : QStringLiteral("defend"));
    if (counter > 0)
        text += QStringLiteral(" %1 strikes back for %2.")
                    .arg(target)
                    .arg(counter);
    if (status == QLatin1String("victory"))
        text += QStringLiteral(" %1 is defeated!").arg(target);
    else if (status == QLatin1String("defeated"))
        text += QStringLiteral(" You fall and wake up at the spawn point.");
    else if (status == QLatin1String("fled"))
        text += QStringLiteral(" You escaped!");
    logMsg(text, colCombat);
    if (obj.contains(QStringLiteral("attacker_hp")))
        setHp(obj.value(QStringLiteral("attacker_hp")).toInt(),
              hpBar_->maximum(), status);
    if (status == QLatin1String("victory") ||
        status == QLatin1String("fled") || status == QLatin1String("defeated"))
        requestRefresh(RefreshLook);
    if (status == QLatin1String("defeated"))
        requestRefresh(RefreshStatus);
}

void MainWindow::applyQuest(const QJsonObject &obj)
{
    const QString status = obj.value(QStringLiteral("status")).toString();
    const QString text =
        QStringLiteral("Quest '%1' [%2] %3 - reward: %4")
            .arg(obj.value(QStringLiteral("description")).toString(), status,
                 obj.value(QStringLiteral("progress")).toString(),
                 itemLabel(obj.value(QStringLiteral("reward")).toString()));

    dialogue_->append(QStringLiteral("<span style='color:%1'>%2</span>")
                          .arg(colQuest, text.toHtmlEscaped()));
    logMsg(text, colQuest);
    requestRefresh(RefreshQuests);
    if (status == QLatin1String("completed"))
        requestRefresh(RefreshInventory);
}

void MainWindow::applyQuests(const QJsonArray &arr)
{
    questsList_->clear();
    for (const QJsonValue &v : arr)
    {
        const QJsonObject o = v.toObject();
        const QString status = o.value(QStringLiteral("status")).toString();
        const QString progress =
            o.value(QStringLiteral("progress")).toString();
        auto *it = new QListWidgetItem(
            QStringLiteral("%1 - %2 %3")
                .arg(
                    humanizeId(o.value(QStringLiteral("quest_id")).toString()),
                    status, progress)
                .trimmed(),
            questsList_);

        it->setToolTip(o.value(QStringLiteral("quest_id")).toString());
        if (status == QLatin1String("completed"))
            it->setForeground(QColor(colGood));
        else
            it->setForeground(QColor(colQuest));
    }
}

void MainWindow::applyWho(const Message &msg)
{
    const QJsonDocument doc = parseJson(msg.body);
    int count = -1;

    if (doc.isObject())
        count = doc.object().value(QStringLiteral("server")).toInt(-1);
    else
        count = valueOf(msg.body, QStringLiteral("players")).toInt();
    if (count >= 0)
        serverCount_ = count;
    refreshCounters();
}

void MainWindow::applyTalk(const QString &npc, const Message &msg)
{
    const QJsonDocument doc = parseJson(msg.body);
    QString text = msg.body;

    if (doc.isObject())
        text = doc.object().value(QStringLiteral("dialogue")).toString(text);
    dialogue_->append(
        QStringLiteral("<b style='color:%1'>%2</b>: %3")
            .arg(colQuest, npc.toHtmlEscaped(), text.toHtmlEscaped()));
    logMsg(QStringLiteral("%1 says: %2").arg(npc, text), colQuest);
}

void MainWindow::applyGroup(const QString &tag, const Message &msg)
{
    if (tag == QLatin1String("group:leave"))
        setGroup(QString());
    else if (tag == QLatin1String("group:invite"))
        logMsg(QStringLiteral("Invitation sent."), colGood);
    else
    {
        setGroup(valueOf(msg.body, QStringLiteral("group")));
        logMsg(QStringLiteral("Group: ") + groupName_, colGood);
    }
}

void MainWindow::setGroup(const QString &name)
{
    groupName_ = name;
    groupMembers_.clear();
    if (!name.isEmpty())
        groupMembers_ << me_;
    groupLabel_->setText(
        name.isEmpty()
            ? QStringLiteral("Not in a group")
            : QStringLiteral("Group: %1\nMembers: %2")
                  .arg(name, groupMembers_.join(QStringLiteral(", "))));
}

void MainWindow::onEvent(const Message &msg)
{
    QString data;
    QString type;

    if (msg.scope == QLatin1String("ROOM"))
        onRoomEvent(msg.rest);
    else if (msg.scope == QLatin1String("GROUP"))
        onGroupEvent(msg.rest);
    else if (msg.scope == QLatin1String("GLOBAL"))
    {
        type = firstWord(msg.rest, &data);
        const QString user = firstWord(data, &data);
        chatMsg(chatGlobal_, user, data, colChat);
    }
    else if (msg.scope == QLatin1String("STATS"))
    {
        const int n = valueOf(msg.rest, QStringLiteral("players")).toInt();
        serverCount_ = n;
        refreshCounters();
    }
    else if (msg.scope == QLatin1String("QUEST"))
    {
        logMsg(QStringLiteral("Quest update: ") + msg.rest, colQuest);
        requestRefresh(RefreshQuests);
    }
    else
        logMsg(msg.raw, colInfo);
}

void MainWindow::onRoomEvent(const QString &rest)
{
    QString data;
    QString sub;
    const QString type = firstWord(rest, &data);

    if (type == QLatin1String("PRESENCE"))
    {
        const QString what = firstWord(data, &sub);
        if (what == QLatin1String("ENTER") && !players_.contains(sub))
            players_ << sub;
        else if (what == QLatin1String("LEAVE"))
            players_.removeAll(sub);
        logMsg(QStringLiteral("%1 %2 the room.")
                   .arg(sub, what == "ENTER" ? QStringLiteral("enters")
                                             : QStringLiteral("leaves")),
               colInfo);
        refreshCounters();
    }
    else if (type == QLatin1String("CHAT"))
    {
        const QString user = firstWord(data, &sub);
        chatMsg(chatRoom_, user, sub, colChat);
    }
    else if (type == QLatin1String("ITEM"))
    {
        const QString what = firstWord(data, &sub);
        logMsg(QStringLiteral("%1 %2").arg(what.toLower(), sub), colInfo);
        requestRefresh(RefreshLook);
    }
    else if (type == QLatin1String("COMBAT"))
    {
        logMsg(QStringLiteral("[combat] ") + data, colCombat);
        if (data.startsWith(QLatin1String("VICTORY")) ||
            data.startsWith(QLatin1String("FLEE")) ||
            data.startsWith(QLatin1String("DEFEAT")))
            requestRefresh(RefreshLook);
    }
    else if (type == QLatin1String("NPC"))
        requestRefresh(RefreshLook);
    else
        logMsg(QStringLiteral("[room] ") + rest, colInfo);
}

void MainWindow::onGroupEvent(const QString &rest)
{
    QString data;
    const QString type = firstWord(rest, &data);

    if (type == QLatin1String("INVITE"))
    {
        auto *box = new QMessageBox(
            QMessageBox::Question, QStringLiteral("Group invitation"),
            QStringLiteral("%1 invited you to join their group.").arg(data),
            QMessageBox::Yes | QMessageBox::No, this);
        const QString leader = data;

        box->setObjectName(QStringLiteral("inviteBox"));
        box->setAttribute(Qt::WA_DeleteOnClose);
        groupField_->setText(leader);
        logMsg(QStringLiteral("Group invitation from %1.").arg(leader),
               colQuest);
        connect(box, &QMessageBox::finished, this,
                [this, leader](int r)
                {
                    if (r == QMessageBox::Yes)
                        run(QStringLiteral("GROUP JOIN ") + leader,
                            QStringLiteral("group:join"));
                });
        box->open();
    }
    else if (type == QLatin1String("CHAT"))
    {
        QString text;
        const QString user = firstWord(data, &text);
        chatMsg(chatGroup_, user, text, colGood);
    }
    else if (type == QLatin1String("JOIN") || type == QLatin1String("LEAVE"))
    {
        if (type == QLatin1String("JOIN") && !groupMembers_.contains(data))
            groupMembers_ << data;
        else if (type == QLatin1String("LEAVE"))
            groupMembers_.removeAll(data);
        logMsg(QStringLiteral("%1 %2 the group.")
                   .arg(data, type == "JOIN" ? QStringLiteral("joined")
                                             : QStringLiteral("left")),
               colGood);
        if (!groupName_.isEmpty())
            groupLabel_->setText(
                QStringLiteral("Group: %1\nMembers: %2")
                    .arg(groupName_,
                         groupMembers_.join(QStringLiteral(", "))));
    }
}
