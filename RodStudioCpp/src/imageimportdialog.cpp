#include "imageimportdialog.h"
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QUuid>
#include <algorithm>

namespace {
class ImagePreview : public QLabel {
    QPixmap source_;
    void fit(){if(!source_.isNull())setPixmap(source_.scaled(size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));}
public:
    ImagePreview(){setAlignment(Qt::AlignCenter);setMinimumSize(280,200);setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);}
    void load(const QString &path){source_=QPixmap(path);if(source_.isNull()){clear();setText("图片无法显示");}else fit();}
protected:
    void resizeEvent(QResizeEvent *event)override{QLabel::resizeEvent(event);fit();}
};
QString suiteRoot(){
#ifdef RODSTUDIO_SUITE_ROOT
    return QString::fromUtf8(RODSTUDIO_SUITE_ROOT);
#else
    return QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../..");
#endif
}
QString program(const QString &name){return QDir(QCoreApplication::applicationDirPath()).filePath(name+
#ifdef Q_OS_WIN
    ".exe"
#else
    ""
#endif
);}
bool validExecutable(const QString &path){const QFileInfo info(path);return !path.trimmed().isEmpty()&&info.isFile()&&info.isExecutable();}
QString venvPython(const QString &root){return QDir(root).filePath(
#ifdef Q_OS_WIN
    ".venv/Scripts/python.exe"
#else
    ".venv/bin/python"
#endif
);}
QString resolvePython(){
    // An explicit launch override is authoritative; don't silently ignore a typo.
    const auto overridePath=qEnvironmentVariable("RODSTUDIO_PYTHON").trimmed();
    if(!overridePath.isEmpty())return validExecutable(overridePath)?QFileInfo(overridePath).absoluteFilePath():QString();
    const QStringList candidates{
        QSettings().value("imageImport/python").toString().trimmed(),
        venvPython(suiteRoot()+"/VLM_Test"),
        venvPython(QDir(suiteRoot()).absoluteFilePath("../VLM_Test_V0.2")),
        venvPython(QDir(suiteRoot()).absoluteFilePath("../VLM_Test_V03_1_Checked")),
#ifdef Q_OS_WIN
        "D:/VLM_Test_V0.2/.venv/Scripts/python.exe",
#endif
    };
    for(const auto &path:candidates)if(validExecutable(path))return QFileInfo(path).absoluteFilePath();
    return {};
}
QString text(QTableWidget *t,int r,int c){auto *i=t->item(r,c);return i?i->text().trimmed():QString();}
void cell(QTableWidget *t,int r,int c,const QString &s,bool editable=true){auto *i=new QTableWidgetItem(s);if(!editable)i->setFlags(i->flags()&~Qt::ItemIsEditable);t->setItem(r,c,i);}
void check(QTableWidget *t,int r,int c,bool on){auto *i=new QTableWidgetItem;i->setFlags(Qt::ItemIsEnabled|Qt::ItemIsUserCheckable|Qt::ItemIsSelectable);i->setCheckState(on?Qt::Checked:Qt::Unchecked);t->setItem(r,c,i);}
bool checked(QTableWidget *t,int r,int c){return t->item(r,c)&&t->item(r,c)->checkState()==Qt::Checked;}
QComboBox *choices(QTableWidget *t,int r,int c,const QVector<QPair<QString,QString>> &values,const QString &selected){
    auto *combo=new QComboBox;for(const auto &p:values)combo->addItem(p.second,p.first);
    int index=combo->findData(selected);if(index<0){combo->addItem("待确认："+selected,selected);index=combo->count()-1;}
    combo->setCurrentIndex(index);t->setCellWidget(r,c,combo);return combo;
}
QString choice(QTableWidget *t,int r,int c){auto *w=qobject_cast<QComboBox*>(t->cellWidget(r,c));return w?w->currentData().toString():QString();}
QJsonObject readObject(const QString &path){QFile f(path);if(!f.open(QIODevice::ReadOnly)||f.size()>32*1024*1024)throw ModelError("结果文件无法读取，或超过 32 MB。");
    QJsonParseError error;auto d=QJsonDocument::fromJson(f.readAll(),&error);if(error.error!=QJsonParseError::NoError||!d.isObject())throw ModelError("结果 JSON 格式错误。");return d.object();}
void saveObject(const QString &path,const QJsonObject &object){QSaveFile f(path);const auto bytes=QJsonDocument(object).toJson();if(!f.open(QIODevice::WriteOnly)||f.write(bytes)!=bytes.size()||!f.commit())throw ModelError("无法保存核对结果："+f.errorString());}
QString hashFile(const QString &path){QFile f(path);if(!f.open(QIODevice::ReadOnly))throw ModelError("无法读取原图。");QCryptographicHash hash(QCryptographicHash::Sha256);if(!hash.addData(&f))throw ModelError("无法校验原图。");return QString::fromLatin1(hash.result().toHex());}
QString createRunDir(){const auto custom=qEnvironmentVariable("RODSTUDIO_RESULTS_DIR");
    const auto parent=custom.isEmpty()?QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)+"/RodStudio/识别记录":custom;
    const auto dir=parent+"/"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz")+"_"+QUuid::createUuid().toString(QUuid::Id128).left(8);
    if(!QDir().mkpath(dir))throw ModelError("无法创建识别记录目录。");
    return dir;
}
QTableWidget *table(const QStringList &headers,const QString &name){auto *t=new QTableWidget(0,headers.size());t->setObjectName(name);t->setHorizontalHeaderLabels(headers);t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);t->horizontalHeader()->setStretchLastSection(true);t->setAlternatingRowColors(true);return t;}
const QVector<QPair<QString,QString>> loadTypes{{"point","集中力"},{"uniform","均布载荷"},{"moment","力偶"}};
const QVector<QPair<QString,QString>> directions{{"unknown","待确认"},{"down","向下"},{"up","向上"},{"left","向左"},{"right","向右"},{"clockwise","顺时针"},{"counterclockwise","逆时针"}};
}

ImageImportDialog::ImageImportDialog(QWidget *parent):QDialog(parent){
    setWindowTitle("从图片建立模型");resize(1180,800);auto *layout=new QVBoxLayout(this);
    auto *top=new QHBoxLayout;image_=new QLineEdit;image_->setReadOnly(true);image_->setPlaceholderText("选择教材或试卷中的单根水平梁");image_->setObjectName("imagePath");
    choose_=new QPushButton("选择图片");loadDraft_=new QPushButton("打开识别草案");top->addWidget(image_,1);top->addWidget(choose_);top->addWidget(loadDraft_);layout->addLayout(top);
    auto *settings=new QFormLayout;ocrMode_=new QComboBox;
    ocrMode_->addItem("多引擎融合（推荐：Tesseract + PaddleOCR + Qwen）",QStringLiteral("fusion"));
    ocrMode_->addItem("大模型识别（PaddleOCR + Qwen）",QStringLiteral("vlm"));
    ocrMode_->addItem("Tesseract 快速识别",QStringLiteral("tesseract"));
    ocrMode_->setObjectName("ocrMode");
    QSettings saved;
    QString savedMode=saved.value("imageImport/ocrMode").toString();
    if(savedMode.isEmpty()){
        // Migrate prior preferences: a previous V0.3 choice now upgrades to
        // fusion; an explicit Tesseract-only preference remains Tesseract-only.
        const QVariant legacy=saved.value("imageImport/useV03");
        savedMode=legacy.isValid()?(legacy.toBool()?QStringLiteral("fusion"):QStringLiteral("tesseract")):QStringLiteral("fusion");
    }
    int savedIndex=ocrMode_->findData(savedMode);if(savedIndex<0)savedIndex=0;ocrMode_->setCurrentIndex(savedIndex);
    auto *modeRow=new QHBoxLayout;modeRow->addWidget(ocrMode_,1);
    environmentSettings_=new QPushButton("环境设置");environmentSettings_->setObjectName("imageEnvironmentSettings");
    environmentSettings_->setToolTip("仅在大模型环境无法使用时需要设置");modeRow->addWidget(environmentSettings_);
    settings->addRow("识别模式",modeRow);layout->addLayout(settings);
    connect(ocrMode_,&QComboBox::currentIndexChanged,this,[this](int){QSettings().setValue("imageImport/ocrMode",ocrMode_->currentData().toString());});
    auto *runRow=new QHBoxLayout;run_=new QPushButton("开始识别");run_->setObjectName("startRecognition");cancelRun_=new QPushButton("停止识别");cancelRun_->setEnabled(false);overlay_=new QCheckBox("显示识别标记");overlay_->setEnabled(false);status_=new QLabel("选择图片后开始，也可打开已有识别草案。");status_->setWordWrap(true);runRow->addWidget(run_);runRow->addWidget(cancelRun_);runRow->addWidget(overlay_);runRow->addWidget(status_,1);layout->addLayout(runRow);
    auto *split=new QSplitter;auto *scroll=new QScrollArea;picture_=new ImagePreview;picture_->setText("原图");scroll->setWidget(picture_);scroll->setWidgetResizable(true);split->addWidget(scroll);
    tabs_=new QTabWidget;nodes_=table({"节点","图中字母","支座","固定墙位置","内铰"},"reviewNodes");members_=table({"杆段","起点","终点","杆长（数值 m 或 a、2a）","识别来源"},"reviewMembers");
    loads_=table({"保留","来源","类型","节点/杆段","大小表达式","方向/转向","位置或起点 0~1","终点 0~1"},"reviewLoads");
    tabs_->addTab(nodes_,"节点与支座");tabs_->addTab(members_,"杆长");
    auto *loadPage=new QWidget;auto *loadLayout=new QVBoxLayout(loadPage);loadLayout->addWidget(loads_);auto *addLoad=new QPushButton("补充一个漏识别荷载");addLoad->setObjectName("addImageLoad");loadLayout->addWidget(addLoad);tabs_->addTab(loadPage,"荷载");
    evidence_=new QPlainTextEdit;evidence_->setReadOnly(true);tabs_->addTab(evidence_,"原始文字与识别证据");log_=new QPlainTextEdit;log_->setReadOnly(true);log_->setMaximumBlockCount(3000);tabs_->addTab(log_,"运行记录");split->addWidget(tabs_);split->setStretchFactor(1,2);layout->addWidget(split,1);
    auto *nameRow=new QFormLayout;name_=new QLineEdit;name_->setObjectName("reviewName");nameRow->addRow("模型名称",name_);layout->addLayout(nameRow);
    auto *hint=new QLabel("核对杆长、支座、荷载大小与方向。数值单位：m、kN、kN/m、kN·m；符号杆长使用同一参数。荷载位置 0 为杆段起点、1 为终点。");hint->setWordWrap(true);layout->addWidget(hint);
    confirmed_=new QCheckBox("我已对照原图核对上述尺寸、单位、连接、支座和荷载");confirmed_->setObjectName("confirmImageReview");layout->addWidget(confirmed_);
    auto *bottom=new QHBoxLayout;auto *cancel=new QPushButton("取消");import_=new QPushButton("导入编辑器");import_->setObjectName("importReviewedModel");import_->setEnabled(false);bottom->addStretch();bottom->addWidget(cancel);bottom->addWidget(import_);layout->addLayout(bottom);
    connect(choose_,&QPushButton::clicked,this,[this]{const auto p=QFileDialog::getOpenFileName(this,"选择结构图",{},"图片 (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)");if(p.isEmpty())return;image_->setText(p);overlay_->setChecked(false);overlay_->setEnabled(false);showPicture(p);ready_=false;confirmed_->setChecked(false);import_->setEnabled(false);status_->setText("已选择图片，请开始识别。");});
    connect(environmentSettings_,&QPushButton::clicked,this,[this]{configureEnvironment();});
    connect(run_,&QPushButton::clicked,this,[this]{start();});connect(cancelRun_,&QPushButton::clicked,this,[this]{stop();});connect(loadDraft_,&QPushButton::clicked,this,[this]{loadDraft();});
    connect(overlay_,&QCheckBox::toggled,this,[this](bool on){showPicture(on?runDir_+"/preview.png":image_->text());});
    connect(import_,&QPushButton::clicked,this,[this]{confirmImport();});connect(cancel,&QPushButton::clicked,this,[this]{reject();});
    connect(confirmed_,&QCheckBox::toggled,this,[this](bool on){import_->setEnabled(on&&ready_&&stage_==Idle);});
    const auto changed=[this]{confirmed_->setChecked(false);};
    connect(nodes_,&QTableWidget::itemChanged,this,[changed](QTableWidgetItem*){changed();});connect(members_,&QTableWidget::itemChanged,this,[changed](QTableWidgetItem*){changed();});connect(loads_,&QTableWidget::itemChanged,this,[changed](QTableWidgetItem*){changed();});connect(name_,&QLineEdit::textChanged,this,[changed](const QString&){changed();});
    connect(addLoad,&QPushButton::clicked,this,[this,changed]{if(!ready_||stage_!=Idle)return;const int row=loads_->rowCount();loads_->insertRow(row);check(loads_,row,0,true);cell(loads_,row,1,"人工补充",false);
        auto *type=choices(loads_,row,2,loadTypes,"point");cell(loads_,row,3,"");cell(loads_,row,4,"");auto *direction=choices(loads_,row,5,directions,"unknown");cell(loads_,row,6,"");cell(loads_,row,7,"");
        connect(type,&QComboBox::currentIndexChanged,this,[changed](int){changed();});connect(direction,&QComboBox::currentIndexChanged,this,[changed](int){changed();});changed();});
    connect(&process_,&QProcess::readyReadStandardOutput,this,[this]{log_->appendPlainText(QString::fromUtf8(process_.readAllStandardOutput()));});
    connect(&process_,&QProcess::readyReadStandardError,this,[this]{log_->appendPlainText(QString::fromUtf8(process_.readAllStandardError()));});
    connect(&process_,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this](int code,QProcess::ExitStatus status){finished(code,status);});
    connect(&process_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){if(e==QProcess::FailedToStart){stage_=Idle;busy(false);status_->setText("程序无法启动，请查看运行记录或检查环境设置。");log_->appendPlainText(process_.errorString());}});
}
ImageImportDialog::~ImageImportDialog(){stop();}
void ImageImportDialog::showPicture(const QString &path){static_cast<ImagePreview*>(picture_)->load(path);}
void ImageImportDialog::busy(bool on){run_->setEnabled(!on);choose_->setEnabled(!on);loadDraft_->setEnabled(!on);environmentSettings_->setEnabled(!on);ocrMode_->setEnabled(!on);cancelRun_->setEnabled(on);nodes_->setEnabled(!on);members_->setEnabled(!on);loads_->setEnabled(!on);confirmed_->setEnabled(!on);overlay_->setEnabled(!on&&ready_&&QFileInfo::exists(runDir_+"/preview.png"));import_->setEnabled(!on&&ready_&&confirmed_->isChecked());}
void ImageImportDialog::configureEnvironment(){
    if(stage_!=Idle)return;
    QDialog dialog(this);dialog.setWindowTitle("本地识别环境设置");dialog.resize(670,220);
    auto *layout=new QVBoxLayout(&dialog);
    auto *hint=new QLabel("Tesseract 无需 Python。大模型模式复用现有的 Python 环境及本地 Ollama；通常无需修改。识别开始前会检查依赖和模型。",&dialog);hint->setWordWrap(true);layout->addWidget(hint);
    auto *row=new QHBoxLayout;auto *path=new QLineEdit(resolvePython(),&dialog);path->setObjectName("environmentPythonPath");path->setPlaceholderText("留空：自动寻找已有环境");row->addWidget(path,1);
    auto *browse=new QPushButton("浏览…",&dialog);row->addWidget(browse);layout->addLayout(row);
    auto *autoFind=new QPushButton("恢复自动寻找",&dialog);layout->addWidget(autoFind,0,Qt::AlignLeft);
    auto *note=new QLabel("结构识别程序：自动使用本版本的 recognition_cli，无需配置。",&dialog);note->setWordWrap(true);layout->addWidget(note);
    const auto overridePath=qEnvironmentVariable("RODSTUDIO_PYTHON").trimmed();
    if(!overridePath.isEmpty()){
        path->setText(overridePath);path->setReadOnly(true);browse->setEnabled(false);autoFind->setEnabled(false);
        note->setText(note->text()+"\n当前启动参数指定了 Python。需取消该参数后才能修改此设置。");
    }
    connect(browse,&QPushButton::clicked,&dialog,[&dialog,path]{const auto selected=QFileDialog::getOpenFileName(&dialog,"选择已有环境中的 Python",path->text());if(!selected.isEmpty())path->setText(selected);});
    connect(autoFind,&QPushButton::clicked,path,&QLineEdit::clear);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel,&dialog);layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&dialog,path,overridePath]{
        if(!overridePath.isEmpty()){dialog.accept();return;}
        const auto chosen=path->text().trimmed();
        if(!chosen.isEmpty()&&!validExecutable(chosen)){QMessageBox::warning(&dialog,"路径无效","请选择有效的 Python 可执行文件，或留空自动寻找。");return;}
        QSettings saved;if(chosen.isEmpty())saved.remove("imageImport/python");else saved.setValue("imageImport/python",QFileInfo(chosen).absoluteFilePath());saved.sync();
        if(saved.status()!=QSettings::NoError){QMessageBox::warning(&dialog,"保存失败","无法保存本地环境设置。");return;}
        dialog.accept();
    });
    dialog.exec();
}
void ImageImportDialog::start(){
    try{
        if(stage_!=Idle)return;
        if(!QFileInfo::exists(image_->text()))throw ModelError("请先选择图片。");
        // Starting a new attempt invalidates the previous draft even when preflight fails.
        ready_=false;confirmed_->setChecked(false);overlay_->setChecked(false);overlay_->setEnabled(false);
        import_->setEnabled(false);log_->clear();evidence_->clear();nodes_->setRowCount(0);members_->setRowCount(0);loads_->setRowCount(0);
        // Never reuse a previous version's cached executable path.
        cliPath_=program("recognition_cli");
        if(!validExecutable(cliPath_))throw ModelError("找不到本版本的结构识别程序，请重新编译整合工程。");
        const QString selectedMode=ocrMode_->currentData().toString();
        const bool useV03=selectedMode==QStringLiteral("vlm")||selectedMode==QStringLiteral("fusion");
        const bool useFusion=selectedMode==QStringLiteral("fusion");
        pythonPath_=useV03?resolvePython():QString();
        if(useV03&&pythonPath_.isEmpty())throw ModelError("未找到大模型 Python 环境。请在环境设置中选择已有环境，或使用 Tesseract 快速识别。");
        runDir_=createRunDir();imageHash_=hashFile(image_->text());
        busy(true);tabs_->setCurrentWidget(log_);log_->appendPlainText("本次结果："+runDir_);status_->setText("正在本机识别，请稍候…");
        if(useV03){
            stage_=CheckEnvironment;status_->setText(useFusion?"正在检查融合识别环境（Tesseract + PaddleOCR + Qwen）…":"正在检查本地大模型环境…");
            log_->appendPlainText("使用 Python："+QDir::toNativeSeparators(pythonPath_));
            auto env=QProcessEnvironment::systemEnvironment();env.insert("PYTHONIOENCODING","utf-8");env.insert("PYTHONUTF8","1");env.insert("NO_COLOR","1");
            process_.setProcessEnvironment(env);process_.setProgram(pythonPath_);
            process_.setArguments({"-u",suiteRoot()+"/VLM_Test/recognize_one.py","--check"});process_.start();
        }
        else startGeometry();
    }catch(const std::exception &e){stage_=Idle;busy(false);status_->setText(QString::fromUtf8(e.what()));QMessageBox::warning(this,"无法开始",status_->text());}
}
void ImageImportDialog::startOcr(){
    stage_=Ocr;
    status_->setText(ocrMode_->currentData().toString()==QStringLiteral("fusion")
        ? "正在运行 PaddleOCR + Qwen；随后将与 Tesseract 结果进行空间匹配和融合…"
        : "正在运行本地大模型识别…");
    process_.setProgram(pythonPath_);process_.setArguments({"-u",suiteRoot()+"/VLM_Test/recognize_one.py","--image",image_->text(),"--output",runDir_+"/ocr_v03.json","--work-dir",runDir_+"/ocr"});process_.start();
}
void ImageImportDialog::startGeometry(){
    const QString selectedMode=ocrMode_->currentData().toString();
    const bool useV03=selectedMode==QStringLiteral("vlm")||selectedMode==QStringLiteral("fusion");
    const bool useFusion=selectedMode==QStringLiteral("fusion");
    stage_=Geometry;
    status_->setText(useFusion?"正在匹配三个引擎的文字区域、比较差异并生成融合草案…":"正在识别梁、支座和荷载，并组装草案…");
    QStringList args{image_->text(),"--output",runDir_+"/recognition.json","--overlay",runDir_+"/preview.png"};
    if(useV03)args<<"--ocr-json"<<runDir_+"/ocr_v03.json";
    if(useFusion)args<<"--fuse-ocr";
    process_.setProcessEnvironment(QProcessEnvironment::systemEnvironment());process_.setProgram(cliPath_);process_.setArguments(args);process_.start();
}
void ImageImportDialog::finished(int code,QProcess::ExitStatus exit){
    if(stage_==Idle)return;
    if(exit!=QProcess::NormalExit||code!=0){
        const bool partialFusionRecord=stage_==Ocr && exit==QProcess::NormalExit && code==1 &&
            ocrMode_->currentData().toString()==QStringLiteral("fusion") && QFileInfo::exists(runDir_+"/ocr_v03.json");
        if(partialFusionRecord){
            log_->appendPlainText("警告：V0.3 有部分区域识别失败，但已保存可用区域记录；继续由 Tesseract 补充并进行融合。");
            startGeometry();return;
        }
        const bool checkFailed=stage_==CheckEnvironment;stage_=Idle;busy(false);status_->setText((checkFailed?QString("大模型环境检查失败"):QString("识别失败"))+"（退出码 "+QString::number(code)+"），请查看运行记录，修复环境后重试或选择 Tesseract。");return;
    }
    if(stage_==CheckEnvironment){
        // Only remember an automatically selected environment after preflight succeeds.
        if(qEnvironmentVariable("RODSTUDIO_PYTHON").isEmpty())QSettings().setValue("imageImport/python",pythonPath_);
        log_->appendPlainText("本地环境检查通过，开始识别。");startOcr();return;
    }
    if(stage_==Ocr){startGeometry();return;}
    stage_=Idle;busy(false);
    try{if(hashFile(image_->text())!=imageHash_)throw ModelError("识别期间原图发生变化，请重新识别。");auto root=readObject(runDir_+"/recognition.json");root["source_sha256"]=imageHash_;
        const auto archived="source_image."+QFileInfo(image_->text()).suffix();
        if(!QFile::copy(image_->text(),runDir_+"/"+archived)||hashFile(runDir_+"/"+archived)!=imageHash_)throw ModelError("无法保留本次识别的原图，或原图在复制期间发生变化。");
        root["archived_source"]=archived;saveObject(runDir_+"/recognition.json",root);loadRecognition(root);showPicture(image_->text());}
    catch(const std::exception &e){ready_=false;import_->setEnabled(false);status_->setText(QString::fromUtf8(e.what()));log_->appendPlainText(status_->text());}
}
void ImageImportDialog::stop(){stage_=Idle;if(process_.state()!=QProcess::NotRunning){process_.kill();process_.waitForFinished(2000);status_->setText("识别已停止。");}busy(false);}
void ImageImportDialog::closeEvent(QCloseEvent *e){stop();QDialog::closeEvent(e);}
void ImageImportDialog::reject(){stop();QDialog::reject();}
void ImageImportDialog::loadDraft(){const auto p=QFileDialog::getOpenFileName(this,"打开识别草案 JSON",{},"JSON (*.json)");if(p.isEmpty())return;
    try{ready_=false;confirmed_->setChecked(false);overlay_->setChecked(false);overlay_->setEnabled(false);import_->setEnabled(false);auto root=readObject(p);const auto candidate=QDir(QFileInfo(p).absolutePath()).filePath(root["archived_source"].toString(root["source_image"].toString()));
        const auto imagePath=QFileInfo::exists(candidate)?candidate:QFileDialog::getOpenFileName(this,"选择这份草案对应的原图",{},"图片 (*.png *.jpg *.jpeg *.bmp)");
        if(imagePath.isEmpty())throw ModelError("请提供原图后再核对模型。");
        if(!root["source_sha256"].toString().isEmpty()&&root["source_sha256"].toString()!=hashFile(imagePath))throw ModelError("原图与草案的 SHA-256 不匹配。");
        const auto size=QImageReader(imagePath).size();if(size!=QSize(root["image_width"].toInt(),root["image_height"].toInt()))throw ModelError("原图尺寸与草案不一致。");
        image_->setText(imagePath);runDir_=createRunDir();loadRecognition(root);showPicture(imagePath);
    }catch(const std::exception &e){QMessageBox::warning(this,"打开草案失败",QString::fromUtf8(e.what()));}
}
void ImageImportDialog::loadRecognition(const QJsonObject &root){
    ready_=false;confirmed_->setChecked(false);review_=makeImageReview(root);name_->setText(review_.name);nodes_->setRowCount(review_.nodes.size());members_->setRowCount(review_.members.size());loads_->setRowCount(review_.loads.size());
    const auto changed=[this]{confirmed_->setChecked(false);};
    for(int i=0;i<review_.nodes.size();++i){const auto &n=review_.nodes[i];cell(nodes_,i,0,n.id,false);cell(nodes_,i,1,n.label,false);
        auto *support=choices(nodes_,i,2,{{"","无支座"},{"pin","固定铰支座"},{"roller","滚动支座"},{"fixed","固定端"},{"unknown","待确认"}},n.support);
        auto *wall=choices(nodes_,i,3,{{"","待确认"},{"left","左侧"},{"right","右侧"},{"up","上侧"},{"down","下侧"}},n.wall);check(nodes_,i,4,n.hinge);
        connect(support,&QComboBox::currentIndexChanged,this,[changed](int){changed();});connect(wall,&QComboBox::currentIndexChanged,this,[changed](int){changed();});}
    for(int i=0;i<review_.members.size();++i){const auto &m=review_.members[i];cell(members_,i,0,m.id,false);cell(members_,i,1,m.a,false);cell(members_,i,2,m.b,false);cell(members_,i,3,m.length);cell(members_,i,4,m.source,false);}
    for(int i=0;i<review_.loads.size();++i){const auto &l=review_.loads[i];check(loads_,i,0,l.included);cell(loads_,i,1,l.sourceId,false);auto *type=choices(loads_,i,2,loadTypes,l.type);cell(loads_,i,3,l.target);cell(loads_,i,4,l.magnitude);
        auto *direction=choices(loads_,i,5,directions,l.direction);cell(loads_,i,6,l.start);cell(loads_,i,7,l.end);connect(type,&QComboBox::currentIndexChanged,this,[changed](int){changed();});connect(direction,&QComboBox::currentIndexChanged,this,[changed](int){changed();});}
    QString notes=review_.warnings.join("\n")+"\n\n";
    const auto fusion=root["dual_engine_fusion"].toObject();
    if(!fusion.isEmpty()){
        const auto summary=fusion["summary"].toObject();
        notes+="【多引擎融合摘要】\n";
        notes+=QString("一致：%1；多数一致：%2；部分一致：%3；冲突：%4；单一来源：%5；图形区域：%6；加入草案：%7；未自动采用：%8\n\n")
            .arg(summary["agreement"].toInt()).arg(summary["majority_agreement"].toInt())
            .arg(summary["partial_support_review"].toInt()).arg(summary["conflict_review"].toInt())
            .arg(summary["single_engine_review"].toInt()).arg(summary["non_text_regions"].toInt())
            .arg(summary["accepted_for_draft"].toInt()).arg(summary["not_promoted"].toInt());
        for(const auto &value:fusion["regions"].toArray()){
            const auto item=value.toObject();
            notes+=QString("区域 %1：%2；建议：%3；纳入草案：%4\n  PaddleOCR：%5；Qwen：%6；Tesseract：%7\n  %8\n")
                .arg(item["region_id"].toInt()).arg(item["status_label"].toString())
                .arg(item["suggested_text"].toString().isEmpty()?QString("（无）"):item["suggested_text"].toString())
                .arg(item["eligible_for_draft"].toBool()?QString("是"):QString("否"))
                .arg(item["paddle_text"].toString()).arg(item["qwen_text"].toString())
                .arg(item["tesseract_text"].toString()).arg(item["reason"].toString());
        }
        for(const auto &value:fusion["unmatched_tesseract"].toArray()){
            const auto item=value.toObject();
            notes+=QString("Tesseract 额外候选：%1；%2\n").arg(item["text"].toString(),item["reason"].toString());
        }
        notes+="\n";
    }
    const auto ocr=root["v03_ocr_evidence"].toObject();
    if(!ocr.isEmpty())for(const auto &value:ocr["items"].toArray()){
        const auto item=value.toObject();const auto paddle=item["paddle_raw"].toObject();const auto qwen=item["qwen_raw"].toObject();
        const auto state=item["status"].toString();QString status=state=="recognized"?"已识别候选":state=="review_needed"?"文字有争议，请核对":state=="non_text"?"图形":state=="recognition_error"?"识别失败":"未辨认";
        notes+=QString("区域 %1：%2\n  结果：%3\n  Paddle：%4；Qwen：%5\n").arg(item["region_id"].toString(),status,item["cleaned_text"].toString(),paddle["text"].toString(),qwen["text"].toString());
    }else notes+="本次使用现有 OCR。各杆长和荷载的识别结果已显示在对应表格中，请对照原图核对。";
    evidence_->setPlainText(notes);ready_=true;confirmed_->setChecked(false);overlay_->setEnabled(QFileInfo::exists(runDir_+"/preview.png"));import_->setEnabled(false);tabs_->setCurrentWidget(members_);status_->setText("识别草案已生成。先核对杆长，再检查支座和荷载。");
}
ImageReview ImageImportDialog::editedReview()const{
    auto r=review_;r.name=name_->text();r.confirmed=confirmed_->isChecked();
    for(int i=0;i<r.nodes.size();++i){r.nodes[i].support=choice(nodes_,i,2);r.nodes[i].wall=choice(nodes_,i,3);r.nodes[i].hinge=checked(nodes_,i,4);}
    for(int i=0;i<r.members.size();++i)r.members[i].length=text(members_,i,3);
    r.loads.clear();for(int i=0;i<loads_->rowCount();++i)r.loads.push_back({text(loads_,i,1),choice(loads_,i,2),text(loads_,i,3),text(loads_,i,4),choice(loads_,i,5),text(loads_,i,6),text(loads_,i,7),checked(loads_,i,0)});
    return r;
}
void ImageImportDialog::confirmImport(){
    if(!ready_||stage_!=Idle)return;
    try{auto r=editedReview();auto m=confirmedImageModel(r);if(runDir_.isEmpty())runDir_=createRunDir();
        auto audit=imageReviewJson(r);audit["confirmed_at"]=QDateTime::currentDateTime().toString(Qt::ISODateWithMs);audit["source_image_path"]=image_->text();audit["recognition_evidence"]=r.evidence;
        saveObject(runDir_+"/review_session.json",audit);finalPath_=runDir_+"/reviewed_model.json";saveObject(finalPath_,m.toJson());imported_=std::move(m);accept();
    }catch(const std::exception &e){QMessageBox::warning(this,"请补齐或修正模型",QString::fromUtf8(e.what()));}
}
