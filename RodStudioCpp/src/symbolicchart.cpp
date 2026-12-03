#include "displayformat.h"
#include "symbolicchart.h"
#include "diagramannotations.h"
#include "numberedit.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QLabel>
#include <QComboBox>
#include <QScrollArea>
#include <QFrame>
#include <QSignalBlocker>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <algorithm>
#include <cmath>

namespace {
QString f(double value){return DisplayFormat::number(value);}
double rangeFor(double value){
    if(value<=0)return 1;
    const auto power=std::pow(10.,std::floor(std::log10(value)));
    if(power==0)return value;
    for(double factor:{1.,2.,5.,10.})if(factor*power>=value)return factor*power;
    return power*10;
}
QLabel* label(const QString&text){auto*w=new QLabel(text);w->setWordWrap(true);w->setTextFormat(Qt::PlainText);w->setTextInteractionFlags(Qt::TextSelectableByMouse|Qt::TextSelectableByKeyboard);return w;}
}
SymbolicCurve::SymbolicCurve(SymbolicComponent component,bool moment,int index,QWidget*parent,bool axial)
    :QWidget(parent),component_(std::move(component)),moment_(moment),axial_(axial){
    component_.factor=component_.ordinateFactor(moment_);component_.momentScale=Expression(1);
    setObjectName(QString(axial?"symbolAxialCurve_%1":moment?"symbolMomentCurve_%1":"symbolShearCurve_%1").arg(index));
    setAccessibleName((axial?"符号轴力图，因子 ":moment?"符号弯矩图，因子 ":"符号剪力图，因子 ")+component_.factor.text());
    if(axial_)component_.coefficient.shear=component_.coefficient.shear.axialDiagram();
    updateRange();setMinimumSize(480,235);setMouseTracking(true);
}
void SymbolicCurve::updateRange(){maximum_=moment_?component_.coefficient.maxAbs:component_.coefficient.shear.maxAbs;range_=rangeFor(maximum_*1.1);}
void SymbolicCurve::setCombinedResult(SymbolicResult result,bool referenceValues){
    axisScale_=result.distanceScale;
    combined_=std::move(result);referenceValues_=referenceValues;
    setObjectName(axial_?"symbolAxialCombinedCurve":moment_?"symbolMomentCombinedCurve":"symbolShearCombinedCurve");
    setAccessibleName(axial_?"全部荷载共同作用的整体轴力图":moment_?"全部荷载共同作用的整体弯矩图":"全部荷载共同作用的整体剪力图");update();
}
void SymbolicCurve::setReferenceValues(const QMap<QString,double>&values){
    if(!combined_||!referenceValues_)return;
    auto geometry=combined_->combinedDiagram(values);component_.coefficient=std::move(geometry);if(axial_)component_.coefficient.shear=component_.coefficient.shear.axialDiagram();updateRange();hover_.reset();update();
}
QString SymbolicCurve::ordinateText(double value)const{return component_.factor.isConstant()?DisplayFormat::number(component_.factor.constantValue()*value):(component_.factor*Expression(value)).text();}
QString SymbolicCurve::valueText(double s,bool after)const{
    if(combined_)return (axial_?combined_->axialAt(s,after):moment_?combined_->momentAt(s,after):combined_->shearAt(s,after)).text();
    // Preserve the cancellation context of a section expression. Multiplying
    // an already-rounded endpoint by a symbol can turn roundoff into a fake
    // term such as 1e-17*F at a zero-moment support.
    const auto&r=component_.coefficient;
    const int count=moment_?r.pieces.size():r.shear.pieces.size();
    for(int i=0;i<count;++i){const double a=moment_?r.pieces[i].s0:r.shear.pieces[i].s0,b=moment_?r.pieces[i].s1:r.shear.pieces[i].s1;
        if(s<a-1e-9||s>b+1e-9)continue;
        if(after&&i+1<count&&std::abs(s-b)<=1e-9)continue;
        if(std::abs(s-a)<=1e-9)s=a;
        if(std::abs(s-b)<=1e-9)s=b;
        const auto u=Expression(s-a);const auto&factor=component_.factor;
        if(moment_){const auto&p=r.pieces[i];return (factor*Expression(p.m0)+factor*Expression(p.slope0)*u+factor*Expression((p.slope1-p.slope0)/(2*(b-a)))*u*u).text();}
        const auto&p=r.shear.pieces[i];return (factor*Expression(p.q0)+factor*Expression((p.q1-p.q0)/(b-a))*u).text();
    }
    throw ModelError("符号图查询位置超出范围。");
}
bool SymbolicCurve::compactAxis()const{
    for(double ratio:{-1.,-.5,.5,1.})if(fontMetrics().horizontalAdvance(ordinateText(range_*ratio))>225)return true;
    return false;
}
QString SymbolicCurve::tickText(double value)const{return compactAxis()?f(value):ordinateText(value);}
QRectF SymbolicCurve::plotRect()const{
    int margin=80;
    for(double ratio:{-1.,-.5,0.,.5,1.})margin=std::max(margin,fontMetrics().horizontalAdvance(tickText(range_*ratio))+20);
    margin=std::min(margin,250);
    return {double(margin),58.,std::max(140.,double(width()-margin-42)),std::max(95.,double(height()-122))};
}
void SymbolicCurve::paintEvent(QPaintEvent*){
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),Qt::white);
    const auto&r=component_.coefficient;const auto&shear=r.shear;const auto area=plotRect();
    auto point=[&](double s,double value){return QPointF(area.left()+s/shear.length*area.width(),area.center().y()-value/range_*area.height()/2);};
    auto font=p.font();font.setBold(true);p.setFont(font);p.setPen(QColor("#176d5e"));
    const QString heading=combined_?(axial_?"整体轴力图 N(s)":moment_?"整体弯矩图 M(s)":"整体剪力图 Q(s)"):(axial_?"符号轴力图 N(s)":moment_?"符号弯矩图 M(s)":"符号剪力图 Q(s)");
    p.drawText(QRectF(12,5,width()-24,25),Qt::AlignCenter,heading+(referenceValues_?" · 参考值示意":""));font.setBold(false);p.setFont(font);
    if(referenceValues_){p.setPen(QColor("#536b77"));p.drawText(QRectF(10,30,width()-20,22),Qt::AlignCenter,"曲线与纵轴按上方参考值绘制；截面标注保留所有荷载的合计表达式。");}
    if(compactAxis()){p.setPen(QColor("#536b77"));p.drawText(QRectF(10,30,width()-20,22),Qt::AlignCenter,"长表达式：纵轴读系数，实际内力 = 上方因子 × 系数；两侧表达式见下方。");}
    for(int i=-2;i<=2;++i){const double value=range_*i/2,y=point(0,value).y();p.setPen(QPen(i==0?QColor("#80959d"):QColor("#e3eaf0"),i==0?1.3:1));p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));
        if(maximum_!=0||i==0){p.setPen(QColor("#405766"));p.drawText(QRectF(3,y-13,area.left()-12,26),Qt::AlignRight|Qt::AlignVCenter,tickText(value));}}
    for(int i=0;i<=4;++i){const double s=shear.length*i/4,x=point(s,0).x();p.setPen(QColor("#e3eaf0"));p.drawLine(QPointF(x,area.top()),QPointF(x,area.bottom()));p.setPen(QColor("#405766"));p.drawText(QRectF(x-60,area.bottom()+5,120,22),Qt::AlignCenter,distanceText(s));}
    p.setPen(QColor("#405766"));p.drawText(QPointF(12,area.top()-12),axial_?"N / kN":moment_?"M / kN·m":"Q / kN");p.drawText(QRectF(area.left(),area.bottom()+29,area.width(),24),Qt::AlignCenter,"s / m （起点 → 终点）");
    const int count=moment_?r.pieces.size():shear.pieces.size();
    for(int i=0;i<count;++i){
        double s0,s1,v0,v1,control;
        if(moment_){const auto&piece=r.pieces[i];s0=piece.s0;s1=piece.s1;v0=piece.m0;v1=piece.m1;control=v0+piece.slope0*(s1-s0)/2;}
        else{const auto&piece=shear.pieces[i];s0=piece.s0;s1=piece.s1;v0=piece.q0;v1=piece.q1;control=(v0+v1)/2;}
        const auto a=point(s0,v0),b=point(s1,v1);const double middle=moment_?r.pieces[i].valueAt((s0+s1)/2):(v0+v1)/2;
        const QColor color(middle>=0?"#167b67":"#bd5d4e");
        QPainterPath curve;curve.moveTo(a);curve.quadTo(point((s0+s1)/2,control),b);
        auto fill=curve;fill.lineTo(point(s1,0));fill.lineTo(point(s0,0));fill.closeSubpath();auto shade=color;shade.setAlpha(38);p.setPen(Qt::NoPen);p.setBrush(shade);p.drawPath(fill);p.setBrush(Qt::NoBrush);p.setPen(QPen(color,2.5));p.drawPath(curve);
        if(i>0){const double prior=moment_?r.pieces[i-1].m1:shear.pieces[i-1].q1;p.setPen(QPen(QColor("#526d7a"),2));p.drawLine(point(s0,prior),a);}
    }
    if(maximum_==0){p.setPen(QColor("#176d5e"));p.drawText(QRectF(area.left(),area.center().y()-35,area.width(),25),Qt::AlignCenter,(referenceValues_?QString("当前参考值下 "):QString())+(axial_?"N(s) = 0 kN":moment_?"M(s) = 0 kN·m":"Q(s) = 0 kN"));}
    drawDiagramBoundaries(p,area,shear.length,shear.boundaries,[this](double s){return distanceText(s);});
    const int stations=moment_?r.stations.size():shear.stations.size();
    for(int i=0;i<stations;++i){const double s=moment_?r.stations[i].s:shear.stations[i].s;
        const double before=moment_?r.stations[i].before:shear.stations[i].before,after=moment_?r.stations[i].after:shear.stations[i].after;
        const bool peak=moment_&&std::abs(s-r.peakS)<1e-9;
        if(stations>12&&i!=0&&i!=stations-1&&!peak&&before==after&&i%std::max(1,stations/8)!=0)continue;
        auto annotate=[&](double value,const QString&text,bool other){const auto at=point(s,value);const double boxWidth=std::clamp(double(fontMetrics().horizontalAdvance(text)+8),45.,190.);
            const bool left=other||s>shear.length*.9;const double x=std::clamp(at.x()+(left?-boxWidth-5:5),2.,double(width())-boxWidth-2);
            p.setPen(QColor("#354f60"));p.setBrush(Qt::white);p.drawEllipse(at,3,3);p.setBrush(Qt::NoBrush);
            p.drawText(QRectF(x,at.y()+(value>=0?-26:4),boxWidth,23),Qt::AlignLeft|Qt::AlignVCenter,fontMetrics().elidedText(text,Qt::ElideRight,int(boxWidth)));};
        const auto beforeText=valueText(s,false),afterText=valueText(s,true);
        annotate(after,afterText,false);if(beforeText!=afterText)annotate(before,beforeText,true);
    }
    if(hover_){p.setPen(QPen(QColor("#6c8290"),1,Qt::DashLine));p.drawLine(point(*hover_,-range_),point(*hover_,range_));}
}
void SymbolicCurve::mouseMoveEvent(QMouseEvent*event){
    const auto area=plotRect();if(!area.contains(event->position())){hover_.reset();update();return;}
    const auto&r=component_.coefficient;double s=(event->position().x()-area.left())/area.width()*r.shear.length;
    if(moment_){for(const auto&at:r.stations)if(std::abs(at.s-s)/r.shear.length*area.width()<4){s=at.s;break;}}
    else{for(const auto&at:r.shear.stations)if(std::abs(at.s-s)/r.shear.length*area.width()<4){s=at.s;break;}}
    hover_=std::clamp(s,0.,r.shear.length);if(onInspect)onInspect(*hover_);update();
}
void SymbolicCurve::leaveEvent(QEvent*){hover_.reset();update();}

SymbolicChartPage::SymbolicChartPage(bool moment,QWidget*parent,bool axial):QWidget(parent),moment_(moment),axial_(axial){
    setObjectName(axial?"symbolAxialPage":moment?"symbolMomentPage":"symbolShearPage");auto*layout=new QVBoxLayout(this);layout->setContentsMargins(5,5,5,5);layout->setSpacing(5);
    caption_=label("输入起终点后点击“计算并绘图”，直接生成保留未知量的内力图。");caption_->setObjectName(axial?"symbolAxialCaption":moment?"symbolMomentCaption":"symbolShearCaption");layout->addWidget(caption_);
    auto*selectionRow=new QHBoxLayout;
    selector_=new QComboBox;selector_->setObjectName(axial?"symbolAxialSelector":moment?"symbolMomentSelector":"symbolShearSelector");selectionRow->addWidget(selector_,1);
    adjust_=new QPushButton("调整整体图参考值");adjust_->setObjectName(axial?"symbolAxialAdjustReferences":moment?"symbolMomentAdjustReferences":"symbolShearAdjustReferences");adjust_->setCheckable(true);selectionRow->addWidget(adjust_);adjust_->hide();layout->addLayout(selectionRow);
    connect(adjust_,&QPushButton::toggled,this,[this](bool checked){if(referencePanel_)referencePanel_->setVisible(checked);});
    auto*scroll=new QScrollArea;scroll->setObjectName(axial?"symbolAxialScroll":moment?"symbolMomentScroll":"symbolShearScroll");scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);auto*body=new QWidget;plots_=new QVBoxLayout(body);plots_->setContentsMargins(0,0,0,0);plots_->setSpacing(8);plots_->setSizeConstraint(QLayout::SetMinAndMaxSize);scroll->setWidget(body);layout->addWidget(scroll,1);
    readout_=label("");readout_->setObjectName(axial?"symbolAxialReadout":moment?"symbolMomentReadout":"symbolShearReadout");layout->addWidget(readout_);
    formula_=label("");formula_->setObjectName(axial?"symbolAxialFormula":moment?"symbolMomentFormula":"symbolShearFormula");layout->addWidget(formula_);
    connect(selector_,&QComboBox::currentIndexChanged,this,[this](int){selectComponent();});
}
void SymbolicChartPage::clear(){
    result_.reset();curves_.clear();combinedCurve_=nullptr;combinedFrame_=nullptr;
    referencePanel_=nullptr;referenceMessage_=nullptr;referenceFields_.clear();referenceValues_.clear();usesReferences_=false;
    {QSignalBlocker blocker(adjust_);adjust_->setChecked(false);adjust_->hide();}
    while(auto*item=plots_->takeAt(0)){delete item->widget();delete item;}
    QSignalBlocker blocker(selector_);selector_->clear();
    caption_->setText("输入起终点后点击“计算并绘图”，直接生成保留未知量的整体内力图。");readout_->clear();formula_->clear();
}
void SymbolicChartPage::setResult(SymbolicResult result){
    clear();result_=std::move(result);const auto&r=*result_;QVector<SymbolicComponent> visible;
    for(const auto&item:r.components)if((axial_?item.coefficient.shear.maxAbsAxial:moment_?item.coefficient.maxAbs:item.coefficient.shear.maxAbs)>0&&!item.factor.isZero())visible.push_back(item);
    if(visible.isEmpty()&&!r.components.isEmpty())visible.push_back(r.components.first());
    if(visible.isEmpty())return;
    {QSignalBlocker blocker(selector_);selector_->addItem("整体内力图 · 全部荷载共同作用",-2);selector_->addItem("显示全部分项",-1);
        for(int i=0;i<visible.size();++i)selector_->addItem(QString("第 %1 项：").arg(i+1)+visible[i].ordinateFactor(moment_).text(),i);}
    selector_->setVisible(visible.size()>1);
    usesReferences_=visible.size()>1;
    for(const auto&name:r.variables)referenceValues_[name]=1;
    combinedFrame_=new QFrame;auto*totalBox=new QVBoxLayout(combinedFrame_);totalBox->setContentsMargins(4,4,4,4);totalBox->setSpacing(3);
    auto total=visible.first();
    if(usesReferences_){
        total={Expression(1),r.combinedDiagram(referenceValues_)};
        referencePanel_=new QWidget;auto*panel=new QVBoxLayout(referencePanel_);panel->setContentsMargins(0,0,0,0);panel->setSpacing(3);
        auto*scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setMaximumHeight(135);auto*fields=new QWidget;auto*grid=new QGridLayout(fields);
        for(int i=0;i<r.variables.size();++i){const auto&name=r.variables[i];auto*field=new NumberEdit(1,-1e9,1e9);
            field->setObjectName((axial_?"axialReference_":moment_?"momentReference_":"shearReference_")+name);field->setAccessibleName("整体图参考值 "+name);
            grid->addWidget(label(name),i/3,(i%3)*2);grid->addWidget(field,i/3,(i%3)*2+1);referenceFields_[name]=field;
            connect(field,&QLineEdit::textChanged,this,[this]{referenceMessage_->setText("参考值已修改，点击“更新整体图”后生效。当前曲线仍使用上方所列参考值。");});
        }
        scroll->setWidget(fields);panel->addWidget(scroll);
        auto*apply=new QPushButton("更新整体图");apply->setObjectName(axial_?"symbolAxialApplyReferences":moment_?"symbolMomentApplyReferences":"symbolShearApplyReferences");panel->addWidget(apply);
        referenceMessage_=label("");referenceMessage_->setObjectName(axial_?"symbolAxialReferenceMessage":moment_?"symbolMomentReferenceMessage":"symbolShearReferenceMessage");panel->addWidget(referenceMessage_);
        connect(apply,&QPushButton::clicked,this,[this]{applyReferences();});
        totalBox->addWidget(referencePanel_);referencePanel_->hide();
    }else totalBox->addWidget(label("全部荷载共同作用 · 整体共同因子："+total.ordinateFactor(moment_).text()));
    combinedCurve_=new SymbolicCurve(std::move(total),moment_,-1,nullptr,axial_);combinedCurve_->setCombinedResult(r,usesReferences_);combinedCurve_->setMinimumHeight(235);
    combinedCurve_->onInspect=[this](double s){inspect(s);};totalBox->addWidget(combinedCurve_,1);plots_->addWidget(combinedFrame_,1);
    for(int i=0;i<visible.size();++i){auto*frame=new QFrame;auto*box=new QVBoxLayout(frame);box->setContentsMargins(4,4,4,4);box->setSpacing(2);
        const auto&component=visible[i];const auto title=QString("第 %1 项 · 共同因子：%2").arg(i+1).arg(component.ordinateFactor(moment_).text());
        box->addWidget(label(title));auto*curve=new SymbolicCurve(component,moment_,i,nullptr,axial_);curve->setDistanceScale(r.distanceScale);if(visible.size()>1)curve->setMinimumHeight(270);box->addWidget(curve,1);plots_->addWidget(frame,1);curves_.push_back(curve);
        curve->onInspect=[this,curve](double s){
            if(result_)for(const auto&at:result_->stations)if(std::abs(at.s-s)/result_->length*curve->plotRect().width()<4){s=at.s;break;}
            inspect(s);
        };}
    selectComponent();inspect(r.length/2);
}
void SymbolicChartPage::inspect(double s){if(!result_)return;const auto&r=*result_;
    readout_->setText(QString("合计 · s=%1 m：%2(s−)=%3；%2(s+)=%4 %5").arg(r.distanceText(s),axial_?"N":moment_?"M":"Q",s==0?"—":(axial_?r.axialAt(s,false):moment_?r.momentAt(s,false):r.shearAt(s,false)).text(),s==r.length?"—":(axial_?r.axialAt(s,true):moment_?r.momentAt(s,true):r.shearAt(s,true)).text(),moment_?"kN·m":"kN"));
    for(int i=0;i<r.pieces.size();++i){const auto&p=r.pieces[i];if(s<p.s0||s>p.s1||(s==p.s1&&i+1<r.pieces.size()))continue;
        formula_->setText(QString("整体分段式（%1 < s < %2）：%3(s) = %4 %5").arg(r.distanceText(p.s0),r.distanceText(p.s1),axial_?"N":moment_?"M":"Q",(axial_?p.axialFormula():moment_?p.momentFormula():p.shearFormula()).text(),moment_?"kN·m":"kN"));break;}
}
void SymbolicChartPage::selectComponent(){
    if(!result_)return;
    const int selected=selector_->currentData().toInt();
    adjust_->setVisible(selected==-2&&usesReferences_);
    if(combinedFrame_)combinedFrame_->setVisible(selected==-2);
    for(int i=0;i<curves_.size();++i){curves_[i]->setMinimumHeight(selected==-1?270:235);curves_[i]->parentWidget()->setVisible(selected==-1||selected==i);}
    updateCaption();
    plots_->invalidate();plots_->activate();
}
void SymbolicChartPage::updateCaption(){
    if(!result_)return;
    if(selector_->currentData().toInt()!=-2){caption_->setText("分项图：总内力为各分项相加；各图按共同因子 > 0 绘制，因子 < 0 时上下翻转。下拉框可返回整体内力图。");return;}
    if(usesReferences_){
        QStringList values;for(const auto&name:result_->variables)values<<name+"="+f(referenceValues_[name]);
        caption_->setText("整体内力图 · 全部荷载已叠加。图形参考值："+values.join("，")+"。多个独立未知量的相对大小尚未确定，曲线按此组参考值示意；正负、零点和极值可随参考值变化。标注、合计读数和分段式保留符号。");
    }else caption_->setText("整体内力图 · 全部荷载已叠加，标注和读数为总结果。图形按整体共同因子 > 0 绘制，因子 < 0 时上下翻转；无需给参数赋值。");
    if(!result_->activeModel.lengthParameter.isEmpty())caption_->setText(caption_->text()+" 长度参数 "+result_->activeModel.lengthParameter+" > 0，横坐标和公式保留该参数。");
}
void SymbolicChartPage::setReferenceValues(const QMap<QString,double>&values){
    if(!result_||!usesReferences_)return;
    combinedCurve_->setReferenceValues(values);referenceValues_=values;
    for(auto it=referenceFields_.cbegin();it!=referenceFields_.cend();++it){QSignalBlocker blocker(it.value());it.value()->setValue(values.value(it.key()));}
    referenceMessage_->clear();updateCaption();
}
void SymbolicChartPage::applyReferences(){
    QMap<QString,double> values;
    for(auto it=referenceFields_.cbegin();it!=referenceFields_.cend();++it){
        if(!it.value()->hasAcceptableInput()){referenceMessage_->setText("参考值未更新：请为 "+it.key()+" 输入有效数值。");return;}values[it.key()]=it.value()->value();
    }
    try{setReferenceValues(values);if(onReferenceChanged)onReferenceChanged(values);}
    catch(const std::exception&e){referenceMessage_->setText("参考值未更新，仍显示原曲线："+QString::fromUtf8(e.what()));}
}
