#include "mainwindow.h"
#include <QApplication>

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Qt 5 on Wayland logs harmless warnings (ibus, popups); prefer XWayland.
    // Native Wayland is still available with "-platform wayland".
    const QByteArray platform = qgetenv("QT_QPA_PLATFORM");
    if (platform.isEmpty() || platform.startsWith("wayland"))
        qputenv("QT_QPA_PLATFORM", "xcb;wayland");
#endif

    QApplication a(argc, argv);
    MainWindow w;
    w.show();
    return a.exec();
}
