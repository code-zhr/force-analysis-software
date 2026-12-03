#include "displayformat.h"
#include "sheardialog.h"
#include <QSignalBlocker>
#include "numberedit.h"
#include "momentchart.h"
#include "symbolicchart.h"
#include "displaysettings.h"
#include "diagramannotations.h"
#include <QStackedWidget>
#include <QPainter>
#include <QMouseEvent>
#include <QGridLayout>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QScrollArea>
#include <algorithm>
#include <cmath>

namespace {
QString f(double x){return DisplayFormat::number(x);}
QLabel* label(const QString& text,QWidget* parent=nullptr){auto*w=new QLabel(text,parent);w->setTextFormat(Qt::PlainText);w->setWordWrap(true);return w;}
double rangeFor(double value){
    if(value<=0)return 1;
    const double power=std::pow(10.,std::floor(std::log10(value)));
    if(power==0)return value;
    for(double factor:{1.,2.,5.,10.})if(factor*power>=value)return factor*power;
    return power*10;
}
void tableRow(QTableWidget* table,int row,const QStringList& cells){
    table->insertRow(row);for(int c=0;c<cells.size();++c){auto*item=new QTableWidgetItem(cells[c]);item->setTextAlignment(c==cells.size()-1?Qt::AlignLeft|Qt::AlignVCenter:Qt::AlignCenter);table->setItem(row,c,item);}
}
QTableWidget* table(const QStringList& headers,const char* name){
    auto*w=new QTableWidget;w->setObjectName(name);w->setColumnCount(int(headers.size()));w->setHorizontalHeaderLabels(headers);
    w->setEditTriggers(QAbstractItemView::NoEditTriggers);w->setAlternatingRowColors(true);w->setSelectionBehavior(QAbstractItemView::SelectRows);
    w->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);w->horizontalHeader()->setStretchLastSection(true);return w;
}
}

ShearChart::ShearChart(QWidget* parent,bool axial):QWidget(parent),axial_(axial){setObjectName(axial?"axialChart":"shearChart");setMinimumSize(420,220);setMouseTracking(true);setAccessibleName(axial?"轴力图 N(s)":"剪力图 Q(s)");}
void ShearChart::setResult(ShearResult result,bool preview){result_=axial_?result.axialDiagram():std::move(result);preview_=preview;hover_.reset();update();}
void ShearChart::clear(){result_.reset();hover_.reset();update();}
QRectF ShearChart::plotRect()const{return QRectF(90,55,std::max(100,width()-135),std::max(100,height()-125));}
void ShearChart::paintEvent(QPaintEvent*){
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),Qt::white);
    if(!result_){p.setPen(QColor("#647986"));p.drawText(rect().adjusted(25,25,-25,-25),Qt::AlignCenter|Qt::TextWordWrap,"输入杆段的起终点坐标（可为斜杆），点击“计算并绘图”。\n使用当前模型中已有的支座和荷载。");return;}
    const auto&r=*result_;const auto area=plotRect();const double range=rangeFor(r.maxAbs*1.1);
    auto point=[&](double s,double q){return QPointF(area.left()+s/r.length*area.width(),area.center().y()-q/range*area.height()/2);};
    p.setPen(QColor("#176d5e"));QFont heading=p.font();heading.setBold(true);p.setFont(heading);p.drawText(QRectF(15,10,width()-30,30),Qt::AlignCenter,axial_?(preview_?"轴力图 N(s) · 代入值预览":"轴力图 N(s)"):(preview_?"剪力图 Q(s) · 代入值预览":"剪力图 Q(s)"));heading.setBold(false);p.setFont(heading);
    for(int i=-2;i<=2;++i){
        const double q=range*i/2;const double y=point(0,q).y();p.setPen(QPen(i==0?QColor("#80959d"):QColor("#e3eaf0"),i==0?1.3:1));p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));
        p.setPen(QColor("#405766"));p.drawText(QRectF(0,y-12,area.left()-9,24),Qt::AlignRight|Qt::AlignVCenter,f(q));
    }
    for(int i=0;i<=4;++i){const double s=r.length*i/4;const double x=point(s,0).x();p.setPen(QColor("#e3eaf0"));p.drawLine(QPointF(x,area.top()),QPointF(x,area.bottom()));p.setPen(QColor("#405766"));p.drawText(QRectF(x-48,area.bottom()+8,96,24),Qt::AlignCenter,f(s));}
    p.setPen(QColor("#405766"));p.drawText(QPointF(18,area.top()-14),axial_?"N / kN":"Q / kN");p.drawText(QRectF(area.left(),area.bottom()+36,area.width(),25),Qt::AlignCenter,"s / m  （沿输入起点 → 终点）");
    for(int i=0;i<r.pieces.size();++i){
        const auto&part=r.pieces[i];const auto a=point(part.s0,part.q0),b=point(part.s1,part.q1);
        const bool positive=(part.q0+part.q1)>=0;const QColor color(positive?"#167b67":"#bd5d4e");
        QPolygonF polygon;polygon<<point(part.s0,0)<<a<<b<<point(part.s1,0);
        QColor fill=color;fill.setAlpha(38);p.setPen(Qt::NoPen);p.setBrush(fill);p.drawPolygon(polygon);p.setBrush(Qt::NoBrush);p.setPen(QPen(color,2.5));p.drawLine(a,b);
        if(i>0){const auto&before=r.pieces[i-1];p.setPen(QPen(QColor("#526d7a"),2));p.drawLine(point(before.s1,before.q1),a);}
    }
    if(r.maxAbs==0){p.setPen(QColor("#176d5e"));p.drawText(QRectF(area.left(),area.center().y()-35,area.width(),28),Qt::AlignCenter,axial_?"N(s) = 0 kN":"Q(s) = 0 kN");}
    drawDiagramBoundaries(p,area,r.length,r.boundaries,[](double s){return f(s);});
    if(r.stations.size()<=12){
        for(const auto&station:r.stations){
            const auto at=point(station.s,station.after);p.setPen(QColor("#354f60"));p.setBrush(Qt::white);p.drawEllipse(at,3,3);p.setBrush(Qt::NoBrush);
            const double dx=station.s>=r.length*.95?-75:5;
            p.drawText(QRectF(at.x()+dx,at.y()+(station.after>=0?-25:4),75,22),Qt::AlignLeft|Qt::AlignVCenter,f(station.after));
        }
    }
    if(hover_){
        const double s=*hover_;p.setPen(QPen(QColor("#6c8290"),1,Qt::DashLine));p.drawLine(point(s,-range),point(s,range));
        p.setPen(QColor("#304b59"));p.drawText(QRectF(area.left(),area.top()-28,area.width(),22),Qt::AlignRight,QString(axial_?"s=%1 m   N−=%2，N+=%3 kN":"s=%1 m   Q−=%2，Q+=%3 kN").arg(f(s),f(r.valueAt(s,false)),f(r.valueAt(s,true))));
    }
}
void ShearChart::mouseMoveEvent(QMouseEvent*event){
    if(!result_||!plotRect().contains(event->position())){hover_.reset();update();return;}
    double s=(event->position().x()-plotRect().left())/plotRect().width()*result_->length;
    for(const auto&station:result_->stations)if(std::abs(station.s-s)/result_->length*plotRect().width()<4){s=station.s;break;}
    hover_=std::clamp(s,0.,result_->length);update();
}
void ShearChart::leaveEvent(QEvent*){hover_.reset();update();}

ShearDialog::ShearDialog(const Model&model,const QString&memberId,QWidget*parent,bool startWithMoment,bool startWithAxial):QDialog(parent),model_(model),startWithMoment_(startWithMoment),startWithAxial_(startWithAxial){
    try{model_=model.analysisModel();}catch(const std::exception&e){coordinateError_=QString::fromUtf8(e.what());}
    auto textFont=font();textFont.setPixelSize(14);setFont(textFont);
    setObjectName("shearDialog");setWindowTitle("内力图 · 单杆与整段组合");resize(1060,model_.hasSymbols()?840:790);setMinimumSize(800,640);
    auto*layout=new QVBoxLayout(this);layout->setSpacing(6);
    layout->addWidget(label("支持水平、竖直及任意斜杆。选择单杆或共线“整段”，也可输入局部起终点；s 按实际杆长累计，整个连通结构的全部荷载共同参与计算。"));
    auto*grid=new QGridLayout;
    ax_=new NumberEdit(0,-10000,10000);ay_=new NumberEdit(0,-10000,10000);bx_=new NumberEdit(0,-10000,10000);by_=new NumberEdit(0,-10000,10000);
    ax_->setObjectName("shearAx");ay_->setObjectName("shearAy");bx_->setObjectName("shearBx");by_->setObjectName("shearBy");
    if(!model_.lengthParameter.isEmpty())for(auto*field:{ax_,ay_,bx_,by_})field->enableGeometry(model_.lengthParameter,model_.numericCoordinates,model_.lengthReference);
    grid->addWidget(label("起点 X / m"),0,0);grid->addWidget(ax_,0,1);grid->addWidget(label("起点 Y / m"),0,2);grid->addWidget(ay_,0,3);
    grid->addWidget(label("终点 X / m"),1,0);grid->addWidget(bx_,1,1);grid->addWidget(label("终点 Y / m"),1,2);grid->addWidget(by_,1,3);
    auto*compute=new QPushButton("计算并绘图");compute->setObjectName("shearCompute");compute->setMinimumHeight(42);grid->addWidget(compute,0,4,2,1);
    members_=new QComboBox;members_->setObjectName("shearMember");
    for(const auto&bar:model_.members){const auto a=model_.node(bar.a).p,b=model_.node(bar.b).p;members_->addItem(bar.id+QString("  (%1, %2) → (%3, %4)").arg(model_.distanceText(a.x()),model_.distanceText(a.y()),model_.distanceText(b.x()),model_.distanceText(b.y())),bar.id);}
    chainRanges_=Dimensions::diagramChains(model_);
    for(int i=0;i<chainRanges_.size();++i){const auto&chain=chainRanges_[i];
        members_->addItem("整段 · "+chain.memberIds.join(" → ")+"  总长 "+model_.distanceText(chain.length)+" m",QString("chain:%1").arg(i));
        members_->setItemData(members_->count()-1,"保留内铰、支座与全部荷载，横轴从整段起点累计。",Qt::ToolTipRole);
    }
    grid->addWidget(label("快速带入"),2,0);grid->addWidget(members_,2,1,1,model_.hasSymbols()?3:4);
    showSymbols_=new QPushButton("显示符号图");showSymbols_->setObjectName("symbolicShowCharts");showSymbols_->setEnabled(false);
    if(model_.hasSymbols())grid->addWidget(showSymbols_,2,4);else showSymbols_->hide();
    connect(showSymbols_,&QPushButton::clicked,this,[this]{showSymbolicCharts();});layout->addLayout(grid);
    queryInfo_=label("");queryInfo_->setObjectName("diagramQueryPath");queryInfo_->setTextInteractionFlags(Qt::TextSelectableByMouse);queryInfo_->setStyleSheet("color:#4d6878;");layout->addWidget(queryInfo_);
    message_=label("");message_->setObjectName("shearMessage");message_->setStyleSheet("color:#ae493e;");layout->addWidget(message_);
    summary_=label("尚未计算。");summary_->setObjectName("shearSummary");layout->addWidget(summary_);
    tabs_=new QTabWidget;tabs_->setObjectName("shearTabs");
    shearViews_=new QStackedWidget;chart_=new ShearChart;symbolShear_=new SymbolicChartPage(false);shearViews_->addWidget(chart_);shearViews_->addWidget(symbolShear_);tabs_->addTab(shearViews_,"剪力图");
    momentViews_=new QStackedWidget;momentChart_=new MomentChart;symbolMoment_=new SymbolicChartPage(true);momentViews_->addWidget(momentChart_);momentViews_->addWidget(symbolMoment_);tabs_->addTab(momentViews_,"弯矩图");
    axialViews_=new QStackedWidget;axialChart_=new ShearChart(nullptr,true);symbolAxial_=new SymbolicChartPage(false,nullptr,true);axialViews_->addWidget(axialChart_);axialViews_->addWidget(symbolAxial_);
    symbolShear_->onReferenceChanged=[this](const QMap<QString,double>&values){symbolMoment_->setReferenceValues(values);symbolAxial_->setReferenceValues(values);};
    symbolMoment_->onReferenceChanged=[this](const QMap<QString,double>&values){symbolShear_->setReferenceValues(values);symbolAxial_->setReferenceValues(values);};
    symbolAxial_->onReferenceChanged=[this](const QMap<QString,double>&values){symbolShear_->setReferenceValues(values);symbolMoment_->setReferenceValues(values);};
    stations_=table({"s / m","X / m","Y / m","Q(s−) / kN","Q(s+) / kN","位置 / 事件"},"shearStations");tabs_->addTab(stations_,"剪力关键点");
    momentStations_=table({"s / m","X / m","Y / m","M(s−) / kN·m","M(s+) / kN·m","位置 / 事件"},"momentStations");tabs_->addTab(momentStations_,"弯矩关键点");
    reactions_=table({"节点","X / m","Y / m","Rx / kN","Ry / kN","Mz / kN·m"},"shearReactions");tabs_->addTab(reactions_,"支座反力");
    auto*formulaPage=new QWidget;auto*formulaLayout=new QVBoxLayout(formulaPage);
    formulaLayout->addWidget(label("s 是从查询起点开始的距离（m）。公式用于各段内部，分界点两侧值见关键点页。参数正负未预设，最大值及其位置需赋值后确定。"));
    formulas_=table({"s 起 / m","s 止 / m","杆件","Q(s) / kN","M(s) / kN·m","N(s) / kN"},"symbolicFormulas");
    formulas_->setWordWrap(true);formulaLayout->addWidget(formulas_,1);
    auto*sectionRow=new QHBoxLayout;sectionRow->addWidget(label("查询截面 s / m"));
    section_=new NumberEdit(0,0,20000);section_->setObjectName("symbolicSection");sectionRow->addWidget(section_);
    if(!model_.lengthParameter.isEmpty())section_->enableGeometry(model_.lengthParameter,model_.numericCoordinates,model_.lengthReference);
    auto*sectionButton=new QPushButton("求截面表达式");sectionButton->setObjectName("symbolicSectionCompute");sectionRow->addWidget(sectionButton);formulaLayout->addLayout(sectionRow);
    sectionValue_=label("");sectionValue_->setObjectName("symbolicSectionResult");sectionValue_->setTextInteractionFlags(Qt::TextSelectableByMouse|Qt::TextSelectableByKeyboard);formulaLayout->addWidget(sectionValue_);
    tabs_->addTab(formulaPage,"分段公式");
    auto*parameterPage=new QWidget;auto*parameterBox=new QVBoxLayout(parameterPage);
    parameterBox->addWidget(label("为本次查询中的每个参数输入数值，再点击“代入并绘图”。长度参数必须大于 0；预览会按它缩放坐标、杆长及荷载作用位置。赋值只影响预览，模型与符号公式保持不变。"));
    auto*parameterScroll=new QScrollArea;parameterScroll->setWidgetResizable(true);auto*fields=new QWidget;parameterLayout_=new QFormLayout(fields);parameterScroll->setWidget(fields);parameterBox->addWidget(parameterScroll,1);
    auto*preview=new QPushButton("代入并绘图");preview->setObjectName("symbolicPreview");parameterBox->addWidget(preview);tabs_->addTab(parameterPage,"参数预览");
    tabs_->addTab(axialViews_,"轴力图");
    axialStations_=table({"s / m","X / m","Y / m","N(s−) / kN","N(s+) / kN","位置 / 事件"},"axialStations");tabs_->addTab(axialStations_,"轴力关键点");
    tabs_->setTabVisible(5,model_.hasSymbols());tabs_->setTabVisible(6,model_.hasSymbols());
    layout->addWidget(tabs_,1);
    connect(sectionButton,&QPushButton::clicked,this,[this]{updateSection();});
    connect(preview,&QPushButton::clicked,this,[this]{previewParameters();});
    sign_=label("横轴 s 沿输入起点 → 终点。正值画在基线上方；集中力处会出现跳变，均布荷载区间为斜线。");layout->addWidget(sign_);
    layout->addWidget(label("Fx / Fy 和 qx / qy 沿全局 X / Y；均布强度按实际杆长计。支持稳定静定结构，活动铰支座仍约束全局 Y。"));
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Close);buttons->button(QDialogButtonBox::Close)->setText("关闭");layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    auto*numberRow=new QHBoxLayout;numberRow->addWidget(label("数值显示"));numberMode_=new QComboBox;numberMode_->setObjectName("resultNumberMode");numberMode_->addItem("小数");numberMode_->addItem("分数");numberMode_->setCurrentIndex(DisplayFormat::preferFractions()?1:0);numberRow->addWidget(numberMode_);numberRow->addWidget(label("只改变显示；保留位数可在“数字显示精度”中设置。"));numberRow->addStretch();layout->insertLayout(layout->count()-1,numberRow);connect(numberMode_,&QComboBox::currentIndexChanged,this,[this](int index){DisplayFormat::setOptions(DisplayFormat::decimals(),index==1);DisplayFormat::save();refreshFormatting();});
    auto*precision=buttons->addButton("数字显示精度",QDialogButtonBox::ActionRole);precision->setObjectName("analysisDisplayPrecision");connect(precision,&QPushButton::clicked,this,[this]{if(editDisplaySettings(this))refreshFormatting();});
    for(auto*field:{ax_,ay_,bx_,by_})connect(field,&QLineEdit::textChanged,this,[this]{clearResult();});
    connect(compute,&QPushButton::clicked,this,[this]{calculate();});connect(members_,&QComboBox::currentIndexChanged,this,[this](int){fillMember();calculate();});
    const QString initial=memberId.isEmpty()?(model_.members.isEmpty()?QString():model_.members.first().id):memberId;
    int initialIndex=members_->findData(initial);
    for(int i=0;i<chainRanges_.size();++i)if(chainRanges_[i].memberIds.contains(initial)){initialIndex=members_->findData(QString("chain:%1").arg(i));break;}
    if(initialIndex>=0)members_->setCurrentIndex(initialIndex);
    connect(tabs_,&QTabWidget::currentChanged,this,[this](int){updateSign();});
    tabs_->setCurrentIndex(initialTab());fillMember();calculate();
}
void ShearDialog::fillMember(){
    if(members_->currentIndex()<0)return;
    const auto key=members_->currentData().toString();QPointF a,b;
    if(key.startsWith("chain:")){const auto&chain=chainRanges_.at(key.mid(6).toInt());a=chain.start;b=chain.end;}
    else{const auto&bar=model_.member(key);a=model_.node(bar.a).p;b=model_.node(bar.b).p;}
    ax_->setValue(a.x());ay_->setValue(a.y());bx_->setValue(b.x());by_->setValue(b.y());
}
void ShearDialog::clearResult(){
    queryInfo_->clear();
    symbolic_.reset();showSymbols_->setEnabled(false);symbolShear_->clear();symbolMoment_->clear();symbolAxial_->clear();
    shearViews_->setCurrentWidget(chart_);momentViews_->setCurrentWidget(momentChart_);axialViews_->setCurrentWidget(axialChart_);
    formulas_->setRowCount(0);sectionValue_->clear();tabs_->setTabEnabled(0,true);tabs_->setTabEnabled(1,true);
    chart_->clear();momentChart_->clear();axialChart_->clear();stations_->setRowCount(0);momentStations_->setRowCount(0);axialStations_->setRowCount(0);reactions_->setRowCount(0);message_->clear();summary_->setText("坐标已改变，请点击“计算并绘图”。");updateSign();
}
void ShearDialog::calculate(){
    clearResult();
    if(!coordinateError_.isEmpty()){message_->setText(coordinateError_);return;}
    for(auto*field:{ax_,ay_,bx_,by_})if(!field->hasAcceptableInput()||!field->expressionError().isEmpty()){message_->setText("请完整输入有效的起终点坐标，系数范围为 ±10000；启用长度参数后可输入 2*a。"+field->expressionError());field->setFocus();return;}
    try{
        if(model_.hasSymbols()){symbolic_=SymbolicSolver::calculate(model_,{ax_->value(),ay_->value()},{bx_->value(),by_->value()});showSymbolic();return;}
        auto moment=MomentSolver::calculate(model_,{ax_->value(),ay_->value()},{bx_->value(),by_->value()});
        displayNumeric(std::move(moment));
    }catch(const std::exception&e){message_->setText(QString::fromUtf8(e.what()));summary_->setText("没有生成结果，请按提示检查模型或坐标。");}
}

void ShearDialog::displayNumeric(MomentResult moment){
    for(auto*table:{stations_,momentStations_,axialStations_,reactions_})table->setRowCount(0);
    auto result=moment.shear;
    describePath(result.spans,result.boundaries);
    summary_->setText(QString("长度 %1 m；最大 |Q|=%2 kN；最大 |M|=%3 kN·m（s=%4 m）；相连 %5 根杆件。").arg(f(result.length),f(result.maxAbs),f(moment.maxAbs),f(moment.peakS)).arg(result.componentMembers));
    for(int i=0;i<result.stations.size();++i){const auto&at=result.stations[i];const auto position=result.start+result.tangent*at.s;
        tableRow(stations_,i,{f(at.s),f(position.x()),f(position.y()),i==0?"—":f(at.before),i==result.stations.size()-1?"—":f(at.after),at.event});}
    for(int i=0;i<result.reactions.size();++i){const auto&r=result.reactions[i];tableRow(reactions_,i,{r.nodeId,f(r.position.x()),f(r.position.y()),f(r.force.x()),f(r.force.y()),f(r.moment)});}
    for(int i=0;i<moment.stations.size();++i){const auto&at=moment.stations[i];const auto position=result.start+result.tangent*at.s;
        tableRow(momentStations_,i,{f(at.s),f(position.x()),f(position.y()),i==0?"—":f(at.before),i==moment.stations.size()-1?"—":f(at.after),at.event});}
    for(int i=0;i<result.axialStations.size();++i){const auto&at=result.axialStations[i];const auto position=result.start+result.tangent*at.s;
        tableRow(axialStations_,i,{f(at.s),f(position.x()),f(position.y()),i==0?"—":f(at.before),i==result.axialStations.size()-1?"—":f(at.after),at.event});}
    summary_->setText(summary_->text()+" 最大 |N|="+f(result.maxAbsAxial)+" kN。");
    axialChart_->setResult(result);chart_->setResult(std::move(result));momentChart_->setResult(std::move(moment));updateSign();
}

void ShearDialog::updateSign(){
    if(tabs_->currentIndex()==7||tabs_->currentIndex()==8){sign_->setText("轴力 N：受拉为正、受压为负。s 沿查询起点 → 终点；集中轴向力处查看两侧值，均布轴向荷载使轴力沿杆变化。");return;}
    if(symbolic_&&tabs_->currentIndex()<2&&shearViews_->currentWidget()==symbolShear_){
        sign_->setText("整体图叠加全部荷载，参考值见图页上方。s 沿起点 → 终点；正弯矩在起点侧截面上为逆时针。");return;
    }
    if(tabs_->currentIndex()>=5){sign_->setText("公式中的 s 沿输入起点 → 终点；正弯矩在起点侧截面上为逆时针。参数赋值只用于预览，数值图的正负和极值随赋值变化。");return;}
    if(tabs_->currentIndex()==1||tabs_->currentIndex()==3){
        sign_->setText("s 沿起点 → 终点；正弯矩在起点侧截面上为逆时针，区间内 dM/ds=Q。正值画在零线上方；力偶点可查看两侧弯矩。");return;
    }
    if(tabs_->currentIndex()==4){sign_->setText("反力 Rx 向右、Ry 向上、反力矩 Mz 逆时针为正。反力属于目标杆所在的整个连通结构。");return;}
    if(!chart_->result()){sign_->setText("横轴 s 沿输入起点 → 终点。图中正值向上，负值向下；输入坐标后点击计算。");return;}
    const auto cut=-chart_->result()->normal;
    const QString direction=std::abs(cut.x())<1e-9?(cut.y()>0?"向上":"向下"):std::abs(cut.y())<1e-9?(cut.x()>0?"向右":"向左"):QString("沿垂直杆轴方向（X 分量 %1，Y 分量 %2）").arg(f(cut.x()),f(cut.y()));
    sign_->setText("s 沿起点 → 终点；正剪力在起点侧截面上"+direction+"。图中正值向上、负值向下；跳变点的两侧值见“剪力关键点”。");
}

void ShearDialog::showSymbolic(){
    const auto&r=*symbolic_;
    describePath(r.spans,r.boundaries,r.distanceScale);
    for(auto*table:{formulas_,stations_,momentStations_,axialStations_,reactions_})table->setRowCount(0);
    QMap<QString,QString> previous;for(auto it=parameters_.cbegin();it!=parameters_.cend();++it)previous[it.key()]=it.value()->text();
    parameters_.clear();while(parameterLayout_->rowCount())parameterLayout_->removeRow(0);
    for(const auto&name:r.variables){auto*field=new NumberEdit(0,-1e9,1e9);field->setObjectName("parameter_"+name);field->setAccessibleName("参数 "+name);
        if(previous.contains(name))field->setText(previous[name]);else field->clear();
        parameterLayout_->addRow(name+(name==model_.lengthParameter?"（长度，>0）":""),field);parameters_[name]=field;
        connect(field,&QLineEdit::textChanged,this,[this]{if(symbolic_)clearPreview();});
    }
    for(int i=0;i<r.pieces.size();++i){const auto&p=r.pieces[i];const auto q=p.shearFormula().text(),m=p.momentFormula().text();
        tableRow(formulas_,i,{r.distanceText(p.s0),r.distanceText(p.s1),p.memberId,q,m,p.axialFormula().text()});for(int column:{3,4,5}){formulas_->item(i,column)->setTextAlignment(Qt::AlignLeft|Qt::AlignVCenter);formulas_->item(i,column)->setToolTip(formulas_->item(i,column)->text());}}
    formulas_->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Interactive);formulas_->setColumnWidth(3,290);formulas_->resizeRowsToContents();
    for(int i=0;i<r.stations.size();++i){const auto&at=r.stations[i];const auto p=r.start+r.tangent*at.s;const auto before=i==0,after=i==r.stations.size()-1;
        tableRow(stations_,i,{r.distanceText(at.s),model_.distanceText(p.x()),model_.distanceText(p.y()),before?"—":at.qBefore.text(),after?"—":at.qAfter.text(),at.event});
        tableRow(momentStations_,i,{r.distanceText(at.s),model_.distanceText(p.x()),model_.distanceText(p.y()),before?"—":at.mBefore.text(),after?"—":at.mAfter.text(),at.event});
        tableRow(axialStations_,i,{r.distanceText(at.s),model_.distanceText(p.x()),model_.distanceText(p.y()),before?"—":at.nBefore.text(),after?"—":at.nAfter.text(),at.event});}
    for(int i=0;i<r.reactions.size();++i){const auto&at=r.reactions[i];tableRow(reactions_,i,{at.nodeId,model_.distanceText(at.position.x()),model_.distanceText(at.position.y()),at.fx.text(),at.fy.text(),at.mz.text()});}
    tabs_->setTabText(2,"剪力关键点（符号）");tabs_->setTabText(3,"弯矩关键点（符号）");tabs_->setTabText(4,"支座反力（符号）");
    symbolShear_->setResult(r);symbolMoment_->setResult(r);symbolAxial_->setResult(r);tabs_->setTabText(8,"轴力关键点（符号）");showSymbols_->setEnabled(true);
    section_->setRange(0,r.length);updateSection();showSymbolicCharts();
}
void ShearDialog::updateSection(){
    if(!symbolic_){sectionValue_->setText("请先输入杆段起终点并计算。");return;}
    if(!section_->hasAcceptableInput()||!section_->expressionError().isEmpty()){sectionValue_->setText("请在查询杆段范围内输入有效的截面距离。"+section_->expressionError());return;}
    try{const double s=section_->value();const auto&r=*symbolic_;
        sectionValue_->setText(QString("s=%1 m：Q(s−)=%2，Q(s+)=%3 kN\nM(s−)=%4，M(s+)=%5 kN·m").arg(r.distanceText(s),s==0?"—":r.shearAt(s,false).text(),s==r.length?"—":r.shearAt(s,true).text(),s==0?"—":r.momentAt(s,false).text(),s==r.length?"—":r.momentAt(s,true).text()));
        sectionValue_->setText(sectionValue_->text()+QString("\nN(s−)=%1，N(s+)=%2 kN").arg(s==0?"—":r.axialAt(s,false).text(),s==r.length?"—":r.axialAt(s,true).text()));
    }catch(const std::exception&e){sectionValue_->setText(QString::fromUtf8(e.what()));}
}
void ShearDialog::showSymbolicCharts(){
    if(!symbolic_)return;
    describePath(symbolic_->spans,symbolic_->boundaries,symbolic_->distanceScale);
    chart_->clear();momentChart_->clear();axialChart_->clear();message_->clear();
    shearViews_->setCurrentWidget(symbolShear_);momentViews_->setCurrentWidget(symbolMoment_);axialViews_->setCurrentWidget(symbolAxial_);
    tabs_->setTabEnabled(0,true);tabs_->setTabEnabled(1,true);tabs_->setCurrentIndex(initialTab());
    summary_->setText(QString("整体符号内力图 · 全部荷载共同作用；长度 %1 m；参数 %2。合计表达式见图中标注、关键点与分段公式。").arg(symbolic_->distanceText(symbolic_->length),symbolic_->variables.isEmpty()?"无":symbolic_->variables.join(", ")));updateSign();
}
void ShearDialog::clearPreview(){
    chart_->clear();momentChart_->clear();axialChart_->clear();message_->clear();
    if(symbolic_){shearViews_->setCurrentWidget(symbolShear_);momentViews_->setCurrentWidget(symbolMoment_);axialViews_->setCurrentWidget(symbolAxial_);describePath(symbolic_->spans,symbolic_->boundaries,symbolic_->distanceScale);}
    tabs_->setTabEnabled(0,true);tabs_->setTabEnabled(1,true);
    summary_->setText("符号图和公式已保留。参数已改变，若要查看新的数值预览，请点击“代入并绘图”。");updateSign();
}
void ShearDialog::previewParameters(){
    if(!symbolic_){message_->setText("请先输入杆段起终点并点击“计算并绘图”。");return;}
    clearPreview();QMap<QString,double> values;QStringList assigned;
    for(auto it=parameters_.cbegin();it!=parameters_.cend();++it){if(!it.value()->hasAcceptableInput()){message_->setText("请为参数 "+it.key()+" 输入有效数值。此值只用于曲线预览。");it.value()->setFocus();return;}
        const auto value=it.value()->value();values[it.key()]=value;assigned<<it.key()+"="+f(value);}
    try{
        const auto numeric=SymbolicSolver::substitute(symbolic_->activeModel,values);
        const double scale=symbolic_->activeModel.evaluatedLengthScale(values);
        auto moment=MomentSolver::calculate(numeric,symbolic_->start*scale,symbolic_->end*scale);
        describePath(moment.shear.spans,moment.shear.boundaries);
        summary_->setText(QString("代入预览（%1）：最大 |Q|=%2 kN；最大 |M|=%3 kN·m（s=%4 m）。符号公式保留。").arg(assigned.isEmpty()?"无参数":assigned.join(", "),f(moment.shear.maxAbs),f(moment.maxAbs),f(moment.peakS)));
        summary_->setText(summary_->text()+" 最大 |N|="+f(moment.shear.maxAbsAxial)+" kN。");
        axialChart_->setResult(moment.shear,true);chart_->setResult(moment.shear,true);momentChart_->setResult(std::move(moment),true);
        shearViews_->setCurrentWidget(chart_);momentViews_->setCurrentWidget(momentChart_);axialViews_->setCurrentWidget(axialChart_);
        tabs_->setTabEnabled(0,true);tabs_->setTabEnabled(1,true);tabs_->setCurrentIndex(initialTab());updateSign();
    }catch(const std::exception&e){message_->setText(QString::fromUtf8(e.what()));}
}

void ShearDialog::refreshFormatting(){
    {QSignalBlocker blocked(numberMode_);numberMode_->setCurrentIndex(DisplayFormat::preferFractions()?1:0);}
    const int tab=tabs_->currentIndex();
    if(symbolic_){
        const bool wasPreview=momentViews_->currentWidget()==momentChart_&&momentChart_->result().has_value();
        const auto qReferences=symbolShear_->referenceValues(),mReferences=symbolMoment_->referenceValues(),nReferences=symbolAxial_->referenceValues();
        const int nSelection=findChild<QComboBox*>("symbolAxialSelector")->currentData().toInt();
        const int qSelection=findChild<QComboBox*>("symbolShearSelector")->currentData().toInt(),mSelection=findChild<QComboBox*>("symbolMomentSelector")->currentData().toInt();
        const auto section=section_->text();showSymbolic();
        symbolShear_->setReferenceValues(qReferences);symbolMoment_->setReferenceValues(mReferences);symbolAxial_->setReferenceValues(nReferences);
        auto*nSelector=findChild<QComboBox*>("symbolAxialSelector");nSelector->setCurrentIndex(nSelector->findData(nSelection));
        auto*qSelector=findChild<QComboBox*>("symbolShearSelector");auto*mSelector=findChild<QComboBox*>("symbolMomentSelector");
        qSelector->setCurrentIndex(qSelector->findData(qSelection));mSelector->setCurrentIndex(mSelector->findData(mSelection));
        section_->setText(section);updateSection();if(wasPreview)previewParameters();
    }else if(momentChart_->result())displayNumeric(*momentChart_->result());
    chart_->update();momentChart_->update();axialChart_->update();tabs_->setCurrentIndex(tab);
}

void ShearDialog::describePath(const QVector<DiagramSpan>&spans,const QVector<DiagramBoundary>&boundaries,const Expression&scale){
    auto distance=[&](double s){return scale.isConstant()?f(scale.constantValue()*s):(scale*Expression(s)).text();};
    QStringList parts,joints;
    for(const auto&span:spans)parts<<span.memberId+" ["+distance(span.s0)+" → "+distance(span.s1)+"]";
    for(const auto&boundary:boundaries)joints<<boundary.label()+"：s="+distance(boundary.s)+" m";
    QString text=(spans.size()>1?QString("整段组合（%1 根杆）：").arg(spans.size()):QString("查询杆段："))+parts.join("；");
    if(!joints.isEmpty())text+="\n"+joints.join("；");
    queryInfo_->setText(text);queryInfo_->setToolTip(text);
}
