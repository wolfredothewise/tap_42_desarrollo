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

class MainWindow : public QMainWindow
{
    Q_OBJECT

  public:
    enum Refresh
    {
        RefreshLook = 1,
        RefreshInventory = 2,
        RefreshQuests = 4,
        RefreshStatus = 8
    };

    explicit MainWindow(QWidget *parent = nullptr);

    void connectTo(const QString &host, quint16 port, const QString &name);

  public slots:
    void showConnectDialog();

  private slots:
    void onOpened();
    void onClosed();
    void onFailed(const QString &reason);
    void onGreeting();
    void onResponse(const TapConnection::Request &req, const Message &msg);
    void onEvent(const Message &msg);
    void pollStatus();
    void sendChat();
    void flushRefresh();

  private:
    QPushButton *makeButton(const QString &text, const QString &name,
                            const std::function<void()> &fn);
    QWidget *buildLeft();
    QWidget *buildCenter();
    QWidget *buildRight();
    void buildToolbar();
    void buildMenu();

    void run(const QString &command, const QString &tag);
    void requestRefresh(int flags);
    void sendConnect();
    void refreshAll();
    void setAuthed(bool authed);

    void logMsg(const QString &text, const QString &color = QString());
    void chatMsg(QTextBrowser *view, const QString &who, const QString &text,
                 const QString &color);
    void showError(const Message &msg, const TapConnection::Request &req);

    void applyLook(const QJsonObject &obj);
    void applyInventory(const QJsonArray &arr);
    void applyStatus(const QJsonObject &obj);
    void applyCombat(const QJsonObject &obj, const QString &tag);
    void applyQuest(const QJsonObject &obj);
    void applyQuests(const QJsonArray &arr);
    void applyWho(const Message &msg);
    void applyTalk(const QString &npc, const Message &msg);
    void applyGroup(const QString &tag, const Message &msg);

    void rebuildExits(const QJsonObject &exits);
    void refreshCounters();
    void setHp(int hp, int maxHp, const QString &status);
    void setGroup(const QString &name);
    void onRoomEvent(const QString &rest);
    void onGroupEvent(const QString &rest);

    QString itemLabel(const QString &id) const;
    QString npcLabel(const QString &id) const;
    QString selectedId(QListWidget *list) const;
    QString chosenItem(QListWidget *fallback);
    QString chosenNpc() const;

    TapConnection conn_;
    QTimer greetTimer_;
    QTimer pollTimer_;
    QTimer refreshTimer_;
    int refreshFlags_ = 0;
    QString host_;
    quint16 port_ = 0;
    QString me_;
    bool authed_ = false;
    bool connectSent_ = false;
    int ticks_ = 0;

    QString roomId_;
    QStringList players_;
    int serverCount_ = -1;
    QHash<QString, QString> itemNames_;
    QHash<QString, QString> npcNames_;
    QHash<QString, QString> npcRoles_;
    QString groupName_;
    QStringList groupMembers_;

    QWidget *central_ = nullptr;
    QLabel *title_ = nullptr;
    QTextBrowser *desc_ = nullptr;
    QLabel *counters_ = nullptr;
    QListWidget *playersList_ = nullptr;
    QWidget *exitsBox_ = nullptr;
    QGridLayout *exitsLayout_ = nullptr;
    QListWidget *itemsList_ = nullptr;
    QListWidget *npcList_ = nullptr;
    QListWidget *inventoryList_ = nullptr;
    QListWidget *questsList_ = nullptr;
    QTabWidget *chatTabs_ = nullptr;
    QTextBrowser *chatGlobal_ = nullptr;
    QTextBrowser *chatRoom_ = nullptr;
    QTextBrowser *chatGroup_ = nullptr;
    QComboBox *chatScope_ = nullptr;
    QLineEdit *chatInput_ = nullptr;
    QTextBrowser *log_ = nullptr;
    QTextBrowser *protocolLog_ = nullptr;
    QTextBrowser *dialogue_ = nullptr;
    QProgressBar *hpBar_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QLineEdit *itemField_ = nullptr;
    QLineEdit *groupField_ = nullptr;
    QLabel *groupLabel_ = nullptr;
    QToolBar *toolbar_ = nullptr;
    QAction *connectAction_ = nullptr;
    QAction *disconnectAction_ = nullptr;
};

#endif
