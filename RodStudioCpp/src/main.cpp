#include "window.h"
#include "displayformat.h"
#include <QApplication>
#include <QTimer>

int main(int argc,char*argv[]){
    QApplication app(argc,argv);
    QApplication::setOrganizationName("OpenMechanics");
#if RODSTUDIO_ENABLE_IMAGE_IMPORT
    QApplication::setApplicationName("RodStudioLocalSuite");
#else
    QApplication::setApplicationName("RodStudioCoreEdition");
#endif
    QApplication::setApplicationVersion("0.1.2");
    DisplayFormat::load();
    MainWindow window(app.arguments().contains("--fresh"));
    window.show();
    if(app.arguments().contains("--smoke-test"))QTimer::singleShot(1000,&app,&QApplication::quit);
    return app.exec();
}
