#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QTcpSocket>
#include <QTextBrowser>
#include <QThread>
#include <functional>
#include <iostream>

#include "../src/mainwindow.hpp"

static int g_fail = 0;

static bool waitFor(const std::function<bool()> &pred, int ms = 4000)
{
    QElapsedTimer timer;

    timer.start();
    while (!pred() && timer.elapsed() < ms)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }
    return pred();
}

static void check(const char *name, bool ok)
{
    std::cout << (ok ? "PASS " : "FAIL ") << name << std::endl;
    if (!ok)
        g_fail++;
}

template <class T> static T *w(MainWindow &win, const char *name)
{
    return win.findChild<T *>(QString::fromLatin1(name));
}

static void click(MainWindow &win, const char *name)
{
    auto *button = w<QPushButton>(win, name);

    if (button)
        button->click();
    else
        check(name, false);
    waitFor([] { return false; }, 120);
}

static bool listHas(QListWidget *list, const QString &text)
{
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->text().contains(text))
            return true;
    return false;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    MainWindow win;
    QTcpSocket bob;
    QByteArray bobIn;
    const quint16 port = argc > 1 ? QString(argv[1]).toUShort() : 4343;

    win.resize(1380, 840);
    win.show();
    win.connectTo(QStringLiteral("127.0.0.1"), port,
                  QStringLiteral("guiuser"));
    check("login + initial LOOK",
          waitFor(
              [&]
              {
                  return w<QLabel>(win, "roomTitle")->text() ==
                         QLatin1String("Plaza Central");
              }));
    check("items listed with display name",
          listHas(w<QListWidget>(win, "itemsList"), QStringLiteral("Fuente")));
    check("npcs listed with role", listHas(w<QListWidget>(win, "npcList"),
                                           QStringLiteral("[dialogue]")));
    check("exit buttons built", w<QPushButton>(win, "exit_north") &&
                                    w<QPushButton>(win, "exit_west"));
    check("hp bar full", w<QProgressBar>(win, "hpBar")->value() == 100);
    win.grab().save(QStringLiteral("/tmp/gui_shot1.png"));

    bob.connectToHost(QStringLiteral("127.0.0.1"), port);
    bob.waitForConnected(2000);
    bob.write("CONNECT bob\n");
    check("presence counter updates with a 2nd player",
          waitFor(
              [&]
              {
                  return w<QLabel>(win, "counters")
                      ->text()
                      .contains(QStringLiteral("On server: 2"));
              }));
    check(
        "player list shows bob and me",
        waitFor([&]
                { return w<QListWidget>(win, "playersList")->count() == 2; }));
    bob.write("CHAT GLOBAL hi gui\n");
    check("global chat event shown in Global tab",
          waitFor(
              [&]
              {
                  return w<QTextBrowser>(win, "chatGlobal")
                      ->toPlainText()
                      .contains(QStringLiteral("hi gui"));
              }));
    bob.write("CHAT ROOM psst\n");
    check("room chat event shown in Room tab",
          waitFor(
              [&]
              {
                  return w<QTextBrowser>(win, "chatRoom")
                      ->toPlainText()
                      .contains(QStringLiteral("psst"));
              }));

    click(win, "exit_north");
    check("MOVE via exit button + auto LOOK",
          waitFor(
              [&]
              {
                  return w<QLabel>(win, "roomTitle")
                      ->text()
                      .contains(QStringLiteral("Taberna"));
              }));
    check(
        "player counter after leaving",
        waitFor([&]
                { return w<QListWidget>(win, "playersList")->count() == 1; }));
    auto *items = w<QListWidget>(win, "itemsList");
    check("item in tavern", listHas(items, QStringLiteral("Jarra")));
    items->setCurrentRow(0);
    click(win, "btnTake");
    check("TAKE updates inventory and room",
          waitFor(
              [&]
              {
                  return listHas(w<QListWidget>(win, "inventoryList"),
                                 QStringLiteral("Jarra")) &&
                         items->count() == 0;
              }));
    w<QLineEdit>(win, "itemField")->setText(QStringLiteral("Jarra de madera"));
    click(win, "btnDrop");
    check("DROP by display name",
          waitFor(
              [&]
              {
                  return w<QListWidget>(win, "inventoryList")->count() == 0 &&
                         items->count() == 1;
              }));
    w<QLineEdit>(win, "itemField")->setText(QStringLiteral("item.mug"));
    click(win, "btnTake");
    check("TAKE by id",
          waitFor(
              [&]
              { return w<QListWidget>(win, "inventoryList")->count() == 1; }));

    auto *npcs = w<QListWidget>(win, "npcList");
    npcs->setCurrentRow(0);
    click(win, "btnTalk");
    check("TALK shows dialogue",
          waitFor(
              [&]
              {
                  return w<QTextBrowser>(win, "dialogueView")
                      ->toPlainText()
                      .contains(QStringLiteral("hierbas"));
              }));
    if (!w<QTextBrowser>(win, "dialogueView")
             ->toPlainText()
             .contains(QStringLiteral("hierbas")))
        std::cout << w<QTextBrowser>(win, "protocolView")
                         ->toPlainText()
                         .right(700)
                         .toStdString()
                  << std::endl;
    click(win, "btnQuest");
    check(
        "QUEST registered in quest list",
        waitFor([&]
                { return w<QListWidget>(win, "questsList")->count() == 1; }));

    w<QComboBox>(win, "chatScope")->setCurrentText(QStringLiteral("ROOM"));
    w<QLineEdit>(win, "chatInput")->setText(QStringLiteral("hello room"));
    click(win, "btnSend");
    check("own room chat echoed",
          waitFor(
              [&]
              {
                  return w<QTextBrowser>(win, "chatRoom")
                      ->toPlainText()
                      .contains(QStringLiteral("hello room"));
              }));

    click(win, "btnGroupCreate");
    check("group created", waitFor(
                               [&]
                               {
                                   return w<QLabel>(win, "groupLabel")
                                       ->text()
                                       .contains(QStringLiteral("guiuser"));
                               }));
    w<QLineEdit>(win, "groupField")->setText(QStringLiteral("bob"));
    click(win, "btnGroupInvite");
    bob.write("GROUP JOIN guiuser\n");
    check("bob joining updates group members",
          waitFor(
              [&]
              {
                  return w<QLabel>(win, "groupLabel")
                      ->text()
                      .contains(QStringLiteral("bob"));
              }));
    bob.write("CHAT GROUP team\n");
    check("group chat shown in Group tab",
          waitFor(
              [&]
              {
                  return w<QTextBrowser>(win, "chatGroup")
                      ->toPlainText()
                      .contains(QStringLiteral("team"));
              }));

    click(win, "exit_south");
    waitFor(
        [&]
        {
            return w<QLabel>(win, "roomTitle")
                ->text()
                .contains(QStringLiteral("Plaza"));
        });
    click(win, "exit_east");
    check("reached alley with goblin",
          waitFor(
              [&]
              {
                  return listHas(w<QListWidget>(win, "npcList"),
                                 QStringLiteral("Goblin"));
              }));
    npcs->setCurrentRow(0);
    click(win, "btnAttack");
    check("ATTACK lowers hp and logs combat",
          waitFor(
              [&]
              {
                  return w<QProgressBar>(win, "hpBar")->value() < 100 &&
                         w<QTextBrowser>(win, "logView")
                             ->toPlainText()
                             .contains(QStringLiteral("You hit"));
              }));
    click(win, "btnDefend");
    for (int i = 0; i < 12 && w<QListWidget>(win, "npcList")->count() > 0; ++i)
    {
        npcs->setCurrentRow(0);
        click(win, "btnAttack");
    }
    check(
        "goblin defeated and room refreshed",
        waitFor([&] { return w<QListWidget>(win, "npcList")->count() == 0; }));
    win.grab().save(QStringLiteral("/tmp/gui_shot2.png"));
    click(win, "btnWho");
    click(win, "btnStatus");
    click(win, "btnQuests");
    check(
        "QUESTS list intact",
        waitFor([&]
                { return w<QListWidget>(win, "questsList")->count() >= 1; }));
    check("protocol view has traffic",
          w<QTextBrowser>(win, "protocolView")
              ->toPlainText()
              .contains(QStringLiteral("CHAT ROOM hello room")));
    click(win, "btnQuit");
    check("QUIT disables the UI",
          waitFor([&] { return !win.centralWidget()->isEnabled(); }));
    std::cout << (g_fail ? "SOME FAILED" : "ALL PASS") << std::endl;
    return g_fail ? 1 : 0;
}
