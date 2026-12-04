/**
 * @file main.cpp
 * @brief Punto de entrada del cliente TAP: crea QApplication, aplica el tema
 *        oscuro estilo Fusion y muestra #MainWindow, conectando
 *        automáticamente si se pasan host/puerto/usuario por línea de
 *        comandos.
 */

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QStringList>
#include <QTimer>

#include "mainwindow.hpp"

/**
 * @brief Aplica el tema oscuro de la aplicación.
 *
 * Configura el estilo `Fusion` y una QPalette con colores oscuros usados en
 * toda la interfaz.
 *
 * @param app Instancia de QApplication a configurar.
 */
static void applyTheme(QApplication &app)
{
    QPalette p;

    app.setStyle(QStringLiteral("Fusion"));
    p.setColor(QPalette::Window, QColor(37, 37, 41));
    p.setColor(QPalette::WindowText, QColor(225, 225, 225));
    p.setColor(QPalette::Base, QColor(24, 24, 27));
    p.setColor(QPalette::AlternateBase, QColor(37, 37, 41));
    p.setColor(QPalette::Text, QColor(225, 225, 225));
    p.setColor(QPalette::Button, QColor(52, 52, 58));
    p.setColor(QPalette::ButtonText, QColor(225, 225, 225));
    p.setColor(QPalette::Highlight, QColor(46, 125, 90));
    p.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    p.setColor(QPalette::ToolTipBase, QColor(52, 52, 58));
    p.setColor(QPalette::ToolTipText, QColor(225, 225, 225));
    p.setColor(QPalette::Disabled, QPalette::ButtonText,
               QColor(120, 120, 120));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(120, 120, 120));
    app.setPalette(p);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    MainWindow window;
    QStringList args;

    applyTheme(app);
    args = app.arguments();
    window.show();
    if (args.size() >= 4)
        window.connectTo(args[1], args[2].toUShort(), args[3]);
    else
        QTimer::singleShot(0, &window, &MainWindow::showConnectDialog);
    return app.exec();
}
