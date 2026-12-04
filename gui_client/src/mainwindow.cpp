/**
 * @file mainwindow.cpp
 * @brief Construcción de la interfaz (paneles izquierdo, central y derecho,
 *        toolbar y menú) y lógica de estado general de #MainWindow.
 */

#include "mainwindow.hpp"

#include <QAction>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFont>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QToolBar>
#include <QVBoxLayout>

namespace
{
const char *const colInfo = "#b0b0b0";
const char *const colGood = "#7fd18b";
const char *const colWarn = "#e0b050";
const char *const colBad = "#e06c6c";

/**
 * @brief Crea un QTextBrowser de sólo lectura con fuente monoespaciada.
 * @param name `objectName` del widget.
 * @return Vista configurada y lista para usarse.
 */
QTextBrowser *makeView(const QString &name)
{
    auto *view = new QTextBrowser;

    view->setObjectName(name);
    view->setOpenLinks(false);
    view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    return view;
}

/**
 * @brief Crea un QListWidget con `objectName` y altura máxima opcional.
 * @param name `objectName` del widget.
 * @param maxHeight Altura máxima en píxeles (0 = sin límite).
 * @return Lista configurada.
 */
QListWidget *makeList(const QString &name, int maxHeight = 0)
{
    auto *list = new QListWidget;

    list->setObjectName(name);
    if (maxHeight > 0)
        list->setMaximumHeight(maxHeight);
    return list;
}
} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    auto *split = new QSplitter(Qt::Horizontal);
    auto *layout = new QHBoxLayout;

    setWindowTitle(QStringLiteral("TAP - The Answer Protocol"));
    resize(1380, 840);
    central_ = new QWidget;
    split->addWidget(buildLeft());
    split->addWidget(buildCenter());
    split->addWidget(buildRight());
    split->setStretchFactor(1, 1);
    split->setSizes({330, 640, 380});
    layout->addWidget(split);
    central_->setLayout(layout);
    setCentralWidget(central_);
    buildMenu();
    buildToolbar();
    greetTimer_.setSingleShot(true);
    greetTimer_.setInterval(1500);
    pollTimer_.setInterval(5000);
    refreshTimer_.setSingleShot(true);
    refreshTimer_.setInterval(150);
    connect(&greetTimer_, &QTimer::timeout, this, &MainWindow::sendConnect);
    connect(&pollTimer_, &QTimer::timeout, this, &MainWindow::pollStatus);
    connect(&refreshTimer_, &QTimer::timeout, this, &MainWindow::flushRefresh);
    connect(&conn_, &TapConnection::opened, this, &MainWindow::onOpened);
    connect(&conn_, &TapConnection::closed, this, &MainWindow::onClosed);
    connect(&conn_, &TapConnection::failed, this, &MainWindow::onFailed);
    connect(&conn_, &TapConnection::greeting, this, &MainWindow::onGreeting);
    connect(&conn_, &TapConnection::response, this, &MainWindow::onResponse);
    connect(&conn_, &TapConnection::eventReceived, this, &MainWindow::onEvent);
    connect(&conn_, &TapConnection::lineSent, this,
            [this](const QString &l) {
                protocolLog_->append(QStringLiteral("&rarr; ") +
                                     l.toHtmlEscaped());
            });
    connect(&conn_, &TapConnection::lineReceived, this,
            [this](const QString &l) {
                protocolLog_->append(QStringLiteral("&larr; ") +
                                     l.toHtmlEscaped());
            });
    setAuthed(false);
    statusBar()->showMessage(QStringLiteral("Not connected"));
}

QPushButton *MainWindow::makeButton(const QString &text, const QString &name,
                                    const std::function<void()> &fn)
{
    auto *button = new QPushButton(text);

    button->setObjectName(name);
    connect(button, &QPushButton::clicked, this, [fn]() { fn(); });
    return button;
}

QWidget *MainWindow::buildLeft()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *room = new QGroupBox(QStringLiteral("Room"));
    auto *rv = new QVBoxLayout(room);
    auto *move = new QGroupBox(QStringLiteral("MOVE"));
    auto *mv = new QVBoxLayout(move);
    auto *items = new QGroupBox(QStringLiteral("Items here"));
    auto *iv = new QVBoxLayout(items);
    auto *npcs = new QGroupBox(QStringLiteral("NPCs here"));
    auto *nv = new QVBoxLayout(npcs);
    auto *nb = new QHBoxLayout;
    QFont font;

    title_ = new QLabel;
    title_->setObjectName(QStringLiteral("roomTitle"));
    title_->setWordWrap(true);
    font = title_->font();
    font.setBold(true);
    font.setPointSize(font.pointSize() + 3);
    title_->setFont(font);
    desc_ = makeView(QStringLiteral("roomDesc"));
    desc_->setMaximumHeight(110);
    counters_ = new QLabel;
    counters_->setObjectName(QStringLiteral("counters"));
    playersList_ = makeList(QStringLiteral("playersList"), 80);
    rv->addWidget(title_);
    rv->addWidget(desc_);
    rv->addWidget(counters_);
    rv->addWidget(playersList_);
    exitsBox_ = new QWidget;
    exitsLayout_ = new QGridLayout(exitsBox_);
    mv->addWidget(exitsBox_);
    itemsList_ = makeList(QStringLiteral("itemsList"));
    iv->addWidget(itemsList_);
    npcList_ = makeList(QStringLiteral("npcList"));
    nv->addWidget(npcList_);
    nb->addWidget(makeButton(QStringLiteral("TALK"), QStringLiteral("btnTalk"),
                             [this]()
                             {
                                 const QString npc = chosenNpc();
                                 if (!npc.isEmpty())
                                     run(QStringLiteral("TALK ") + npc,
                                         QStringLiteral("talk:") +
                                             npcLabel(npc));
                             }));
    nb->addWidget(makeButton(
        QStringLiteral("ATTACK"), QStringLiteral("btnAttack"),
        [this]()
        {
            const QString npc = chosenNpc();
            if (!npc.isEmpty())
                run(QStringLiteral("ATTACK ") + npc, QStringLiteral("attack"));
        }));
    nb->addWidget(makeButton(QStringLiteral("QUEST"),
                             QStringLiteral("btnQuest"),
                             [this]()
                             {
                                 const QString npc = chosenNpc();
                                 if (!npc.isEmpty())
                                     run(QStringLiteral("QUEST ") + npc,
                                         QStringLiteral("quest:") + npc);
                             }));
    nv->addLayout(nb);
    v->addWidget(room);
    v->addWidget(move);
    v->addWidget(items, 1);
    v->addWidget(npcs, 1);
    connect(itemsList_, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *it)
            {
                run(QStringLiteral("TAKE ") +
                        it->data(Qt::UserRole).toString(),
                    QStringLiteral("take"));
            });
    return w;
}

QWidget *MainWindow::buildCenter()
{
    auto *split = new QSplitter(Qt::Vertical);
    auto *chatBox = new QGroupBox(QStringLiteral("Chat"));
    auto *cv = new QVBoxLayout(chatBox);
    auto *row = new QHBoxLayout;
    auto *logTabs = new QTabWidget;

    chatTabs_ = new QTabWidget;
    chatTabs_->setObjectName(QStringLiteral("chatTabs"));
    chatGlobal_ = makeView(QStringLiteral("chatGlobal"));
    chatRoom_ = makeView(QStringLiteral("chatRoom"));
    chatGroup_ = makeView(QStringLiteral("chatGroup"));
    chatTabs_->addTab(chatGlobal_, QStringLiteral("Global"));
    chatTabs_->addTab(chatRoom_, QStringLiteral("Room"));
    chatTabs_->addTab(chatGroup_, QStringLiteral("Group"));
    chatScope_ = new QComboBox;
    chatScope_->setObjectName(QStringLiteral("chatScope"));
    chatScope_->addItems({QStringLiteral("GLOBAL"), QStringLiteral("ROOM"),
                          QStringLiteral("GROUP")});
    chatInput_ = new QLineEdit;
    chatInput_->setObjectName(QStringLiteral("chatInput"));
    chatInput_->setPlaceholderText(QStringLiteral("Type a message..."));
    row->addWidget(chatScope_);
    row->addWidget(chatInput_, 1);
    row->addWidget(makeButton(QStringLiteral("Send"),
                              QStringLiteral("btnSend"),
                              [this]() { sendChat(); }));
    cv->addWidget(chatTabs_, 1);
    cv->addLayout(row);
    log_ = makeView(QStringLiteral("logView"));
    protocolLog_ = makeView(QStringLiteral("protocolView"));
    logTabs->addTab(log_, QStringLiteral("Game log"));
    logTabs->addTab(protocolLog_, QStringLiteral("Protocol"));
    split->addWidget(chatBox);
    split->addWidget(logTabs);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    connect(chatInput_, &QLineEdit::returnPressed, this,
            &MainWindow::sendChat);
    connect(chatScope_, &QComboBox::currentIndexChanged, chatTabs_,
            &QTabWidget::setCurrentIndex);
    return split;
}

QWidget *MainWindow::buildRight()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *status = new QGroupBox(QStringLiteral("Status"));
    auto *sv = new QVBoxLayout(status);
    auto *sb = new QHBoxLayout;
    auto *inv = new QGroupBox(QStringLiteral("Inventory"));
    auto *iv = new QVBoxLayout(inv);
    auto *act = new QGroupBox(QStringLiteral("Item (ID or name)"));
    auto *av = new QVBoxLayout(act);
    auto *ab = new QHBoxLayout;
    auto *dlg = new QGroupBox(QStringLiteral("Dialogue"));
    auto *dv = new QVBoxLayout(dlg);
    auto *quests = new QGroupBox(QStringLiteral("Quests"));
    auto *qv = new QVBoxLayout(quests);
    auto *group = new QGroupBox(QStringLiteral("Group"));
    auto *gv = new QVBoxLayout(group);
    auto *gb = new QGridLayout;

    hpBar_ = new QProgressBar;
    hpBar_->setObjectName(QStringLiteral("hpBar"));
    statusLabel_ = new QLabel(QStringLiteral("-"));
    statusLabel_->setObjectName(QStringLiteral("statusLabel"));
    sb->addWidget(makeButton(
        QStringLiteral("STATUS"), QStringLiteral("btnStatusPanel"), [this]()
        { run(QStringLiteral("STATUS"), QStringLiteral("status")); }));
    sb->addWidget(makeButton(
        QStringLiteral("DEFEND"), QStringLiteral("btnDefend"), [this]()
        { run(QStringLiteral("DEFEND"), QStringLiteral("defend")); }));
    sb->addWidget(
        makeButton(QStringLiteral("FLEE"), QStringLiteral("btnFlee"), [this]()
                   { run(QStringLiteral("FLEE"), QStringLiteral("flee")); }));
    sv->addWidget(hpBar_);
    sv->addWidget(statusLabel_);
    sv->addLayout(sb);
    inventoryList_ = makeList(QStringLiteral("inventoryList"));
    iv->addWidget(inventoryList_);
    itemField_ = new QLineEdit;
    itemField_->setObjectName(QStringLiteral("itemField"));
    itemField_->setPlaceholderText(
        QStringLiteral("item.herbs  /  Healing Herbs"));
    ab->addWidget(makeButton(
        QStringLiteral("TAKE"), QStringLiteral("btnTake"),
        [this]()
        {
            const QString it = chosenItem(itemsList_);
            if (it.isEmpty())
                return logMsg(QStringLiteral("Select an item or type its "
                                             "ID/name."),
                              colWarn);
            run(QStringLiteral("TAKE ") + it, QStringLiteral("take"));
        }));
    ab->addWidget(makeButton(
        QStringLiteral("DROP"), QStringLiteral("btnDrop"),
        [this]()
        {
            const QString it = chosenItem(inventoryList_);
            if (it.isEmpty())
                return logMsg(QStringLiteral("Select an inventory item or type"
                                             " its ID/name."),
                              colWarn);
            run(QStringLiteral("DROP ") + it, QStringLiteral("drop"));
        }));
    av->addWidget(itemField_);
    av->addLayout(ab);
    dialogue_ = makeView(QStringLiteral("dialogueView"));
    dialogue_->setMaximumHeight(120);
    dv->addWidget(dialogue_);
    questsList_ = makeList(QStringLiteral("questsList"), 110);
    qv->addWidget(questsList_);
    qv->addWidget(makeButton(
        QStringLiteral("QUESTS"), QStringLiteral("btnQuestsPanel"), [this]()
        { run(QStringLiteral("QUESTS"), QStringLiteral("quests")); }));
    groupLabel_ = new QLabel(QStringLiteral("Not in a group"));
    groupLabel_->setObjectName(QStringLiteral("groupLabel"));
    groupLabel_->setWordWrap(true);
    groupField_ = new QLineEdit;
    groupField_->setObjectName(QStringLiteral("groupField"));
    groupField_->setPlaceholderText(QStringLiteral("player / leader name"));
    gb->addWidget(makeButton(QStringLiteral("CREATE"),
                             QStringLiteral("btnGroupCreate"),
                             [this]() {
                                 run(QStringLiteral("GROUP CREATE"),
                                     QStringLiteral("group:create"));
                             }),
                  0, 0);
    gb->addWidget(makeButton(QStringLiteral("INVITE"),
                             QStringLiteral("btnGroupInvite"),
                             [this]()
                             {
                                 run(QStringLiteral("GROUP INVITE ") +
                                         groupField_->text().trimmed(),
                                     QStringLiteral("group:invite"));
                             }),
                  0, 1);
    gb->addWidget(makeButton(QStringLiteral("JOIN"),
                             QStringLiteral("btnGroupJoin"),
                             [this]()
                             {
                                 run(QStringLiteral("GROUP JOIN ") +
                                         groupField_->text().trimmed(),
                                     QStringLiteral("group:join"));
                             }),
                  1, 0);
    gb->addWidget(makeButton(QStringLiteral("LEAVE"),
                             QStringLiteral("btnGroupLeave"),
                             [this]() {
                                 run(QStringLiteral("GROUP LEAVE"),
                                     QStringLiteral("group:leave"));
                             }),
                  1, 1);
    gv->addWidget(groupLabel_);
    gv->addWidget(groupField_);
    gv->addLayout(gb);
    v->addWidget(status);
    v->addWidget(inv, 1);
    v->addWidget(act);
    v->addWidget(dlg);
    v->addWidget(quests);
    v->addWidget(group);
    connect(inventoryList_, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *it)
            {
                run(QStringLiteral("DROP ") +
                        it->data(Qt::UserRole).toString(),
                    QStringLiteral("drop"));
            });
    return w;
}

void MainWindow::buildToolbar()
{
    toolbar_ = addToolBar(QStringLiteral("Actions"));
    toolbar_->setMovable(false);
    toolbar_->addWidget(
        makeButton(QStringLiteral("LOOK"), QStringLiteral("btnLook"), [this]()
                   { run(QStringLiteral("LOOK"), QStringLiteral("look")); }));
    toolbar_->addWidget(makeButton(
        QStringLiteral("INVENTORY"), QStringLiteral("btnInventory"), [this]()
        { run(QStringLiteral("INVENTORY"), QStringLiteral("inventory")); }));
    toolbar_->addWidget(makeButton(
        QStringLiteral("STATUS"), QStringLiteral("btnStatus"), [this]()
        { run(QStringLiteral("STATUS"), QStringLiteral("status")); }));
    toolbar_->addWidget(makeButton(
        QStringLiteral("QUESTS"), QStringLiteral("btnQuests"), [this]()
        { run(QStringLiteral("QUESTS"), QStringLiteral("quests")); }));
    toolbar_->addWidget(
        makeButton(QStringLiteral("WHO"), QStringLiteral("btnWho"), [this]()
                   { run(QStringLiteral("WHO"), QStringLiteral("who")); }));
    toolbar_->addWidget(
        makeButton(QStringLiteral("QUIT"), QStringLiteral("btnQuit"), [this]()
                   { run(QStringLiteral("QUIT"), QStringLiteral("quit")); }));
}

void MainWindow::buildMenu()
{
    QMenu *menu = menuBar()->addMenu(QStringLiteral("&Connection"));

    connectAction_ = menu->addAction(QStringLiteral("&Connect..."));
    disconnectAction_ = menu->addAction(QStringLiteral("&Disconnect"));
    menu->addSeparator();
    menu->addAction(QStringLiteral("&Exit"), this, &QWidget::close);
    connect(connectAction_, &QAction::triggered, this,
            &MainWindow::showConnectDialog);
    connect(disconnectAction_, &QAction::triggered, this,
            [this]() { conn_.disconnectFromServer(); });
}

void MainWindow::showConnectDialog()
{
    QDialog dlg(this);
    QFormLayout form(&dlg);
    QLineEdit host(host_.isEmpty() ? QStringLiteral("127.0.0.1") : host_);
    QSpinBox port;
    QLineEdit name(me_);
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

    port.setRange(1, 65535);
    port.setValue(port_ ? port_ : 4242);
    name.setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("[^\\s]{1,32}")), &name));
    dlg.setWindowTitle(QStringLiteral("Connect to a TAP server"));
    form.addRow(QStringLiteral("Host"), &host);
    form.addRow(QStringLiteral("Port"), &port);
    form.addRow(QStringLiteral("Username"), &name);
    form.addRow(&buttons);
    connect(&buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() == QDialog::Accepted && !name.text().trimmed().isEmpty())
        connectTo(host.text().trimmed(), static_cast<quint16>(port.value()),
                  name.text().trimmed());
}

void MainWindow::connectTo(const QString &host, quint16 port,
                           const QString &name)
{
    host_ = host;
    port_ = port;
    me_ = name;
    connectSent_ = false;
    logMsg(QStringLiteral("Connecting to %1:%2 ...").arg(host).arg(port));
    statusBar()->showMessage(QStringLiteral("Connecting..."));
    conn_.connectToServer(host, port);
}

void MainWindow::onOpened()
{
    connectSent_ = false;
    logMsg(QStringLiteral("TCP connection established."), colGood);
    disconnectAction_->setEnabled(true);
    greetTimer_.start();
}

void MainWindow::onGreeting()
{
    logMsg(QStringLiteral("Server greeting received."), colInfo);
    sendConnect();
}

void MainWindow::sendConnect()
{
    if (connectSent_ || !conn_.isOpen())
        return;
    connectSent_ = true;
    greetTimer_.stop();
    run(QStringLiteral("CONNECT ") + me_, QStringLiteral("connect"));
}

void MainWindow::onClosed()
{
    greetTimer_.stop();
    pollTimer_.stop();
    refreshTimer_.stop();
    setAuthed(false);
    logMsg(QStringLiteral("Disconnected from server."), colWarn);
    statusBar()->showMessage(QStringLiteral("Not connected"));
}

void MainWindow::onFailed(const QString &reason)
{
    logMsg(QStringLiteral("Connection error: ") + reason, colBad);
    statusBar()->showMessage(reason, 6000);
}

void MainWindow::setAuthed(bool authed)
{
    authed_ = authed;
    central_->setEnabled(authed);
    toolbar_->setEnabled(authed);
    connectAction_->setEnabled(!authed);
    disconnectAction_->setEnabled(conn_.isOpen());
    if (authed)
        setWindowTitle(
            QStringLiteral("TAP - %1@%2:%3").arg(me_, host_).arg(port_));
    else
        setWindowTitle(QStringLiteral("TAP - The Answer Protocol"));
}

void MainWindow::refreshAll()
{
    run(QStringLiteral("LOOK"), QStringLiteral("look"));
    run(QStringLiteral("INVENTORY"), QStringLiteral("inventory"));
    run(QStringLiteral("STATUS"), QStringLiteral("status"));
    run(QStringLiteral("WHO"), QStringLiteral("who"));
    run(QStringLiteral("QUESTS"), QStringLiteral("quests"));
    ticks_ = 0;
    pollTimer_.start();
}

void MainWindow::pollStatus()
{
    if (!authed_)
        return;
    run(QStringLiteral("STATUS"), QStringLiteral("status"));
    if (++ticks_ % 3 == 0)
        run(QStringLiteral("WHO"), QStringLiteral("who"));
}

void MainWindow::run(const QString &command, const QString &tag)
{
    conn_.send(command, tag);
}

void MainWindow::requestRefresh(int flags)
{
    refreshFlags_ |= flags;
    if (!refreshTimer_.isActive())
        refreshTimer_.start();
}

void MainWindow::flushRefresh()
{
    const int flags = refreshFlags_;

    refreshFlags_ = 0;
    if (!authed_)
        return;
    if (flags & RefreshLook)
        run(QStringLiteral("LOOK"), QStringLiteral("look"));
    if (flags & RefreshInventory)
        run(QStringLiteral("INVENTORY"), QStringLiteral("inventory"));
    if (flags & RefreshQuests)
        run(QStringLiteral("QUESTS"), QStringLiteral("quests"));
    if (flags & RefreshStatus)
        run(QStringLiteral("STATUS"), QStringLiteral("status"));
}

void MainWindow::sendChat()
{
    const QString text = chatInput_->text().trimmed();

    if (text.isEmpty())
        return;
    run(QStringLiteral("CHAT %1 %2").arg(chatScope_->currentText(), text),
        QStringLiteral("chat"));
    chatInput_->clear();
}

void MainWindow::logMsg(const QString &text, const QString &color)
{
    const QString stamp =
        QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));

    log_->append(QStringLiteral("<span style='color:%1'>[%2] %3</span>")
                     .arg(color.isEmpty() ? QString(colInfo) : color, stamp,
                          text.toHtmlEscaped()));
}

void MainWindow::chatMsg(QTextBrowser *view, const QString &who,
                         const QString &text, const QString &color)
{
    const QString stamp =
        QDateTime::currentDateTime().toString(QStringLiteral("HH:mm"));

    view->append(
        QStringLiteral("<span style='color:%1'>[%2] <b>%3</b>: "
                       "%4</span>")
            .arg(color, stamp, who.toHtmlEscaped(), text.toHtmlEscaped()));
}

QString MainWindow::itemLabel(const QString &id) const
{
    return itemNames_.value(id, humanizeId(id));
}

QString MainWindow::npcLabel(const QString &id) const
{
    return npcNames_.value(id, humanizeId(id));
}

QString MainWindow::selectedId(QListWidget *list) const
{
    const QListWidgetItem *item = list->currentItem();

    return item ? item->data(Qt::UserRole).toString() : QString();
}

QString MainWindow::chosenItem(QListWidget *fallback)
{
    const QString typed = itemField_->text().trimmed();

    if (!typed.isEmpty())
    {
        itemField_->clear();
        return typed;
    }
    return selectedId(fallback);
}

QString MainWindow::chosenNpc() const
{
    const QString id = selectedId(npcList_);

    if (!id.isEmpty())
        return id;
    if (npcList_->count() == 1)
        return npcList_->item(0)->data(Qt::UserRole).toString();
    return QString();
}
