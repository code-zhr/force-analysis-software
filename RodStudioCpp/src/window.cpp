#include "displayformat.h"
#include "window.h"
#if RODSTUDIO_ENABLE_IMAGE_IMPORT
#include "imageimportdialog.h"
#endif
#include "numberedit.h"
#include "sheardialog.h"
#include "freebodydialog.h"
#include "jointdialog.h"
#include "displaysettings.h"
#include "dimensions.h"
#include "selectioneditor.h"
#include "canvasdisplay.h"
#include "templatebutton.h"
#include <QClipboard>
#include <QMimeData>
#include <QJsonArray>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QLabel>
#include <QAction>
#include <QToolBar>
#include <QStatusBar>
#include <QMenuBar>
#include <QMenu>
#include <QButtonGroup>
#include <QPushButton>
#include <QTreeWidget>
#include <QTabWidget>
#include <QComboBox>
#include <QLineEdit>
#include <QApplication>
#include <QKeyEvent>
#include <QTextEdit>
#include <QPlainTextEdit>
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QInputDialog>
#include <QMessageBox>
#include <QFileDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QCloseEvent>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QKeySequence>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <cmath>

namespace {
QString f(double n){return DisplayFormat::number(n);}
QString loadName(const Load&l){return l.type=="uniform"?"均布载荷":l.type=="moment"?"集中力偶":"集中力";}
NumberEdit* number(double value,double min=-1e9,double max=1e9){return new NumberEdit(value,min,max);}
NumberEdit* geometryField(const Model&model,double value,double min=-10000,double max=10000){auto*field=number(value,min,max);if(!model.lengthParameter.isEmpty())field->enableGeometry(model.lengthParameter,model.numericCoordinates,model.lengthReference);field->setValue(value);return field;}
NumberEdit* loadField(const Load&load,const QString&key){auto*field=number(0);field->enableExpressions(load.componentText(key));return field;}
bool validNumbers(QWidget* container){
    for(auto*field:NumberEdit::findAll(container)){
        if(!field->isVisibleTo(container))continue;
        if(field->acceptsExpressions()){
            const auto error=field->expressionError();if(error.isEmpty())continue;
            QMessageBox::warning(container,"请检查表达式",field->accessibleName()+"："+error);field->setFocus();return false;
        }
        if(field->hasAcceptableInput())continue;
        const auto name=field->accessibleName().isEmpty()?QStringLiteral("数值框"):field->accessibleName();
        QMessageBox::warning(container,"请检查输入",name+QString("：请输入 %1 到 %2 之间的有效数字，最多 7 位小数，小数点使用“.”。空白或单独的负号不能提交。").arg(f(field->minimum()),f(field->maximum())));
        field->setFocus();field->selectAll();return false;
    }
    return true;
}
QLabel* plain(const QString&s){auto*l=new QLabel(s);l->setTextFormat(Qt::PlainText);l->setWordWrap(true);return l;}
QPushButton* button(const QString&s,QLayout*l){auto*b=new QPushButton(s);l->addWidget(b);return b;}
}
MainWindow::MainWindow(bool fresh){
    DisplayFormat::initializeDecimalMode();
    qApp->installEventFilter(this);
    resize(1300,830);setMinimumSize(980,650);
    autosavePath_=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/autosave.json";
    if(!fresh){QFile file(autosavePath_);if(file.open(QIODevice::ReadOnly)&&file.size()<2*1024*1024){try{model_=Model::fromJson(QJsonDocument::fromJson(file.readAll()).object());dirty_=true;}catch(const std::exception&){}}}
    auto* fileMenu=menuBar()->addMenu("文件");
    auto* editMenu=menuBar()->addMenu("编辑");
    auto* numericMenu=menuBar()->addMenu("数值建模");
    auto* sampleMenu=menuBar()->addMenu("示例模型");
    auto*templateMenu=menuBar()->addMenu("结构模板");
    for(const auto&pair:QVector<QPair<QString,QString>>{{"triangle","三杆三角形"},{"square","四杆正方形"},{"rectangle","四杆矩形"}}){auto*a=templateMenu->addAction(pair.second);a->setObjectName("template_"+pair.first);connect(a,&QAction::triggered,this,[this,pair]{addStructure(pair.first);});}
    auto* viewMenu=menuBar()->addMenu("视图");
    auto* analysisMenu=menuBar()->addMenu("内力图");
    auto* helpMenu=menuBar()->addMenu("帮助");
    auto* toolbar=addToolBar("项目");toolbar->setMovable(false);toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    auto action=[&](QMenu*menu,const QString&text,const QKeySequence&key,auto callback,bool top=true){auto*a=menu->addAction(text);if(!key.isEmpty())a->setShortcut(key);connect(a,&QAction::triggered,this,callback);if(top)toolbar->addAction(a);return a;};
    action(fileMenu,"新建",QKeySequence::New,[this]{newModel();});
    action(fileMenu,"打开 JSON",QKeySequence::Open,[this]{open();});
#if RODSTUDIO_ENABLE_IMAGE_IMPORT
    auto *imageImport=action(fileMenu,"从图片建立模型",QKeySequence("Ctrl+I"),[this]{importImage();});
    imageImport->setObjectName("importImageAction");
#endif
    action(fileMenu,"保存",QKeySequence::Save,[this]{save();});
    action(fileMenu,"另存为",QKeySequence::SaveAs,[this]{save(true);});
    action(fileMenu,"重命名",{},[this]{bool ok=false;auto name=QInputDialog::getText(this,"模型名称","输入模型名称（1–80 字）",QLineEdit::Normal,model_.name,&ok);if(ok)perform("已重命名",[&](Model&m){m.name=name.trimmed();});},false);
    toolbar->addSeparator();
    undoAction_=action(editMenu,"撤销",QKeySequence::Undo,[this]{history(false);});
    redoAction_=action(editMenu,"重做",QKeySequence::Redo,[this]{history(true);});
    auto*deleteAction=action(editMenu,"删除所选",{},[this]{removeSelection();},false);deleteAction->setObjectName("deleteSelection");deleteAction->setToolTip("Backspace：删除所选对象；输入框内仍删除文字");
    action(editMenu,"全选模型（Ctrl+A）",{},[this]{canvas_->selectAll();},false);
    action(editMenu,"复制所选（Ctrl+C）",{},[this]{copySelection();},false);
    action(editMenu,"粘贴结构（Ctrl+V）",{},[this]{pasteSelection();},false);
    action(editMenu,"整体平移",{},[this]{transformSelection(false);},false);
    action(editMenu,"复制并平移（Ctrl+D）",{},[this]{transformSelection(true);},false);
    action(editMenu,"清除选择",{},[this]{select({});},false);
    action(numericMenu,"按坐标添加杆件",QKeySequence("Ctrl+Shift+L"),[this]{preciseMember();},false);
    auto*lengthAction=action(numericMenu,"坐标模式与参数",{},[this]{symbolicLengthSettings();},false);lengthAction->setObjectName("lengthSettings");
    for(const auto&type:QStringList{"point","uniform","moment"}){
        Load l;l.type=type;action(numericMenu,"数值添加"+loadName(l),{},[this,type]{preciseLoad(type);},false);
    }
    action(numericMenu,"数值设置支座",{},[this]{preciseSupport();},false);
    auto* center=new QWidget;auto* layout=new QHBoxLayout(center);layout->setContentsMargins(0,0,0,0);layout->setSpacing(0);setCentralWidget(center);
    auto* leftScroll=new QScrollArea;leftScroll->setWidgetResizable(true);leftScroll->setFixedWidth(210);auto* left=new QWidget;auto* tools=new QVBoxLayout(left);tools->setContentsMargins(14,22,14,14);tools->setSpacing(8);leftScroll->setWidget(left);layout->addWidget(leftScroll);
    tools->addWidget(plain("杆间 C++\n二维力学建模"));tools->addSpacing(12);
    canvas_=new Canvas(&model_,this);layout->addWidget(canvas_,1);
    canvas_->display=CanvasDisplayOptions::load();
    tools->addWidget(plain("坐标模式"));coordinateMode_=new QComboBox;coordinateMode_->setObjectName("coordinateMode");coordinateMode_->addItem("数值坐标（m）");coordinateMode_->addItem("符号坐标（自定）");tools->addWidget(coordinateMode_);
    connect(coordinateMode_,&QComboBox::currentIndexChanged,this,[this](int index){coordinateSettings(index);refresh();});
    displayPreset_=new QComboBox;displayPreset_->setObjectName("canvasDisplayPreset");displayPreset_->addItem("简洁：杆号与荷载","compact");displayPreset_->addItem("仅荷载标注","loads");displayPreset_->addItem("尺寸与节点","dimensions");displayPreset_->addItem("全部标注","full");displayPreset_->addItem("仅选中对象标注","selected");displayPreset_->addItem("自定义…","custom");displayPreset_->setCurrentIndex(displayPreset_->findData(canvas_->display.presetKey()));tools->addWidget(displayPreset_);
    connect(displayPreset_,&QComboBox::currentIndexChanged,this,[this](int){const auto key=displayPreset_->currentData().toString();if(key=="custom")canvasDisplaySettings();else setCanvasDisplay(CanvasDisplayOptions::preset(key));});
    auto*displayButton=button("图上显示内容…",tools);displayButton->setObjectName("canvasDisplaySettings");connect(displayButton,&QPushButton::clicked,this,[this]{canvasDisplaySettings();});
    auto* group=new QButtonGroup(this);group->setExclusive(true);
    const QVector<QPair<QString,QString>> names{{"select","选择 / 移动  V"},{"member","绘制杆件  L"},{"hinge","插入内铰  J"},{"pin","固定铰支座"},{"roller","活动铰支座"},{"fixed","固定端"},{"point","集中力  P"},{"uniform","均布载荷  Q"},{"moment","集中力偶  C"},{"pan","平移画布  H"}};
    for(const auto& pair:names){auto*b=new QPushButton(pair.second);b->setObjectName("tool_"+pair.first);b->setCheckable(true);b->setMinimumHeight(38);b->setAccessibleName(pair.second);group->addButton(b);tools->addWidget(b);if(pair.first=="select")b->setChecked(true);
        if(pair.first=="select"){
            auto*target=new QComboBox;target->setObjectName("selectionPriority");target->addItem("自动：荷载优先","auto");target->addItem("只选择荷载","loads");target->addItem("杆件 / 节点","geometry");target->addItem("铰链 / 节点 / 支座","joints");tools->addWidget(target);
            target->setToolTip("可切换到铰链 / 节点 / 支座；也可点击内铰圆环或支座图形。拖动荷载可移动；Alt 临时选几何，Tab 切换重叠对象。");
            connect(target,&QComboBox::currentIndexChanged,this,[this,target,b](int){canvas_->selectionTarget=target->currentData().toString();b->click();statusBar()->showMessage(target->currentData()=="joints"?"点击铰链圆环、节点或支座；F9 查看所选受力图，Backspace 删除所选。":"拖动可移动荷载；Alt 临时选杆件，Tab 切换重叠对象。",8000);});
        }
        connect(b,&QPushButton::clicked,this,[this,pair]{canvas_->setTool(pair.first);statusBar()->showMessage("当前工具："+pair.second);});
        if(pair.first=="member"){
            b->setToolTip("两点点击或按住拖动绘杆；吸附当前可见网格。自动水平/竖直，Shift 强制正交，Alt 取消正交约束。");
            tools->addWidget(plain("结构模板 · 可拖到画布"));for(const auto&type:QStringList{"triangle","square"}){auto*palette=new TemplateButton(type);group->addButton(palette);tools->addWidget(palette);connect(palette,&QPushButton::clicked,this,[this,type]{canvas_->setTool("template_"+type);statusBar()->showMessage(type=="triangle"?"拖出三角形：Shift 等边，空格切换正倒，绿色圆环吸附节点，Esc 取消。":"拖出矩形宽高，Shift 保持正方形；放置后可拖边调整。Esc 取消。",8000);});}
        }
        QString shortcut=pair.first=="select"?"V":pair.first=="member"?"L":pair.first=="hinge"?"J":pair.first=="point"?"P":pair.first=="uniform"?"Q":pair.first=="moment"?"C":pair.first=="pan"?"H":"";
        if(!shortcut.isEmpty()){auto*a=new QAction(this);a->setShortcut(QKeySequence(shortcut));addAction(a);connect(a,&QAction::triggered,b,&QPushButton::click);}}
    tools->addSpacing(9);tools->addWidget(plain("数值输入 / 无需点画布"));
    auto* exact=button("坐标绘杆",tools);exact->setObjectName("preciseMember");connect(exact,&QPushButton::clicked,this,[this]{preciseMember();});
    auto*lengthButton=button("坐标模式与参数",tools);lengthButton->setObjectName("symbolicLengthSettings");connect(lengthButton,&QPushButton::clicked,this,[this]{symbolicLengthSettings();});
    for(const auto& type:QStringList{"point","uniform","moment"}){
        Load l;l.type=type;auto*b=button("数值添加"+loadName(l),tools);b->setObjectName("precise_"+type);
        connect(b,&QPushButton::clicked,this,[this,type]{preciseLoad(type);});
    }
    auto* exactSupport=button("数值设置支座",tools);connect(exactSupport,&QPushButton::clicked,this,[this]{preciseSupport();});
    auto* fixedDirection=new QComboBox;fixedDirection->setAccessibleName("新固定端墙面方向");
    fixedDirection->addItem("固定墙在下方","down");fixedDirection->addItem("固定墙在上方","up");fixedDirection->addItem("固定墙在左侧","left");fixedDirection->addItem("固定墙在右侧","right");
    fixedDirection->setObjectName("placementDirection");tools->addWidget(fixedDirection);
    tools->addStretch();tools->addWidget(plain("长度 m\n力 kN · 力偶 kN·m\n荷载支持 F、q*a^2\n符号箭头仅示参考方向"));
    auto* right=new QWidget;right->setFixedWidth(300);auto* rightLayout=new QVBoxLayout(right);rightLayout->setContentsMargins(0,0,0,0);auto* tabs=new QTabWidget;rightLayout->addWidget(tabs);layout->addWidget(right);
    properties_=new QScrollArea;properties_->setWidgetResizable(true);tabs->addTab(properties_,"属性");
    tree_=new QTreeWidget;tree_->setObjectName("modelTree");tree_->setHeaderLabels({"构件 / 载荷","信息"});tree_->setColumnWidth(0,155);tabs->addTab(tree_,"模型列表");
    connect(tree_,&QTreeWidget::currentItemChanged,this,[this,tabs](QTreeWidgetItem*i,QTreeWidgetItem*){if(i&&!i->data(0,Qt::UserRole).toString().isEmpty()){select({i->data(0,Qt::UserRole).toString(),i->data(0,Qt::UserRole+1).toString()});tabs->setCurrentIndex(0);}});
    stats_=new QLabel;statusBar()->addPermanentWidget(stats_);
    toolbar->addSeparator();action(viewMenu,"适应画布",QKeySequence("F"),[this]{canvas_->fit();});
    auto*shearAction=action(analysisMenu,"剪力图",QKeySequence("F6"),[this]{showShear();});shearAction->setObjectName("showShear");
    auto*momentAction=action(analysisMenu,"弯矩图",QKeySequence("F7"),[this]{showMoment();});momentAction->setObjectName("showMoment");
    auto*axialAction=action(analysisMenu,"轴力图",QKeySequence("F8"),[this]{showAxial();});axialAction->setObjectName("showAxial");
    auto*bodyAction=action(analysisMenu,"受力分析图",QKeySequence("F9"),[this]{showFreeBody();});bodyAction->setObjectName("showFreeBody");
    auto*jointAction=action(analysisMenu,"铰链 / 节点受力图",QKeySequence("F10"),[this]{showJointFreeBody();},false);jointAction->setObjectName("showJointFreeBody");
    action(viewMenu,"放大",{},[this]{canvas_->zoom(1.2);},false);action(viewMenu,"缩小",{},[this]{canvas_->zoom(1/1.2);},false);
    auto*display=action(viewMenu,"数字显示精度",{},[this]{
        QMap<QString,QString> edits;for(auto*field:NumberEdit::findAll(properties_))if(!field->objectName().isEmpty())edits[field->objectName()]=field->text();
        if(!editDisplaySettings(this))return;
        refresh();
        for(auto*field:NumberEdit::findAll(properties_))if(edits.contains(field->objectName()))field->setText(edits[field->objectName()]);
    },false);display->setObjectName("displayPrecision");
    auto*avoid=viewMenu->addAction("自动避让标注");avoid->setObjectName("automaticLabels");avoid->setCheckable(true);avoid->setChecked(true);connect(avoid,&QAction::toggled,this,[this](bool on){canvas_->automaticLabels=on;canvas_->update();});
    auto*dimensionToggle=viewMenu->addAction("显示分段尺寸");dimensionToggle->setObjectName("showDimensions");dimensionToggle->setCheckable(true);dimensionToggle->setChecked(canvas_->display.segmentLengths||canvas_->display.totalLengths);connect(dimensionToggle,&QAction::toggled,this,[this](bool on){auto options=canvas_->display;options.segmentLengths=options.totalLengths=on;setCanvasDisplay(options);});
    auto*displayContent=viewMenu->addAction("图上显示内容…");displayContent->setObjectName("canvasDisplayAction");connect(displayContent,&QAction::triggered,this,[this]{canvasDisplaySettings();});
    auto*align=viewMenu->addAction("绘杆自动水平 / 竖直");align->setObjectName("automaticAlignment");align->setCheckable(true);align->setChecked(true);connect(align,&QAction::toggled,this,[this](bool on){canvas_->automaticAlignment=on;canvas_->update();});
    auto*snap=viewMenu->addAction("吸附当前可见网格");snap->setObjectName("gridSnap");snap->setCheckable(true);snap->setChecked(true);connect(snap,&QAction::toggled,this,[this](bool on){canvas_->snap=on;});
    auto*nodeSnap=viewMenu->addAction("节点吸附与合并");nodeSnap->setObjectName("nodeSnapJoin");nodeSnap->setCheckable(true);nodeSnap->setChecked(true);connect(nodeSnap,&QAction::toggled,this,[this](bool on){canvas_->nodeSnapping=on;});
    auto*labels=viewMenu->addAction("显示标注");labels->setObjectName("showLabels");labels->setCheckable(true);labels->setChecked(true);connect(labels,&QAction::toggled,this,[this](bool on){canvas_->labels=on;canvas_->update();});
    for(auto pair:QVector<QPair<QString,QString>>{{"portal","三铰刚架"},{"beam","简支梁"},{"loaded","集中力与均布载荷"},{"couples","顺逆时针力偶"},{"cantilever_h","水平悬臂梁"},{"cantilever_v","竖直悬臂杆"}}){auto*a=sampleMenu->addAction(pair.second);connect(a,&QAction::triggered,this,[this,pair]{loadExample(pair.first);});}
    sampleMenu->addSeparator();
    for(const auto&pair:QVector<QPair<QString,QString>>{{"inclined_cantilever","斜杆示例 · 3-4-5 悬臂"},{"inclined_uniform","斜杆示例 · 均布荷载"},{"inclined_triangle","斜杆示例 · 三角形铰接"},{"inclined_chain","斜杆示例 · 共线内铰整段"},{"inclined_symbolic","斜杆示例 · 符号混合荷载"}}){auto*a=sampleMenu->addAction(pair.second);connect(a,&QAction::triggered,this,[this,pair]{loadExample(pair.first);});}
    for(const auto&pair:QVector<QPair<QString,QString>>{{"shear_point","剪力示例 · 简支梁集中力"},{"shear_uniform","剪力示例 · 简支梁均布"},{"shear_vertical","剪力示例 · 竖直悬臂杆"},{"shear_portal","剪力示例 · 三铰刚架"}}){
        auto*a=sampleMenu->addAction(pair.second);connect(a,&QAction::triggered,this,[this,pair]{loadExample(pair.first);});
    }
    sampleMenu->addSeparator();
    for(const auto&pair:QVector<QPair<QString,QString>>{{"moment_point","弯矩示例 · 简支梁集中力"},{"moment_uniform","弯矩示例 · 简支梁均布"},{"moment_cantilever","弯矩示例 · 水平悬臂梁"},{"moment_vertical","弯矩示例 · 竖直悬臂杆"},{"moment_couple","弯矩示例 · 集中力偶"},{"moment_portal","弯矩示例 · 三铰刚架"}}){
        auto*a=sampleMenu->addAction(pair.second);connect(a,&QAction::triggered,this,[this,pair]{loadExample(pair.first);});
    }
    sampleMenu->addSeparator();
    for(const auto&pair:QVector<QPair<QString,QString>>{{"symbol_point","符号示例 · 集中力 F"},{"symbol_uniform","符号示例 · 均布荷载 q"},{"symbol_couple","符号示例 · 力偶 q*a^2"},{"symbol_mixed","符号示例 · 混合荷载"}}){
        auto*a=sampleMenu->addAction(pair.second);connect(a,&QAction::triggered,this,[this,pair]{loadExample(pair.first);});
    }
    action(helpMenu,"使用指南",QKeySequence::HelpContents,[this]{guide();});
    for(const auto&pair:QVector<QPair<QString,QString>>{{"multi_hinge","多杆内铰 · 三杆数值"},{"multi_hinge_symbolic","多杆内铰 · 三杆符号"}}){auto*a=sampleMenu->addAction(pair.second);connect(a,&QAction::triggered,this,[this,pair]{loadExample(pair.first);});}
    sampleMenu->addSeparator();
    for(const auto&pair:QVector<QPair<QString,QString>>{{"length_point","符号杆长 · 4*a 集中力"},{"length_uniform","符号杆长 · 4*a 均布荷载"},{"length_mixed","符号杆长 · 4*a 混合荷载"},{"axial_numeric","轴力示例 · 受拉与受压"},{"axial_symbolic","轴力示例 · 符号整段"},{"chain_numeric","铰接组合梁 · 数值"},{"chain_symbolic","铰接组合梁 · 2*a + 2*a"}}){auto*a=sampleMenu->addAction(pair.second);connect(a,&QAction::triggered,this,[this,pair]{loadExample(pair.first);});}
    canvas_->onSelect=[this,tabs](Selection s){select(s);tabs->setCurrentIndex(0);};canvas_->onAction=[this](QString t,Hit h){canvasAction(t,h);};
    canvas_->onSelectMany=[this,tabs](QVector<Selection> items){selectMany(items);tabs->setCurrentIndex(0);};
    canvas_->onMoveGroup=[this](QVector<Selection> items,QPointF delta){QVector<Selection> result;if(perform("结构已移动，吸附节点和共用杆已合并，可撤销",[&](Model&m){result=SelectionEditor::translate(m,items,delta,canvas_->nodeSnapping);}))selectMany(result);};
    canvas_->onEdit=[this,tabs](Selection s){select(s);tabs->setCurrentIndex(0);if(s.type=="load")editLoad(model_.load(s.id),true);else if(s.type=="hinge"||s.type=="support")showJointFreeBody();};
    canvas_->onTemplate=[this](const TemplatePlacement&p){QVector<QString> ids;if(!perform("模板已放置，共用节点与边已合并，可撤销",[&](Model&m){ids=m.addStructure(p.type,p.origin,p.width,p.height,p.type=="triangle",true,p.inverted,canvas_->nodeSnapping);}))return false;findChild<QPushButton*>("tool_select")->click();QVector<Selection> items;for(const auto&id:ids)items<<Selection{"member",id};selectMany(items);canvas_->fit();return true;};
    canvas_->onMember=[this](QPointF a,QPointF b){QString id;bool ok=perform("杆件已添加",[&](Model&m){id=m.addMember(a,b);});if(ok)select({"member",id});return ok;};
    canvas_->onMove=[this](QString id,QPointF p){const auto type=canvas_->selection.isNode()&&canvas_->selection.id==id?canvas_->selection.type:QString("node");QVector<Selection> result;if(perform("节点已移动或合并，可撤销",[&](Model&m){result=SelectionEditor::translate(m,{{type,id}},p-m.node(id).p,canvas_->nodeSnapping);}))selectMany(result);};
    canvas_->onMoveMember=[this](QString id,QPointF delta){QVector<Selection> result;if(perform("杆件已移动或连接，可撤销",[&](Model&m){result=SelectionEditor::translate(m,{{"member",id}},delta,canvas_->nodeSnapping);}))selectMany(result);};
    canvas_->onResizeEdge=[this](QString id,QPointF delta){QVector<Selection> result;if(perform("矩形宽高已调整，可撤销",[&](Model&m){const auto constrained=StructureTools::rectangleDelta(m,id,delta);if(!constrained)throw ModelError("所选边不再属于矩形，请重新选择。");result=SelectionEditor::translate(m,{{"member",id}},*constrained,canvas_->nodeSnapping);}))selectMany(result);};
    canvas_->onMoveLoad=[this](QString id,QString member,double t){perform("荷载位置已更新",[&](Model&m){m.moveLoad(id,member,t);},{"load",id});};
    canvas_->onMessage=[this](QString s){statusBar()->showMessage(s);};
    setStyleSheet("QMainWindow,QWidget{font-size:14px;color:#304b59;}QMainWindow{background:white;}QToolBar{background:#ffffff;border:0;border-bottom:1px solid #dde5e9;padding:8px;spacing:9px;}QPushButton{padding:8px;border:1px solid #dce4e8;border-radius:5px;background:white;}QPushButton:hover{background:#f0f6f3;}QPushButton:checked{background:#e5f3ed;color:#126f60;border-color:#b6d8ca;}QPushButton:disabled{color:#aab7be;}QLineEdit,QComboBox{padding:7px;border:1px solid #d9e3e8;border-radius:4px;background:white;}QScrollArea{border:0;border-left:1px solid #e5ebef;}QStatusBar{background:white;border-top:1px solid #dfe7eb;}QLabel#heading{font-size:19px;font-weight:600;color:#126f60;}");
    setStyleSheet(styleSheet()+R"(
        QLineEdit[numberInput="true"] {
            color:#17212b; background-color:#ffffff;
            padding:4px 6px; margin:0px;
            selection-color:#ffffff; selection-background-color:#176d5e;
        }
        QLineEdit[numberInput="true"]:focus { border-color:#176d5e; }
        QLineEdit[numberInput="true"]:read-only {
            color:#374151; background-color:#f3f6f8;
        }
    )");
    refresh();statusBar()->showMessage(dirty_?"已恢复本机暂存模型，请保存到 JSON 文件。":"就绪：空白处拖框可多选，Shift 点击增减对象，Ctrl+A 全选，拖动已选对象可整体平移。",10000);
}
bool MainWindow::perform(const QString&message,const std::function<void(Model&)>&mutate,Selection selected){
    try{Model next=model_;mutate(next);next=Model::fromJson(next.toJson());undo_.push_back(model_);if(undo_.size()>80)undo_.removeFirst();redo_.clear();model_=std::move(next);dirty_=true;if(!selected.empty()){selected_=selected;selections_={selected};}refresh();autosave();statusBar()->showMessage(message,5000);return true;}
    catch(const std::exception&e){QMessageBox::warning(this,"操作未完成",QString::fromUtf8(e.what()));canvas_->update();return false;}
}
bool MainWindow::eventFilter(QObject*object,QEvent*event){
    if(event->type()!=QEvent::ShortcutOverride&&event->type()!=QEvent::KeyPress)return QMainWindow::eventFilter(object,event);
    auto*key=static_cast<QKeyEvent*>(event);auto*widget=qobject_cast<QWidget*>(object);const auto modifiers=key->modifiers();
    const bool plainBackspace=key->key()==Qt::Key_Backspace&&!(modifiers&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier));
    const bool command=(modifiers&Qt::ControlModifier)&&!(modifiers&(Qt::AltModifier|Qt::MetaModifier|Qt::ShiftModifier))&&(key->key()==Qt::Key_A||key->key()==Qt::Key_C||key->key()==Qt::Key_V||key->key()==Qt::Key_D);
    if((!plainBackspace&&!command)||!widget||widget->window()!=this||QApplication::activeModalWidget()||(plainBackspace&&selected_.empty()))return QMainWindow::eventFilter(object,event);
    for(auto*w=widget;w&&w!=this;w=w->parentWidget())if(dynamic_cast<NumberEdit*>(w)||qobject_cast<QLineEdit*>(w)||qobject_cast<QTextEdit*>(w)||qobject_cast<QPlainTextEdit*>(w)||qobject_cast<QAbstractSpinBox*>(w)||(qobject_cast<QComboBox*>(w)&&qobject_cast<QComboBox*>(w)->isEditable()))return QMainWindow::eventFilter(object,event);
    key->accept();if(event->type()==QEvent::KeyPress&&!key->isAutoRepeat()){if(plainBackspace)removeSelection();else if(key->key()==Qt::Key_A)canvas_->selectAll();else if(key->key()==Qt::Key_C)copySelection();else if(key->key()==Qt::Key_V)pasteSelection();else transformSelection(true);}return true;
}
void MainWindow::select(Selection s){selectMany(s.empty()?QVector<Selection>{}:QVector<Selection>{s});}
void MainWindow::setCanvasDisplay(const CanvasDisplayOptions&options,bool save){
    canvas_->display=options;canvas_->labels=true;canvas_->dimensions=true;if(save)options.save();
    {QSignalBlocker blocked(displayPreset_);displayPreset_->setCurrentIndex(displayPreset_->findData(options.presetKey()));}
    if(auto*a=findChild<QAction*>("showDimensions")){QSignalBlocker blocked(a);a->setChecked(options.segmentLengths||options.totalLengths);}
    if(auto*a=findChild<QAction*>("showLabels")){QSignalBlocker blocked(a);a->setChecked(true);}canvas_->update();
}
void MainWindow::canvasDisplaySettings(){const auto value=editCanvasDisplay(this,canvas_->display);if(value)setCanvasDisplay(*value);else{QSignalBlocker blocked(displayPreset_);displayPreset_->setCurrentIndex(displayPreset_->findData(canvas_->display.presetKey()));}}
void MainWindow::selectMany(const QVector<Selection>&items){selections_=SelectionEditor::normalize(model_,items);selected_=selections_.isEmpty()?Selection{}:selections_.last();canvas_->selection=selected_;canvas_->selections=selections_;properties();canvas_->update();}
void MainWindow::refresh(){
    {QSignalBlocker blocker(coordinateMode_);coordinateMode_->setCurrentIndex(model_.symbolicCoordinates()?1:0);coordinateMode_->setToolTip(model_.lengthParameter.isEmpty()?"直接输入实际米数":model_.symbolicCoordinates()?"符号坐标参数："+model_.lengthParameter:"数值换算："+model_.lengthParameter+"="+f(model_.lengthReference)+" m");}
    try{if(selected_.isNode()){const auto&node=model_.node(selected_.id);if((selected_.type=="hinge"&&!node.hinge)||(selected_.type=="support"&&node.support.isEmpty()))selected_={};}else if(selected_.type=="member")model_.member(selected_.id);else if(selected_.type=="load")model_.load(selected_.id);}catch(const std::exception&){selected_={};}
    if(selected_.empty())selections_.clear();else if(selections_.size()<=1||std::none_of(selections_.cbegin(),selections_.cend(),[&](const Selection&s){return s.type==selected_.type&&s.id==selected_.id;}))selections_={selected_};
    QVector<Selection> valid;for(const auto&s:selections_)try{const auto one=SelectionEditor::normalize(model_,{s});if(!one.isEmpty())valid<<one.first();}catch(const std::exception&){}selections_=valid;selected_=valid.isEmpty()?Selection{}:valid.last();canvas_->selections=selections_;
    setWindowTitle(model_.name+(dirty_?" *":"")+" — 杆间 C++ v0.18.0 · 模板吸附与矩形编辑版");canvas_->selection=selected_;canvas_->update();undoAction_->setEnabled(!undo_.isEmpty());redoAction_->setEnabled(!redo_.isEmpty());
    stats_->setText(QString("%1 节点 · %2 杆件 · %3 载荷").arg(model_.nodes.size()).arg(model_.members.size()).arg(model_.loads.size()));
    if(auto*snap=findChild<QAction*>("gridSnap"))snap->setText("吸附当前可见网格");
    QSignalBlocker blocker(tree_);tree_->clear();auto*ns=new QTreeWidgetItem(tree_,{"节点"});auto*ms=new QTreeWidgetItem(tree_,{"杆件"});auto*ls=new QTreeWidgetItem(tree_,{"载荷"});
    auto row=[&](QTreeWidgetItem*parent,QString type,QString id,QString info){auto*i=new QTreeWidgetItem(parent,{id,info});i->setData(0,Qt::UserRole,type);i->setData(0,Qt::UserRole+1,id);};
    for(const auto&n:model_.nodes)row(ns,"node",n.id,QString("(%1, %2)%3").arg(model_.distanceText(n.p.x()),model_.distanceText(n.p.y()),n.hinge?" 内铰":""));
    for(const auto&m:model_.members)row(ms,"member",m.id,model_.distanceText(model_.length(m.id))+" m");
    for(const auto&l:model_.loads) { row(ls,"load",l.id,loadName(l)+" "+(l.type=="moment"?model_.loadText(l,"mz"):"("+model_.loadText(l,l.type=="uniform"?"qx":"fx")+", "+model_.loadText(l,l.type=="uniform"?"qy":"fy")+")")); }
    auto*js=new QTreeWidgetItem(tree_,{"内铰 / 支座"});for(const auto&n:model_.nodes){if(n.hinge){auto*i=new QTreeWidgetItem(js,{"内铰 "+n.id,QString::number(model_.degree(n.id))+" 杆铰接"});i->setData(0,Qt::UserRole,"hinge");i->setData(0,Qt::UserRole+1,n.id);}if(!n.support.isEmpty()){auto*i=new QTreeWidgetItem(js,{"支座 "+n.id,n.support=="fixed"?"固定端":n.support=="pin"?"铰支座":"活动铰"});i->setData(0,Qt::UserRole,"support");i->setData(0,Qt::UserRole+1,n.id);}}
    tree_->expandAll();properties();
}
void MainWindow::properties(){
    auto* old=properties_->takeWidget();if(old)old->deleteLater();auto*body=new QWidget;auto*box=new QVBoxLayout(body);box->setContentsMargins(18,20,18,18);box->setSpacing(12);box->setSizeConstraint(QLayout::SetMinAndMaxSize);properties_->setWidget(body);
    if(selections_.size()>1){
        auto*h=plain("已选择 "+QString::number(selections_.size())+" 项");h->setObjectName("heading");box->addWidget(h);const auto nodes=SelectionEditor::affectedNodes(model_,selections_);int bars=0,loads=0;for(const auto&s:selections_){bars+=s.type=="member";loads+=s.type=="load";}auto*summary=plain(QString("%1 根杆件 · %2 个节点 · %3 项已选荷载\n相关节点、支座和附着荷载会随结构一起平移或复制；共享节点只移动一次。").arg(bars).arg(nodes.size()).arg(loads));summary->setObjectName("selectionSummary");box->addWidget(summary);
        auto*move=button("整体平移",box);move->setObjectName("groupMove");connect(move,&QPushButton::clicked,this,[this]{transformSelection(false);});
        auto*duplicate=button("复制并平移",box);duplicate->setObjectName("groupDuplicate");connect(duplicate,&QPushButton::clicked,this,[this]{transformSelection(true);});
        auto*copy=button("复制（Ctrl+C）",box);copy->setObjectName("groupCopy");connect(copy,&QPushButton::clicked,this,[this]{copySelection();});
        auto*remove=button("删除所选（Backspace）",box);remove->setObjectName("groupBackspace");connect(remove,&QPushButton::clicked,this,[this]{removeSelection();});
        auto*clear=button("清除选择",box);clear->setObjectName("clearSelection");connect(clear,&QPushButton::clicked,this,[this]{select({});});box->addWidget(plain("选择 / 移动工具中，在空白处拖出矩形框选；Shift 或 Ctrl 点击可增减对象。拖动已选对象可整体平移，Ctrl+A 全选。矩形边杆可拖动调宽高，Alt 拖边整体平移。"));box->addStretch();return;
    }
    if(selected_.empty()){auto*h=plain("从一个节点，搭起结构");h->setObjectName("heading");box->addWidget(h);box->addWidget(plain("用顶部“数值建模”菜单输入杆件坐标、荷载和支座，无需点选画布。\n\n选择杆件后可直接修改两端坐标；拖动杆件中部可平移。双击荷载可编辑。\n\n也可在“模型列表”中选择对象。空白处拖框、Shift 点击可多选；Ctrl+A 全选；Ctrl+C / Ctrl+V 复制粘贴；Ctrl+D 复制并平移。\n\n设置支座和荷载后，点击顶部“剪力图”或“弯矩图”，输入杆段起终点坐标。"));box->addStretch();return;}
    Selection current=selected_;auto*heading=plain(current.id+" · "+(current.isNode()?(current.type=="hinge"?"内铰属性":current.type=="support"?"支座属性":"节点属性"):current.type=="member"?"杆件属性":loadName(model_.load(current.id))));heading->setObjectName("heading");box->addWidget(heading);
    if(current.isNode()){
        Node n=model_.node(current.id);auto*form=new QFormLayout;auto*x=geometryField(model_,n.p.x()),*y=geometryField(model_,n.p.y());x->setObjectName("nodeX");y->setObjectName("nodeY");x->setAccessibleName("节点 X 坐标");y->setAccessibleName("节点 Y 坐标");form->addRow("X / m",x);form->addRow("Y / m",y);box->addLayout(form);
        auto*update=button("更新坐标",box);connect(update,&QPushButton::clicked,this,[=]{if(!validNumbers(body))return;QPointF p(x->value(),y->value());perform("坐标已更新",[&](Model&m){m.moveNode(n.id,p);});});
        auto*hinge=button(n.hinge?"内铰 · 改为刚接":"刚接 · 改为内铰",box);hinge->setEnabled(n.hinge||model_.degree(n.id)>=2);connect(hinge,&QPushButton::clicked,this,[=]{perform("连接方式已更新",[&](Model&m){m.toggleHinge(n.id);},{n.hinge?"node":"hinge",n.id});});
        auto*joint=button(n.hinge?"查看铰链受力图":"查看节点受力图",box);joint->setObjectName("nodeFreeBody");connect(joint,&QPushButton::clicked,this,[this]{showJointFreeBody();});
        box->addWidget(plain("支座约束"));auto*support=new QComboBox;support->setObjectName("supportConstraint");support->addItem("无支座","");support->addItem("固定铰支座","pin");support->addItem("活动铰支座（约束 Y）","roller");support->addItem("固定端","fixed");support->setCurrentIndex(support->findData(n.support));support->setAccessibleName("支座约束");box->addWidget(support);
        connect(support,&QComboBox::currentIndexChanged,this,[=](int){QString type=support->currentData().toString();if(!perform("支座已更新",[&](Model&m){m.setSupport(n.id,type);},{type.isEmpty()?(n.hinge?"hinge":"node"):"support",n.id}))properties();});
        if(n.support=="fixed"){
            auto*direction=new QComboBox;direction->setObjectName("supportDirection");direction->setAccessibleName("固定端墙面方向");
            direction->addItem("下方（水平墙面）","down");direction->addItem("上方（水平墙面）","up");direction->addItem("左侧（竖直墙面）","left");direction->addItem("右侧（竖直墙面）","right");
            direction->setCurrentIndex(direction->findData(n.supportDirection));box->addWidget(plain("固定端墙面方向"));box->addWidget(direction);
            connect(direction,&QComboBox::currentIndexChanged,this,[=](int){auto value=direction->currentData().toString();perform("固定端方向已更新",[&](Model&m){m.setSupportDirection(n.id,value);});});
            box->addWidget(plain("水平悬臂梁选左侧或右侧；竖直悬臂杆选下方或上方。四种朝向均约束 X、Y 位移和转动。"));
        }
        box->addWidget(plain("固定铰约束 X、Y 位移，不会自动把连接变成内铰。活动铰目前只约束全局 Y 位移。"));
    }else if(current.type=="member"){
        Member m=model_.member(current.id);Node a=model_.node(m.a),b=model_.node(m.b);auto d=b.p-a.p;
        box->addWidget(plain("长度："+model_.distanceText(model_.length(m.id))+" m\n方向角："+f(std::atan2(d.y(),d.x())*180/3.141592653589793)+"°"));
        auto* form=new QFormLayout;
        auto* ax=geometryField(model_,a.p.x()),*ay=geometryField(model_,a.p.y()),*bx=geometryField(model_,b.p.x()),*by=geometryField(model_,b.p.y());
        ax->setObjectName("memberAx");ay->setObjectName("memberAy");bx->setObjectName("memberBx");by->setObjectName("memberBy");
        form->addRow("起点 X / m",ax);form->addRow("起点 Y / m",ay);form->addRow("终点 X / m",bx);form->addRow("终点 Y / m",by);box->addLayout(form);
        auto*update=button("更新杆件坐标",box);connect(update,&QPushButton::clicked,this,[=]{if(!validNumbers(body))return;auto p=QPointF(ax->value(),ay->value()),q=QPointF(bx->value(),by->value());perform("杆件坐标已更新",[&](Model&model){model.setMemberEndpoints(m.id,p,q);});});
        auto*applyLength=button("设置杆件长度",box);applyLength->setObjectName("editMemberLength");connect(applyLength,&QPushButton::clicked,this,[this,id=m.id]{editMemberLength(id);});
        auto*shear=button("查看剪力图",box);shear->setObjectName("memberShear");connect(shear,&QPushButton::clicked,this,[this]{showShear();});
        auto*moment=button("查看弯矩图",box);moment->setObjectName("memberMoment");connect(moment,&QPushButton::clicked,this,[this]{showMoment();});
        auto*axial=button("查看轴力图",box);axial->setObjectName("memberAxial");connect(axial,&QPushButton::clicked,this,[this]{showAxial();});
        auto*body=button("查看受力分析图",box);body->setObjectName("memberFreeBody");connect(body,&QPushButton::clicked,this,[this]{showFreeBody();});
        for(const auto&chain:Dimensions::diagramChains(model_))if(chain.memberIds.contains(m.id)){
            auto*whole=button("查看整段内力图（含内铰）",box);whole->setObjectName("memberChainDiagram");connect(whole,&QPushButton::clicked,this,[this]{showMoment();});
            box->addWidget(plain("整段："+chain.memberIds.join(" → ")+"，总长 "+model_.distanceText(chain.length)+" m。打开后可切换单根杆件。"));break;
        }
        box->addWidget(plain(StructureTools::rectangleDelta(model_,m.id,{})?"拖动此边调整矩形宽高，邻边保持直角。全选四边后 Alt 拖边可整体平移；荷载和支座随节点移动，Ctrl+Z 撤销。":"拖动杆件中部可整体平移。修改共享端点时，相连杆件、支座和节点荷载会一起跟随；Ctrl+Z 撤销。"));
        for(const auto&n:QVector<Node>{a,b}){auto*edit=button("编辑端点 "+n.id+" / 支座",box);connect(edit,&QPushButton::clicked,this,[=]{select({"node",n.id});});}
    }else{
        Load l=model_.load(current.id);auto p=model_.position(l);QString target=l.nodeId.isEmpty()?"杆件 "+l.memberId:"节点 "+l.nodeId;box->addWidget(plain("作用对象："+target+QString("\n作用位置：(%1, %2) m").arg(model_.distanceText(p.x()),model_.distanceText(p.y()))));
        QStringList positions,full;
        for(const auto&distance:Dimensions::loadDistances(model_,l)){
            positions<<distance.positionLabel+"：\n距"+distance.fromLabel+"："+model_.distanceText(distance.from)+" m\n距"+distance.toLabel+"："+model_.distanceText(distance.to)+" m";
            full<<distance.positionLabel+"："+distance.fromLabel+"="+model_.distanceInput(distance.from)+"；"+distance.toLabel+"="+model_.distanceInput(distance.to);
        }
        if(!positions.isEmpty()){auto*distances=plain(positions.join("\n\n"));distances->setObjectName("loadEndDistances");distances->setTextInteractionFlags(Qt::TextSelectableByMouse);distances->setToolTip(full.join("\n"));box->addWidget(distances);}
        if(l.type=="moment")box->addWidget(plain("力偶矩："+model_.loadText(l,"mz")+" kN·m\n逆时针为正；符号箭头仅为参考。"));
        else if(l.type=="uniform")box->addWidget(plain(QString("qx = %1，qy = %2 kN/m\n区段：%3–%4 m").arg(model_.loadText(l,"qx"),model_.loadText(l,"qy"),model_.distanceText(l.start*model_.length(l.memberId)),model_.distanceText(l.end*model_.length(l.memberId)))));
        else box->addWidget(plain(QString("Fx = %1，Fy = %2 kN").arg(model_.loadText(l,"fx"),model_.loadText(l,"fy"))));
        auto*edit=button("编辑"+loadName(l),box);connect(edit,&QPushButton::clicked,this,[=]{editLoad(l,true);});
    }
    if(current.type!="load"){
        for(const auto&type:QStringList{"point","uniform","moment"}){if(type=="uniform"&&current.isNode())continue;Load l;l.type=type;if(current.isNode())l.nodeId=current.id;else l.memberId=current.id;auto*b=button("添加"+loadName(l),box);connect(b,&QPushButton::clicked,this,[=]{editLoad(l);});}
    }
    auto*del=button(current.type=="load"?(model_.load(current.id).type=="moment"?"删除这项力偶":"删除这项载荷"):current.type=="hinge"?"移除内铰（保留杆件）":current.type=="support"?"移除支座（保留杆件）":current.type=="node"?"删除节点及相连杆件":"删除这根杆件",box);del->setStyleSheet("color:#b04e42;border-color:#edd5cf;");connect(del,&QPushButton::clicked,this,[this]{removeSelection();});box->addStretch();
}
void MainWindow::history(bool redo){auto&from=redo?redo_:undo_;auto&to=redo?undo_:redo_;if(from.isEmpty())return;to.push_back(model_);model_=from.takeLast();selected_={};dirty_=true;refresh();autosave();statusBar()->showMessage(redo?"已重做":"已撤销",4000);}
void MainWindow::removeSelection(){if(selected_.empty()){statusBar()->showMessage("请先选择一个节点、杆件或载荷。",4000);return;}const auto items=selections_.isEmpty()?QVector<Selection>{selected_}:selections_;canvas_->setTool(canvas_->tool);if(perform("已删除，可撤销恢复",[&](Model&m){SelectionEditor::remove(m,items);}))select({});}
void MainWindow::copySelection(){
    if(selections_.isEmpty()){statusBar()->showMessage("请先选择要复制的杆件或荷载。",5000);return;}
    try{const auto snapshot=SelectionEditor::snapshot(model_,selections_);QJsonArray items;for(const auto&s:snapshot.second)items<<QJsonObject{{"type",s.type},{"id",s.id}};
        const auto bytes=QJsonDocument(QJsonObject{{"version",1},{"model",snapshot.first.toJson()},{"selection",items}}).toJson(QJsonDocument::Compact);auto*mime=new QMimeData;mime->setData("application/x-rod-studio-selection",bytes);QApplication::clipboard()->setMimeData(mime);statusBar()->showMessage("已复制所选对象；Ctrl+V 设置粘贴位移。",6000);
    }catch(const std::exception&e){QMessageBox::warning(this,"复制未完成",QString::fromUtf8(e.what()));}
}
void MainWindow::pasteSelection(){
    const auto*mime=QApplication::clipboard()->mimeData();if(!mime||!mime->hasFormat("application/x-rod-studio-selection")){statusBar()->showMessage("剪贴板中没有杆间结构，请先选择对象并按 Ctrl+C。",5000);return;}
    try{const auto bytes=mime->data("application/x-rod-studio-selection");if(bytes.size()>2*1024*1024)throw ModelError("复制数据超过 2 MB。");QJsonParseError error;const auto doc=QJsonDocument::fromJson(bytes,&error);if(error.error!=QJsonParseError::NoError||!doc.isObject()||doc.object()["version"].toInt()!=1||!doc.object()["selection"].isArray())throw ModelError("剪贴板中的结构数据无效。");const auto object=doc.object();const auto source=Model::fromJson(object["model"].toObject());QVector<Selection> items;for(const auto&entry:object["selection"].toArray()){const auto s=entry.toObject();items<<Selection{s["type"].toString(),s["id"].toString()};}transformSelection(true,&source,SelectionEditor::normalize(source,items));}catch(const std::exception&e){QMessageBox::warning(this,"粘贴未完成",QString::fromUtf8(e.what()));}
}
void MainWindow::transformSelection(bool copying,const Model*source,QVector<Selection> items){
    const Model original=source?*source:model_;if(!source)items=selections_;if(items.isEmpty()){statusBar()->showMessage("请先选择要编辑的对象。",5000);return;}
    QDialog dialog(this);dialog.setObjectName("groupTransform");dialog.setWindowTitle(copying?"复制并平移所选对象":"整体平移所选对象");auto*layout=new QVBoxLayout(&dialog);layout->addWidget(plain("位移按当前坐标模式输入。节点、连接、支座和附着荷载一起处理；共享节点不会重复移动。"));auto*form=new QFormLayout;auto*dx=geometryField(model_,copying?std::max(2.,SelectionEditor::bounds(original,items).width()+1):0),*dy=geometryField(model_,0);dx->setObjectName("groupDeltaX");dy->setObjectName("groupDeltaY");form->addRow("X 方向位移 / m",dx);form->addRow("Y 方向位移 / m",dy);layout->addLayout(form);auto*error=plain("");error->setObjectName("groupTransformError");error->setStyleSheet("color:#b04e42");layout->addWidget(error);auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText(copying?"复制":"平移");buttons->button(QDialogButtonBox::Cancel)->setText("取消");layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(!validNumbers(&dialog))return;try{const QPointF delta(dx->value(),dy->value());if(!copying&&delta.isNull())throw ModelError("位移为 0，请输入平移距离。");Model next=model_;QVector<Selection> result=items;if(copying)result=SelectionEditor::duplicate(next,original,items,delta);else SelectionEditor::translate(next,items,delta);if(perform(copying?"所选对象已复制，可撤销":"所选对象已整体平移，可撤销",[&](Model&m){m=next;})){selectMany(result);canvas_->fit();dialog.accept();}}catch(const std::exception&e){error->setText(QString::fromUtf8(e.what()));}});dialog.exec();
}
void MainWindow::addStructure(const QString&type){
    QDialog dialog(this);dialog.setObjectName("structureTemplate");dialog.setWindowTitle(type=="triangle"?"添加三杆三角形":type=="rectangle"?"添加四杆矩形":"添加四杆正方形");dialog.resize(560,560);auto*layout=new QVBoxLayout(&dialog);
    layout->addWidget(plain("模板添加到当前模型，原有结构保留；可撤销。尺寸使用当前坐标模式。"));
    double right=0;for(const auto&n:model_.nodes)right=std::max(right,n.p.x());
    auto*form=new QFormLayout;auto*x=geometryField(model_,model_.nodes.isEmpty()?0:right+3);x->setObjectName("templateOriginX");auto*y=geometryField(model_,0);y->setObjectName("templateOriginY");
    auto*width=geometryField(model_,type=="triangle"?6:4,.001,10000);width->setObjectName("templateWidth");auto*height=geometryField(model_,4,.001,10000);height->setObjectName("templateHeight");
    form->addRow("左下角 X / m",x);form->addRow("左下角 Y / m",y);form->addRow(type=="triangle"?"底边宽度 / m":type=="rectangle"?"宽度 / m":"边长 / m",width);if(type!="square")form->addRow("高度 / m",height);else height->deleteLater();
    auto*connection=new QComboBox;connection->setObjectName("templateConnection");connection->addItem("角点刚接","rigid");connection->addItem("角点内铰（两杆连接）","hinged");connection->setCurrentIndex(type=="triangle"?1:0);form->addRow("连接方式",connection);layout->addLayout(form);
    auto*supports=new QCheckBox("独立放置时添加左铰、右侧 Y 活动支座");supports->setObjectName("templateSupports");supports->setChecked(true);layout->addWidget(supports);
    auto*inverted=new QCheckBox("倒三角形");inverted->setObjectName("templateInverted");if(type=="triangle")layout->addWidget(inverted);else{inverted->setParent(&dialog);inverted->hide();}
    auto*merge=new QCheckBox("合并已有节点与共用边，保留已有连接和支座");merge->setObjectName("templateMerge");merge->setChecked(canvas_->nodeSnapping);layout->addWidget(merge);
    layout->addWidget(plain(type=="triangle"?"三角形由底边及两根斜杆组成。默认三角点内铰、左铰支座和右侧 Y 活动支座，可计算各杆内力及节点受力；杆上也可添加集中力、均布荷载和力偶。":"矩形 / 正方形由四根边杆闭合组成，放置后可拖边调整宽高。全刚接框架一般超静定；四角全铰接的无斜撑方框存在机构。模板用于建模，求解状态取决于连接与约束。"));
    auto*error=plain("");error->setObjectName("templateError");error->setStyleSheet("color:#b04e42");layout->addWidget(error);auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText("添加模板");buttons->button(QDialogButtonBox::Cancel)->setText("取消");layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(!validNumbers(&dialog))return;try{Model next=model_;const auto ids=next.addStructure(type,{x->value(),y->value()},width->value(),type!="square"?height->value():width->value(),connection->currentData()=="hinged",supports->isChecked(),inverted->isChecked(),merge->isChecked());if(perform("结构模板已添加，可撤销",[&](Model&m){m=next;},{"member",ids.first()})){canvas_->fit();dialog.accept();}}catch(const std::exception&e){error->setText(QString::fromUtf8(e.what()));}});dialog.exec();
}
void MainWindow::showJointFreeBody(){
    if(model_.members.isEmpty()){QMessageBox::information(this,"铰链受力图","请先添加杆件或打开模型。");return;}
    QString id=selected_.isNode()?selected_.id:QString();JointFreeBodyDialog dialog(model_,id,this);dialog.exec();
}
void MainWindow::preciseMember(){
    QDialog dialog(this);dialog.setWindowTitle("按坐标添加杆件");auto*layout=new QVBoxLayout(&dialog);auto*form=new QFormLayout;
    layout->addWidget(plain(model_.symbolicCoordinates()?"符号坐标：使用 "+model_.lengthParameter+"，例如 2*"+model_.lengthParameter+"；纯数字表示该参数的倍数。":"数值坐标：直接输入实际米数。需要未知长度时，请在左侧切换为符号坐标。"));
    auto*ax=geometryField(model_,0),*ay=geometryField(model_,0),*bx=geometryField(model_,4/model_.coordinateScale()),*by=geometryField(model_,0);
    ax->setObjectName("newMemberAx");ay->setObjectName("newMemberAy");bx->setObjectName("newMemberBx");by->setObjectName("newMemberBy");
    form->addRow("起点 X / m",ax);form->addRow("起点 Y / m",ay);form->addRow("终点 X / m",bx);form->addRow("终点 Y / m",by);layout->addLayout(form);
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText("添加杆件");buttons->button(QDialogButtonBox::Cancel)->setText("取消");layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&dialog]{if(validNumbers(&dialog))dialog.accept();});connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    while(dialog.exec()==QDialog::Accepted){QString id;
        if(perform("杆件已添加",[&](Model&model){model.adoptGeometryExpressions({ax->text(),ay->text(),bx->text(),by->text()});id=model.addMember({model.distanceValue(ax->text()),model.distanceValue(ay->text())},{model.distanceValue(bx->text()),model.distanceValue(by->text())});})){select({"member",id});canvas_->fit();break;}
    }
}
void MainWindow::symbolicLengthSettings(){coordinateSettings();}
void MainWindow::coordinateSettings(int requestedMode){
    QDialog dialog(this);dialog.setObjectName("coordinateSettingsDialog");dialog.setWindowTitle("坐标模式与参数");auto*layout=new QVBoxLayout(&dialog);auto*form=new QFormLayout;
    layout->addWidget(plain("数值坐标直接输入米；符号坐标可用 a、L、b 等自定名称。两套坐标通过参考长度换算，切换保留原来的符号几何，可随时切回。"));
    auto*mode=new QComboBox;mode->setObjectName("coordinateModeChoice");mode->addItem("数值坐标（m）");mode->addItem("符号坐标（自定参数）");mode->setCurrentIndex(requestedMode<0?(model_.symbolicCoordinates()?1:0):requestedMode);form->addRow("使用方式",mode);
    auto*field=new QLineEdit(model_.lengthParameter.isEmpty()?"a":model_.lengthParameter);field->setObjectName("geometryParameter");field->setPlaceholderText("如 a、L、b，不使用 s");form->addRow("长度符号",field);
    auto*reference=number(model_.lengthReference,.0000001,1e9);reference->setObjectName("geometryReference");form->addRow("1 个长度参数 =（m）",reference);layout->addLayout(form);
    auto*info=plain("");info->setObjectName("coordinateModeInfo");layout->addWidget(info);
    auto update=[&]{const bool active=mode->currentIndex()==1||!model_.lengthParameter.isEmpty();field->setEnabled(mode->currentIndex()==1);reference->setEnabled(active);info->setText(active?"例如 L=2 m：同一位置可显示为 4 m 或 2*L。数值模式计算会按此参考值换算长度与相关荷载。":"当前为普通数值模型，直接使用米，无需长度参数。");};
    connect(mode,&QComboBox::currentIndexChanged,&dialog,[&](int){update();});update();
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText("应用");buttons->button(QDialogButtonBox::Cancel)->setText("取消");layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(validNumbers(&dialog))dialog.accept();});connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    while(dialog.exec()==QDialog::Accepted){const bool numeric=mode->currentIndex()==0;const auto name=numeric?model_.lengthParameter:field->text().trimmed();
        if(perform("坐标模式已更新",[&](Model&model){if(!numeric&&name.isEmpty())throw ModelError("请填写长度符号，例如 L。");model.setCoordinateOptions(numeric,name,reference->value());})){canvas_->fit();break;}
    }
}
void MainWindow::editMemberLength(const QString&memberId){
    QDialog dialog(this);dialog.setWindowTitle("设置杆件长度");auto*layout=new QVBoxLayout(&dialog);
    layout->addWidget(plain("按当前坐标模式输入杆长：数值模式填实际米数；符号模式填所选长度参数的倍数。保持起点和方向，移动终点；共享终点的相连杆件会一起改变。"));
    auto*field=geometryField(model_,model_.length(memberId),.001,20000);field->setObjectName("memberLength");field->setAccessibleName("杆件长度");layout->addWidget(field);
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText("更新杆件长度");layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(validNumbers(&dialog))dialog.accept();});connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    while(dialog.exec()==QDialog::Accepted)if(perform("杆件长度已更新",[&](Model&model){model.setMemberLength(memberId,field->text());}))break;
}
void MainWindow::showShear(){
    if(model_.members.isEmpty()){QMessageBox::information(this,"请先添加杆件","先输入杆件起终点坐标，并设置支座和荷载，再计算剪力图。");return;}
    QString id=selected_.type=="member"?selected_.id:QString();
    if(selected_.isNode())for(const auto&bar:model_.members)if(bar.a==selected_.id||bar.b==selected_.id){id=bar.id;break;}
    ShearDialog dialog(model_,id,this);dialog.exec();
}
void MainWindow::showMoment(){
    if(model_.members.isEmpty()){QMessageBox::information(this,"请先添加杆件","先输入杆件起终点坐标，并设置支座和荷载，再计算弯矩图。");return;}
    QString id=selected_.type=="member"?selected_.id:QString();
    if(selected_.isNode())for(const auto&bar:model_.members)if(bar.a==selected_.id||bar.b==selected_.id){id=bar.id;break;}
    ShearDialog dialog(model_,id,this,true);dialog.exec();
}
void MainWindow::showAxial(){
    if(model_.members.isEmpty()){QMessageBox::information(this,"请先添加杆件","先添加杆件，并设置支座和荷载，再计算轴力图。");return;}
    QString id=selected_.type=="member"?selected_.id:QString();
    if(selected_.isNode())for(const auto&bar:model_.members)if(bar.a==selected_.id||bar.b==selected_.id){id=bar.id;break;}
    ShearDialog dialog(model_,id,this,false,true);dialog.exec();
}
void MainWindow::showFreeBody(){
    if(selected_.isNode()){showJointFreeBody();return;}
    if(model_.members.isEmpty()){QMessageBox::information(this,"请先添加杆件","请先建立杆件模型，再生成受力分析图。");return;}
    QString id=selected_.type=="member"?selected_.id:QString();
    if(selected_.isNode())for(const auto&bar:model_.members)if(bar.a==selected_.id||bar.b==selected_.id){id=bar.id;break;}
    FreeBodyDialog dialog(model_,id,this);dialog.exec();
}
void MainWindow::canvasAction(const QString&tool,const Hit&h){
    if(h.type!="node"&&h.type!="member"){statusBar()->showMessage("请点击已有节点或杆件。",4000);return;}
    if(tool=="point"||tool=="uniform"||tool=="moment"){
        if(tool=="uniform"&&h.type!="member"){statusBar()->showMessage("请点击杆件中部以设置均布载荷。",4000);return;}
        Load l;l.type=tool;if(h.type=="node")l.nodeId=h.id;else{l.memberId=h.id;l.t=h.t;}
        editLoad(l);return;
    }
    QString id;bool ok=perform(tool=="hinge"?"连接方式已更新":"支座已设置",[&](Model&m){id=h.type=="node"?h.id:m.split(h.id,h.point);if(tool=="hinge")m.toggleHinge(id);else {m.setSupport(id,tool);if(tool=="fixed")m.setSupportDirection(id,findChild<QComboBox*>("placementDirection")->currentData().toString());}});if(ok)select({tool=="hinge"?(model_.node(id).hinge?"hinge":"node"):"support",id});
}
void MainWindow::preciseLoad(const QString& type){
    if(model_.members.isEmpty()){QMessageBox::information(this,"请先添加杆件","先用“坐标绘杆”添加杆件，再输入荷载。");return;}
    Load l;l.type=type;
    if(selected_.type=="member")l.memberId=selected_.id;
    else if(selected_.isNode()&&type!="uniform")l.nodeId=selected_.id;
    else l.memberId=model_.members.first().id;
    editLoad(l);
}
void MainWindow::preciseSupport(){
    if(model_.nodes.isEmpty()){QMessageBox::information(this,"请先添加杆件","先用“坐标绘杆”添加杆件，再设置节点支座。");return;}
    QDialog dialog(this);dialog.setWindowTitle("数值设置支座");auto*layout=new QVBoxLayout(&dialog);auto*form=new QFormLayout;
    auto*target=new QComboBox;for(const auto&n:model_.nodes)target->addItem(n.id+QString("  (%1, %2) m").arg(model_.distanceText(n.p.x()),model_.distanceText(n.p.y())),n.id);
    auto*support=new QComboBox;support->addItem("无支座","");support->addItem("固定铰支座","pin");support->addItem("活动铰支座（约束 Y）","roller");support->addItem("固定端","fixed");
    auto*direction=new QComboBox;direction->addItem("墙在下方","down");direction->addItem("墙在上方","up");direction->addItem("墙在左侧","left");direction->addItem("墙在右侧","right");
    auto sync=[=]{const auto&n=model_.node(target->currentData().toString());support->setCurrentIndex(support->findData(n.support));direction->setCurrentIndex(direction->findData(n.supportDirection));direction->setEnabled(n.support=="fixed");};
    connect(target,&QComboBox::currentIndexChanged,&dialog,[=](int){sync();});
    connect(support,&QComboBox::currentIndexChanged,&dialog,[=](int){direction->setEnabled(support->currentData()=="fixed");});
    if(selected_.isNode())target->setCurrentIndex(target->findData(selected_.id));
    sync();
    form->addRow("节点及坐标",target);form->addRow("支座类型",support);form->addRow("固定端墙面方向",direction);layout->addLayout(form);
    layout->addWidget(plain("水平悬臂梁的固定墙选左侧或右侧；竖直杆选下方或上方。"));
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    while(dialog.exec()==QDialog::Accepted){QString id=target->currentData().toString(),type=support->currentData().toString(),dir=direction->currentData().toString();
        if(perform("支座已设置",[&](Model&m){m.setSupport(id,type);if(type=="fixed")m.setSupportDirection(id,dir);},{type.isEmpty()?"node":"support",id}))break;
    }
}
void MainWindow::editLoad(Load original,bool editing){
    QDialog d(this);d.setWindowTitle((editing?"编辑":"添加")+loadName(original));d.setMinimumWidth(490);
    auto*layout=new QVBoxLayout(&d);auto*form=new QFormLayout;
    auto*target=new QComboBox;target->setObjectName("loadTarget");target->setAccessibleName("荷载作用对象");
    for(const auto&m:model_.members)target->addItem("杆件 "+m.id+"（"+m.a+" → "+m.b+"）","member:"+m.id);
    if(original.type!="uniform")for(const auto&n:model_.nodes)target->addItem("节点 "+n.id+QString("  (%1, %2)").arg(model_.distanceText(n.p.x()),model_.distanceText(n.p.y())),"node:"+n.id);
    target->setCurrentIndex(target->findData(original.nodeId.isEmpty()?"member:"+original.memberId:"node:"+original.nodeId));
    form->addRow("作用对象",target);
    auto*info=plain("");layout->addWidget(info);
    auto*mode=new QComboBox;mode->setObjectName("loadPositionMode");mode->addItem("按距杆件起点的距离输入","distance");mode->addItem("按全局 X、Y 坐标输入","coordinates");form->addRow("位置输入方式",mode);
    auto*distance=number(0,0,20000),*start=number(0,0,20000),*end=number(0,0,20000);
    distance->setObjectName("loadDistance");start->setObjectName("loadStart");end->setObjectName("loadEnd");
    distance->setAccessibleName("距杆件起点距离");
    auto*x=number(0,-10000,10000),*y=number(0,-10000,10000),*ex=number(0,-10000,10000),*ey=number(0,-10000,10000);
    x->setObjectName("loadX");y->setObjectName("loadY");ex->setObjectName("loadEndX");ey->setObjectName("loadEndY");
    if(!model_.lengthParameter.isEmpty())for(auto*field:{distance,start,end,x,y,ex,ey})field->enableGeometry(model_.lengthParameter,model_.numericCoordinates,model_.lengthReference);
    form->addRow("距杆件起点 / m",distance);form->addRow("区段起点距离 / m",start);form->addRow("区段终点距离 / m",end);
    form->addRow(original.type=="uniform"?"区段起点 X / m":"作用点 X / m",x);
    form->addRow(original.type=="uniform"?"区段起点 Y / m":"作用点 Y / m",y);
    form->addRow("区段终点 X / m",ex);form->addRow("区段终点 Y / m",ey);
    auto*hinge=new QComboBox;hinge->setObjectName("hingeEnd");hinge->setAccessibleName("内铰处作用杆端");form->addRow("内铰处作用杆端",hinge);
    auto*side=new QComboBox;side->addItem("起点一侧杆段","start");side->addItem("终点一侧杆段","end");side->setCurrentIndex(side->findData(original.splitSide));form->addRow("此处拆分时力偶归属",side);
    auto isNode=[=]{return target->currentData().toString().startsWith("node:");};
    auto id=[=]{return target->currentData().toString().section(':',1);};
    auto showPosition=[=]{
        bool node=isNode(),uniform=original.type=="uniform",coords=mode->currentData()=="coordinates";
        form->setRowVisible(mode,!node);form->setRowVisible(distance,!node&&!uniform&&!coords);
        form->setRowVisible(start,!node&&uniform&&!coords);form->setRowVisible(end,!node&&uniform&&!coords);
        form->setRowVisible(x,node||coords);form->setRowVisible(y,node||coords);x->setReadOnly(node);y->setReadOnly(node);
        form->setRowVisible(ex,!node&&uniform&&coords);form->setRowVisible(ey,!node&&uniform&&coords);
        form->setRowVisible(hinge,node&&original.type=="moment"&&model_.node(id()).hinge);
        form->setRowVisible(side,!node&&original.type=="moment");
    };
    auto resetPosition=[=]{
        if(isNode()){
            const auto&n=model_.node(id());x->setValue(n.p.x());y->setValue(n.p.y());
            info->setText("节点 "+n.id+QString("  (%1, %2) m；坐标随节点移动。").arg(model_.distanceText(n.p.x()),model_.distanceText(n.p.y())));
            hinge->clear();hinge->addItem("请选择作用杆端","");
            for(const auto&m:model_.members)if(m.a==n.id||m.b==n.id)hinge->addItem(m.id+"（连接 "+(m.a==n.id?m.b:m.a)+"）",m.id);
        }else{
            QString member=id();const auto&m=model_.member(member);auto a=model_.node(m.a).p,b=model_.node(m.b).p;double len=model_.length(member);
            bool same=member==original.memberId;double t=same?original.t:.5,s=same?original.start:0,e=same?original.end:1;
            distance->setMaximum(len);start->setMaximum(len);end->setMaximum(len);distance->setValue(t*len);start->setValue(s*len);end->setValue(e*len);
            auto p=model_.pointAt(member,original.type=="uniform"?s:t),q=model_.pointAt(member,e);
            x->setValue(p.x());y->setValue(p.y());ex->setValue(q.x());ey->setValue(q.y());
            info->setText(QString("起点 %1 (%2, %3) → 终点 %4 (%5, %6) m；全长 %7 m").arg(m.a,model_.distanceText(a.x()),model_.distanceText(a.y()),m.b,model_.distanceText(b.x()),model_.distanceText(b.y()),model_.distanceText(len)));
        }
        showPosition();
    };
    connect(target,&QComboBox::currentIndexChanged,&d,[=](int){resetPosition();});
    connect(mode,&QComboBox::currentIndexChanged,&d,[=,&d](int){
        if(!validNumbers(&d)){
            QSignalBlocker blocker(mode);mode->setCurrentIndex(mode->currentIndex()==0?1:0);return;
        }
        if(!isNode()){
            QString member=id();double len=model_.length(member);const auto&m=model_.member(member);
            if(mode->currentData()=="coordinates"){
                auto p=model_.pointAt(member,(original.type=="uniform"?start->value():distance->value())/len);
                auto q=model_.pointAt(member,end->value()/len);
                x->setValue(p.x());y->setValue(p.y());ex->setValue(q.x());ey->setValue(q.y());
            }else{
                auto p=Model::project({x->value(),y->value()},model_.node(m.a).p,model_.node(m.b).p);
                auto q=Model::project({ex->value(),ey->value()},model_.node(m.a).p,model_.node(m.b).p);
                if(p.distance<=1e-6){if(original.type=="uniform")start->setValue(p.t*len);else distance->setValue(p.t*len);}
                if(q.distance<=1e-6)end->setValue(q.t*len);
            }
        }
        showPosition();
    });resetPosition();
    NumberEdit*vx=nullptr,*vy=nullptr,*moment=nullptr;
    if(original.type=="moment"){moment=loadField(original,"mz");moment->setObjectName("loadMz");moment->setAccessibleName("力偶矩 Mz");form->addRow("力偶矩 Mz / kN·m",moment);}
    else{vx=loadField(original,original.type=="uniform"?"qx":"fx");vy=loadField(original,original.type=="uniform"?"qy":"fy");vx->setObjectName("loadFx");vy->setObjectName("loadFy");vx->setAccessibleName(original.type=="uniform"?"水平强度 qx":"水平力 Fx");vy->setAccessibleName(original.type=="uniform"?"竖直强度 qy":"竖直力 Fy");form->addRow(original.type=="uniform"?"qx / kN/m":"Fx / kN",vx);form->addRow(original.type=="uniform"?"qy / kN/m":"Fy / kN",vy);}
    layout->addLayout(form);
    auto*directions=new QHBoxLayout;
    if(moment){for(const auto&t:QStringList{"逆时针","顺时针"}){auto*b=button(t,directions);connect(b,&QPushButton::clicked,&d,[=,&d]{
        if(!validNumbers(&d))return;
        auto value=Expression::parse(moment->text());if(value.isZero())value=Expression(10);if(value.referenceSign()<0)value=-value;
        moment->setText((t=="逆时针"?value:-value).inputText());
    });}}
    else{for(const auto&t:QStringList{"向下","向上","向右","向左"}){auto*b=button(t,directions);connect(b,&QPushButton::clicked,&d,[=,&d]{
        if(!validNumbers(&d))return;
        auto xValue=Expression::parse(vx->text()),yValue=Expression::parse(vy->text());Expression magnitude;
        if(xValue.isConstant()&&yValue.isConstant()){double a=std::hypot(xValue.constantValue(),yValue.constantValue());magnitude=Expression(a==0?(original.type=="uniform"?2:10):a);}
        else{
            if(!xValue.isZero()&&!yValue.isZero()){QMessageBox::information(&d,"直接编辑分量","两个分量都含有荷载时，请分别输入带正负号的 Fx、Fy 或 qx、qy。");return;}
            magnitude=xValue.isZero()?yValue:xValue;if(magnitude.referenceSign()<0)magnitude=-magnitude;
        }
        vx->setText((t=="向右"?magnitude:t=="向左"?-magnitude:Expression(0)).inputText());
        vy->setText((t=="向上"?magnitude:t=="向下"?-magnitude:Expression(0)).inputText());
    });}}
    layout->addLayout(directions);layout->addWidget(plain("X 向右、Y 向上为正；力偶逆时针为正。全局坐标须位于选定杆件上；均布区段沿杆件起点到终点排序。"));
    layout->addWidget(plain("荷载可填 F、-q、q*a^2、(F+P)/2；乘法用 *，平方用 ^2。参数区分大小写，qa 是一个名称，q*a 才表示相乘。坐标和距离遵循左侧所选模式；符号模式使用自定长度名称。符号荷载箭头只作参考。"));
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText((editing?"更新":"添加")+loadName(original));buttons->button(QDialogButtonBox::Cancel)->setText("取消");layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&d,[&d]{if(validNumbers(&d))d.accept();});connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    while(d.exec()==QDialog::Accepted){
        try{
            Load l=original;l.nodeId.clear();l.memberId.clear();
            if(isNode()){
                l.nodeId=id();
                if(l.type=="moment"&&model_.node(l.nodeId).hinge){
                    QString endMember=hinge->currentData().toString();if(endMember.isEmpty())throw ModelError("内铰各杆可独立转动，请选择作用杆端。");
                    auto m=model_.member(endMember);l.t=m.a==l.nodeId?0:1;l.nodeId.clear();l.memberId=endMember;
                }
            }else{
                l.memberId=id();double len=model_.length(l.memberId);
                auto coordinateT=[&](QPointF p){const auto&m=model_.member(l.memberId);auto q=Model::project(p,model_.node(m.a).p,model_.node(m.b).p);if(q.distance>1e-6)throw ModelError("输入坐标不在选定杆件上，或已超出端点范围。请检查 X、Y 坐标及作用对象。");return q.t;};
                if(mode->currentData()=="coordinates"){
                    if(l.type=="uniform"){l.start=coordinateT({x->value(),y->value()});l.end=coordinateT({ex->value(),ey->value()});}
                    else l.t=coordinateT({x->value(),y->value()});
                }else if(l.type=="uniform"){l.start=start->value()/len;l.end=end->value()/len;}
                else l.t=distance->value()/len;
                if(l.type=="moment")l.splitSide=side->currentData().toString();
            }
            if(moment)l.setComponent("mz",moment->text());else if(l.type=="uniform"){l.setComponent("qx",vx->text());l.setComponent("qy",vy->text());}else{l.setComponent("fx",vx->text());l.setComponent("fy",vy->text());}
            QString loadId=l.id;
            bool ok=perform(editing?"载荷已更新":"载荷已添加",[&](Model&m){if(editing)m.updateLoad(loadId,l);else loadId=m.addLoad(l);});
            if(ok){select({"load",loadId});break;}
        }catch(const std::exception&e){QMessageBox::warning(this,"请检查输入",QString::fromUtf8(e.what()));}
    }
}
bool MainWindow::save(bool saveAs){QString path=path_;if(saveAs||path.isEmpty()){QString safe=model_.name;safe.replace(QRegularExpression("[\\\\/:*?\"<>|]"),"_");path=QFileDialog::getSaveFileName(this,"保存模型",path.isEmpty()?safe+".json":path,"杆间模型 (*.json)");if(path.isEmpty())return false;if(!path.endsWith(".json",Qt::CaseInsensitive))path+=".json";}
    try{auto data=QJsonDocument(model_.toJson()).toJson(QJsonDocument::Indented);QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())throw ModelError("文件保存失败："+file.errorString());path_=path;dirty_=false;refresh();statusBar()->showMessage("已保存："+path,8000);return true;}catch(const std::exception&e){QMessageBox::warning(this,"保存失败",QString::fromUtf8(e.what()));return false;}}
bool MainWindow::maybeSave(){if(!dirty_)return true;auto answer=QMessageBox::question(this,"保存模型","当前修改尚未保存到 JSON 文件，是否先保存？",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);if(answer==QMessageBox::Cancel)return false;return answer!=QMessageBox::Save||save();}
void MainWindow::open(){if(!maybeSave())return;auto path=QFileDialog::getOpenFileName(this,"打开模型",{},"杆间模型 (*.json)");if(path.isEmpty())return;try{QFile file(path);if(!file.open(QIODevice::ReadOnly))throw ModelError("文件无法读取。");if(file.size()>2*1024*1024)throw ModelError("模型文件不能超过 2 MB。");QJsonParseError error;auto doc=QJsonDocument::fromJson(file.readAll(),&error);if(error.error!=QJsonParseError::NoError||!doc.isObject())throw ModelError("JSON 格式错误："+error.errorString());Model next=Model::fromJson(doc.object());undo_.push_back(model_);redo_.clear();model_=std::move(next);selected_={};path_=path;dirty_=false;refresh();autosave();canvas_->fit();statusBar()->showMessage("模型已打开："+path,6000);}catch(const std::exception&e){QMessageBox::warning(this,"打开失败",QString::fromUtf8(e.what()));}}
void MainWindow::newModel(){if(!maybeSave())return;bool ok=false;auto name=QInputDialog::getText(this,"新建模型","模型名称",QLineEdit::Normal,"我的力学模型",&ok);if(!ok)return;Model next;next.name=name.trimmed();if(perform("空白模型已创建",[&](Model&m){m=next;})){path_.clear();selected_={};refresh();canvas_->fit();}}
void MainWindow::loadExample(const QString&type){if(!maybeSave())return;if(perform("示例已载入",[&](Model&m){m=Model::example(type);})){path_.clear();selected_={};refresh();canvas_->fit();}}
void MainWindow::autosave(){QDir().mkpath(QFileInfo(autosavePath_).absolutePath());QSaveFile file(autosavePath_);auto data=QJsonDocument(model_.toJson()).toJson();if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())statusBar()->showMessage("本机暂存失败，请使用“保存”另存 JSON 文件。",10000);}
void MainWindow::guide(){QMessageBox::information(this,"使用指南",QStringLiteral("杆间 C++ v0.18.0\n\n1. 左侧“图上显示内容…”可选择杆号、杆长、节点、尺寸、荷载数值和引线。默认“简洁：杆号与荷载”，也可只显示选中对象标注。隐藏的荷载仍参与计算。\n\n2. 左侧三角形在画布拖动时，Shift 生成等边三角形，空格切换倒置；矩形自由拖宽高，Shift 保持正方形。靠近已有节点出现绿色圆环，放置会合并节点与共用杆。矩形边杆可直接拖动调宽高，全选四边后 Alt 拖边可整体平移，Esc 取消；结构模板菜单可精确输入。\n\n3. 绘杆可两点点击或按住拖动；吸附当前可见网格，默认自动水平/竖直。Shift 强制正交，Alt 临时取消正交。连接已有节点保留其坐标；数值输入不受网格舍入。\n\n4. 内力图默认小数，窗口底部可切换“小数 / 分数”；“数字显示精度”选择小数位数。显示不舍入计算或保存数据。\n\n5. Backspace 删除所选对象，Del 不再删除模型。输入框内两键仍编辑文字。内铰、支座可单独移除，保留杆件；Ctrl+Z 撤销。\n\n空白处拖框多选，Shift / Ctrl 点击增减，Ctrl+A 全选。拖动已选对象整体平移，Ctrl+D 复制并平移，Ctrl+C / Ctrl+V 复制粘贴。相关荷载和支座随结构处理，共享节点只移动一次。\n\n内铰可连接多根杆，各杆独立转动、不传连接力矩。F9 查看所选杆或节点受力图，F10 打开铰链 / 节点图。F6 剪力、F7 弯矩、F8 轴力；支持符号荷载、共同符号长度及组合杆段。\n\n当前支持任意方向杆件组成的稳定静定结构；超静定或机构会列出待求原因。均布强度按实际杆长计，活动铰支座仍约束全局 Y。\n\nCtrl+S 保存 JSON，Ctrl+O 打开，继续读取 version 1–7 模型。长度 m，力 kN，力偶 kN·m，逆时针为正。"));}
void MainWindow::closeEvent(QCloseEvent*event){if(maybeSave())event->accept();else event->ignore();}

#if RODSTUDIO_ENABLE_IMAGE_IMPORT
void MainWindow::importImage(){
    if(!maybeSave())return;
    ImageImportDialog dialog(this);
    if(dialog.exec()!=QDialog::Accepted)return;
    undo_.push_back(model_);redo_.clear();model_=dialog.importedModel();selected_={};selections_.clear();
    path_=dialog.resultPath();dirty_=false;refresh();autosave();canvas_->fit();
    statusBar()->showMessage("图片模型已导入，可继续编辑；核对记录："+QFileInfo(path_).absolutePath(),15000);
}
#endif
