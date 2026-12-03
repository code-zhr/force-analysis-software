#include "mainwindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("结构力学图片识别"));
    QApplication::setOrganizationName(QStringLiteral("RodStudio"));

    MainWindow window;
    window.show();
    return app.exec();
}
