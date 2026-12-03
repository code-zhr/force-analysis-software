#include "imageimportdialog.h"
#include "shear.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QDialogButtonBox>
#include <QTimer>
#include <QPlainTextEdit>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QDir>
#include <iostream>
#include <functional>
#include <cmath>

namespace {
void require(bool yes,const char *why){if(!yes)throw std::runtime_error(why);}
bool wait(const std::function<bool()> &done,int ms=30000){QElapsedTimer timer;timer.start();while(timer.elapsed()<ms){QApplication::processEvents();if(done())return true;QThread::msleep(5);}return false;}
void setChoice(QTableWidget *table,int row,int column,const QString &data){auto *box=qobject_cast<QComboBox*>(table->cellWidget(row,column));require(box!=nullptr,"missing combo");const int index=box->findData(data);require(index>=0,"missing choice");box->setCurrentIndex(index);}
}
int main(int argc,char **argv){QApplication app(argc,argv);QCoreApplication::setOrganizationName("RodSuiteTests");QCoreApplication::setApplicationName("image_import");QStandardPaths::setTestModeEnabled(true);
    try{
    require(argc>=3,"suite root and CLI required");QTemporaryDir output;require(output.isValid(),"temporary directory failed");qputenv("RODSTUDIO_RESULTS_DIR",output.path().toUtf8());
    QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,output.path()+"/settings");
    const QString root=QString::fromLocal8Bit(argv[1]),cli=QString::fromLocal8Bit(argv[2]);
    const auto image=output.path()+"/图像 with spaces.jpg";require(QFile::copy(root+"/ImageRecognition/samples/sample_01_simply_supported.jpg",image),"copy image failed");
    // Fast mode must ignore Python entirely and use the current sibling CLI,
    // not the obsolete cached CLI from an older installation.
    QSettings().setValue("imageImport/cli",output.path()+"/missing-cli.exe");
    qputenv("RODSTUDIO_PYTHON",(output.path()+"/missing-python.exe").toUtf8());
    ImageImportDialog dialog;dialog.show();dialog.findChild<QLineEdit*>("imagePath")->setText(image);
    require(!dialog.findChild<QLineEdit*>("pythonPath")&&!dialog.findChild<QLineEdit*>("recognitionCli")&&!dialog.findChild<QLineEdit*>("environmentPythonPath"),"path fields leaked into the main dialog");
    auto *mode=dialog.findChild<QComboBox*>("ocrMode");require(mode&&mode->count()==3,"expected fusion, V0.3 and Tesseract modes");
    require(mode->currentData().toString()=="fusion","new installations should default to multi-engine fusion");
    mode->setCurrentIndex(mode->findData("tesseract"));
    require(QSettings().value("imageImport/ocrMode").toString()=="tesseract","OCR preference not saved");
    auto *run=dialog.findChild<QPushButton*>("startRecognition");auto *import=dialog.findChild<QPushButton*>("importReviewedModel");auto *confirm=dialog.findChild<QCheckBox*>("confirmImageReview");
    auto *members=dialog.findChild<QTableWidget*>("reviewMembers");auto *nodes=dialog.findChild<QTableWidget*>("reviewNodes");auto *loads=dialog.findChild<QTableWidget*>("reviewLoads");
    run->click();require(wait([&]{return run->isEnabled();}),"real recognition timed out");require(members->rowCount()>=1&&nodes->rowCount()==members->rowCount()+1,"real recognition did not populate review");require(!import->isEnabled(),"unconfirmed import enabled");
    for(int i=0;i<members->rowCount();++i)members->item(i,3)->setText("2");
    for(int i=0;i<nodes->rowCount();++i)setChoice(nodes,i,2,i==0?"pin":i==nodes->rowCount()-1?"roller":"");
    for(int i=0;i<loads->rowCount();++i)loads->item(i,0)->setCheckState(Qt::Unchecked);
    // User edits are intentional test input, not asserted recognition truth.
    dialog.findChild<QPushButton*>("addImageLoad")->click();const int row=loads->rowCount()-1;loads->item(row,3)->setText("N2");loads->item(row,4)->setText("10");setChoice(loads,row,5,"down");
    confirm->setChecked(true);require(import->isEnabled(),"confirmed import disabled");members->item(0,3)->setText("3");require(!confirm->isChecked()&&!import->isEnabled(),"editing retained stale confirmation");members->item(0,3)->setText("2");
    confirm->setChecked(true);setChoice(loads,row,5,"up");require(!confirm->isChecked(),"direction edit retained stale confirmation");setChoice(loads,row,5,"down");confirm->setChecked(true);
    dialog.grab().save(root+"/verification/image_import_dialog.png");
    import->click();require(dialog.result()==QDialog::Accepted,"review import failed");auto m=dialog.importedModel();require(m.loads.size()==1&&m.loads[0].fy==-10,"edited loads not imported");
    QFile file(dialog.resultPath());require(file.open(QIODevice::ReadOnly),"reviewed model missing");require(Model::fromJson(QJsonDocument::fromJson(file.readAll()).object()).toJson()==m.toJson(),"saved project does not roundtrip");
    const auto solved=ShearSolver::calculate(m,m.nodes.first().p,m.nodes.last().p);double reactions=0;for(const auto &r:solved.reactions)reactions+=r.force.y();require(std::abs(reactions-10)<1e-8,"solver force balance failed");
    QFile audit(QFileInfo(dialog.resultPath()).absolutePath()+"/review_session.json");require(audit.open(QIODevice::ReadOnly),"audit missing");auto record=QJsonDocument::fromJson(audit.readAll()).object();require(record["recognition_evidence"].isObject(),"raw evidence lost");
    // A failed V0.3 subprocess must not expose an earlier accepted model.
    // An executable that rejects Python arguments gives a deterministic process
    // failure even on machines where the real Paddle/Qwen environment is ready.
    qunsetenv("RODSTUDIO_PYTHON");
    // Exercise the actual settings dialog, save the executable path and reopen.
    QSettings().remove("imageImport/python");
    ImageImportDialog settingsDialog;bool savedSettings=false;
    QTimer::singleShot(0,&settingsDialog,[&]{
        auto *modal=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!modal)return;
        auto *path=modal->findChild<QLineEdit*>("environmentPythonPath");
        auto *buttons=modal->findChild<QDialogButtonBox*>();
        if(!path||!buttons){modal->reject();return;}
        path->setText(cli);savedSettings=true;buttons->button(QDialogButtonBox::Save)->click();
    });
    QTimer guard;guard.setSingleShot(true);QObject::connect(&guard,&QTimer::timeout,&settingsDialog,[]{if(auto *modal=qobject_cast<QDialog*>(QApplication::activeModalWidget()))modal->reject();});guard.start(5000);
    settingsDialog.findChild<QPushButton*>("imageEnvironmentSettings")->click();guard.stop();
    require(savedSettings&&QSettings().value("imageImport/python").toString()==QFileInfo(cli).absoluteFilePath(),"environment settings not persisted");
    ImageImportDialog failure;failure.loadRecognition(record["recognition_evidence"].toObject());failure.findChild<QLineEdit*>("imagePath")->setText(image);
    auto *failureMode=failure.findChild<QComboBox*>("ocrMode");require(failureMode->currentData().toString()=="tesseract","mode preference not restored");failureMode->setCurrentIndex(failureMode->findData("vlm"));
    auto *failureRun=failure.findChild<QPushButton*>("startRecognition");failureRun->click();require(wait([&]{return failureRun->isEnabled();}),"failed backend timed out");require(!failure.findChild<QPushButton*>("importReviewedModel")->isEnabled(),"backend failure allowed stale import");require(failure.findChild<QTableWidget*>("reviewMembers")->rowCount()==0,"old review retained after backend failure");
    require(QSettings().value("imageImport/python").toString()==QFileInfo(cli).absoluteFilePath(),"saved environment path changed unexpectedly");
    bool checkedBackend=false;for(auto *edit:failure.findChildren<QPlainTextEdit*>())if(edit->toPlainText().contains("使用 Python："))checkedBackend=true;
    require(checkedBackend,"saved environment was not used for preflight");
    std::cout<<"Real image -> subprocess -> editable review -> save/reload -> shear equilibrium passed; confirmation invalidation and backend-failure checks passed.\n";return 0;
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
