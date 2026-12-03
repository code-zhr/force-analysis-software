#include "freebodydialog.h"
#include "displaysettings.h"
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QScrollArea>
#include <QTabWidget>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QProgressDialog>
#include <QApplication>
#include <QDateTime>
#include <algorithm>
#include <cmath>

namespace {
constexpr double pi=3.14159265358979323846;
const QColor endColor("#167b67"),loadColor("#bd5d4e"),momentColor("#7861aa"),ink("#304b59");
QLabel* label(const QString&s){auto*w=new QLabel(s);w->setWordWrap(true);w->setTextFormat(Qt::PlainText);w->setTextInteractionFlags(Qt::TextSelectableByMouse);return w;}
QTableWidget* table(QStringList headers,const char*name){auto*w=new QTableWidget;w->setObjectName(name);w->setColumnCount(headers.size());w->setHorizontalHeaderLabels(headers);w->setEditTriggers(QAbstractItemView::NoEditTriggers);w->setAlternatingRowColors(true);w->setSelectionBehavior(QAbstractItemView::SelectRows);w->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);w->horizontalHeader()->setStretchLastSection(true);return w;}
void row(QTableWidget*w,const QStringList&cells){const int r=w->rowCount();w->insertRow(r);for(int i=0;i<cells.size();++i){auto*item=new QTableWidgetItem(cells[i]);item->setToolTip(cells[i]);w->setItem(r,i,item);}}
QString endsText(const FreeBodyDiagram&b,bool atA){const auto&e=b.ends;return QString(atA?"A 端 %1：":"B 端 %1：").arg(atA?b.a.id:b.b.id)+"Fx="+(atA?e.ax:e.bx).text()+" kN，Fy="+(atA?e.ay:e.by).text()+" kN，M="+(atA?e.ma:e.mb).text()+" kN·m";}
QString location(const FreeBodyDiagram&b,const FreeBodyLoad&l){return !l.nodeId.isEmpty()?l.nodeId:l.type=="uniform"?"s="+b.distanceText(l.start*b.length)+"～"+b.distanceText(l.end*b.length)+" m":"s="+b.distanceText(l.t*b.length)+" m";}
void arrow(QPainter&p,QPointF from,QPointF to,QColor color){const auto d=to-from;const double length=std::hypot(d.x(),d.y());if(length==0)return;const auto unit=d/length;const QPointF n(-unit.y(),unit.x());p.setPen(QPen(color,2.4));p.drawLine(from,to);p.drawLine(to,to-unit*10+n*4);p.drawLine(to,to-unit*10-n*4);}
double direction(const Expression&e){return e.referenceSign()<0?-1:1;}
int textHeight(const QFontMetrics&fm,const QString&text,int width){return std::max(24,fm.boundingRect(QRect(0,0,width,100000),Qt::TextWordWrap|Qt::TextWrapAnywhere,text).height()+8);}
}
FreeBodyView::FreeBodyView(QWidget*parent):QWidget(parent){setObjectName("freeBodyView");setMinimumWidth(760);setAccessibleName("单根杆件分离受力分析图");}
void FreeBodyView::setBody(FreeBodyDiagram body){body_=std::move(body);setMinimumHeight(logicalHeight());updateGeometry();update();}
QStringList FreeBodyView::legendLines()const{
    if(!body_)return {};
    const auto&b=*body_;QStringList lines{endsText(b,true),endsText(b,false)};
    for(const auto&load:b.loads)lines<<load.id+" · "+b.loadDescription(load)+"；"+location(b,load);
    for(const auto&load:b.nodeLoads)lines<<"节点载荷 "+load.id+"（"+load.nodeId+"）："+b.loadDescription(load)+"；已计入该端节点对本杆的作用，不重复画箭头。";
    lines<<"平衡式：ΣFx="+b.sumFx.text()+"，ΣFy="+b.sumFy.text()+"，ΣM_A="+b.sumMoment.text()+(b.solved?(b.equilibrium?"（平衡检查通过）":"（残差超出容差）"):"；待求端部作用应满足三式均为 0。");
    if(!b.error.isEmpty())lines<<"端部作用待求："+b.error;
    lines<<"约定：X 向右、Y 向上、力矩逆时针为正。符号箭头仅表示参考方向，实际方向以表达式正负为准。箭头长度不表示力的大小比例。";
    return lines;
}
int FreeBodyView::logicalHeight()const{QFont font=this->font();font.setPixelSize(14);QFontMetrics fm(font);int height=580;for(const auto&line:legendLines())height+=textHeight(fm,line,1048);return std::max(680,height+12);}
QSize FreeBodyView::sizeHint()const{return {1100,logicalHeight()};}
QImage FreeBodyView::renderImage(int width){
    const int height=qRound(double(width)*logicalHeight()/1100);if(width<100||width>6000||height>30000||double(width)*height>60000000)return {};
    QImage image(width,height,QImage::Format_ARGB32_Premultiplied);if(image.isNull())return image;image.fill(Qt::white);QPainter p(&image);p.setFont(font());draw(p,QRectF(0,0,width,height));return image;
}
void FreeBodyView::paintEvent(QPaintEvent*){QPainter p(this);draw(p,rect());}
void FreeBodyView::draw(QPainter&p,const QRectF&area){
    glyphs_.clear();p.fillRect(area,Qt::white);if(!body_)return;
    const auto&b=*body_;p.save();const double scale=std::min(area.width()/1100,area.height()/logicalHeight());p.translate(area.left()+(area.width()-1100*scale)/2,area.top());p.scale(scale,scale);p.setRenderHint(QPainter::Antialiasing);
    auto font=p.font();font.setPixelSize(21);font.setBold(true);p.setFont(font);p.setPen(ink);p.drawText(QRectF(24,14,1052,32),Qt::AlignLeft|Qt::AlignVCenter,b.memberId+(b.solved?" · 杆件受力分析图":" · 待求受力示意图"));
    font.setPixelSize(14);font.setBold(false);p.setFont(font);
    p.drawText(QRectF(24,52,1052,48),Qt::TextWordWrap,b.coordinateCaption+QString("；%1 (%2, %3) → %4 (%5, %6)；长度 %7 m").arg(b.a.id,b.distanceText(b.a.p.x()),b.distanceText(b.a.p.y()),b.b.id,b.distanceText(b.b.p.x()),b.distanceText(b.b.p.y()),b.distanceText(b.length)));
    p.setPen(b.solved?endColor:QColor("#9e7031"));p.drawText(QRectF(24,104,1052,24),Qt::AlignLeft|Qt::AlignVCenter,b.solved?"绿色：节点对本杆的端部作用    红色 / 紫色：直接施加在本杆上的荷载":"端部量使用待求符号；此图为分离体示意，不是已求出的数值结果。");
    const QPointF delta=b.b.p-b.a.p;const double factor=std::min(std::abs(delta.x())>0?500/std::abs(delta.x()):1e20,std::abs(delta.y())>0?280/std::abs(delta.y()):1e20);
    const auto offset=QPointF(delta.x(),-delta.y())*factor/2;const QPointF a=QPointF(550,320)-offset,c=QPointF(550,320)+offset;const bool vertical=std::abs(delta.y())>std::abs(delta.x());
    auto at=[&](double t){return a+(c-a)*t;};
    auto tag=[&](const QString&text,QPointF point,QColor color){const double width=p.fontMetrics().horizontalAdvance(text)+10;QRectF box(std::clamp(point.x()-width/2,225.,865.-width),point.y()-11,width,23);p.fillRect(box,QColor(255,255,255,235));p.setPen(color);p.drawText(box,Qt::AlignCenter,text);};
    auto force=[&](const QString&id,const QString&kind,QPointF anchor,const Expression&value,bool x){if(value.isZero())return;const double sign=direction(value);const QPointF vector=x?QPointF(sign*60,0):QPointF(0,-sign*60);const auto start=anchor;
        arrow(p,start,start+vector,kind=="end"?endColor:loadColor);glyphs_.push_back({id,kind,anchor,vector});};
    auto couple=[&](const QString&id,const QString&kind,QPointF center,const Expression&value,double radius){if(value.isZero())return;const double sign=direction(value);const QColor color=kind=="end"?endColor:momentColor;const QRectF arc(center.x()-radius,center.y()-radius,radius*2,radius*2);QPainterPath curve;curve.arcMoveTo(arc,0);curve.arcTo(arc,0,sign*270);p.setPen(QPen(color,2.4));p.setBrush(Qt::NoBrush);p.drawPath(curve);const double angle=sign*1.5*pi;const QPointF tip=center+QPointF(radius*std::cos(angle),-radius*std::sin(angle)),tangent(-sign*std::sin(angle),-sign*std::cos(angle));arrow(p,tip-tangent*10,tip,color);glyphs_.push_back({id,kind,center,QPointF(0,sign)});};
    p.setPen(QPen(QColor("#354f60"),5,Qt::SolidLine,Qt::RoundCap));p.drawLine(a,c);
    for(bool isA:{true,false}){const QPointF point=isA?a:c;const auto&node=isA?b.a:b.b;const auto&fx=isA?b.ends.ax:b.ends.bx;const auto&fy=isA?b.ends.ay:b.ends.by;const auto&mz=isA?b.ends.ma:b.ends.mb;const QString end=isA?"A":"B";
        force(end+".Fx","end",point,fx,true);force(end+".Fy","end",point,fy,false);couple(end+".M","end",point,mz,34);
        p.setPen(QPen(ink,2));p.setBrush(node.hinge?Qt::white:ink);p.drawEllipse(point,node.hinge?7:4,node.hinge?7:4);p.setBrush(Qt::NoBrush);p.setPen(ink);p.drawText(point+QPointF(10,-12),end+" · "+node.id+(node.hinge?" 内铰":""));
        const double x=vertical?(isA?18:885):(point.x()<550?18:885),y=std::clamp(point.y()-70,150.,405.);QRectF box(x,y,197,160);p.setPen(QPen(QColor("#c5ddd5"),1));p.setBrush(QColor("#f0f8f5"));p.drawRoundedRect(box,6,6);p.setBrush(Qt::NoBrush);p.setPen(endColor);p.drawText(box.adjusted(10,7,-8,-125),Qt::AlignLeft|Qt::AlignVCenter,end+" 端 · "+node.id+" · "+b.endKind(isA));
        const QStringList values{"Fx="+fx.text()+" kN","Fy="+fy.text()+" kN","M="+mz.text()+" kN·m"};for(int i=0;i<values.size();++i){p.setPen(ink);p.drawText(QRectF(x+10,y+38+i*32,177,28),Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(values[i],Qt::ElideRight,177));}
    }
    for(int i=0;i<b.loads.size();++i){const auto&load=b.loads[i];const double lane=i%4;
        if(load.type=="uniform"){
            const auto x=at(load.start),y=at(load.end);const double rx=load.fx.isZero()?0:load.fx.isConstant()?load.fx.constantValue():direction(load.fx),ry=load.fy.isZero()?0:load.fy.isConstant()?load.fy.constantValue():direction(load.fy);
            const double magnitude=std::hypot(rx,ry);const QPointF unit=magnitude?QPointF(rx/magnitude,-ry/magnitude):QPointF(0,1);const auto rod=(c-a)/std::hypot((c-a).x(),(c-a).y());QPointF shift;
            if(std::abs(rod.x()*unit.y()-rod.y()*unit.x())<.35)shift={-rod.y()*38,rod.x()*38};
            const QPointF side=shift-unit*(80+lane*20);p.setPen(QPen(loadColor,1.7));p.drawLine(x+side,y+side);const int count=std::clamp(int(std::hypot((y-x).x(),(y-x).y())/36)+1,2,14);
            for(int j=0;j<count;++j){const auto anchor=x+(y-x)*(double(j)/(count-1));if(magnitude)arrow(p,anchor+side,anchor+shift-unit*7,loadColor);}
            p.setPen(QPen(QColor("#aebdc6"),1,Qt::DashLine));p.drawLine(x,x+side);p.drawLine(y,y+side);tag(load.id,(x+y)/2+side+QPointF(0,-18),loadColor);glyphs_.push_back({load.id,"uniform",x,y-x});
        }else{const auto anchor=at(load.t);if(load.type=="moment"){couple(load.id,"load",anchor,load.mz,22+lane*5);tag(load.id,anchor+QPointF(vertical?48:0,vertical?0:-42-lane*16),momentColor);}
            else{force(load.id+".Fx","load",anchor,load.fx,true);force(load.id+".Fy","load",anchor,load.fy,false);tag(load.id,anchor+QPointF(vertical?80:0,vertical?0:-82-lane*16),loadColor);}}
    }
    p.setPen(QPen(QColor("#9baeb8"),1));const bool straightAxis=std::abs(delta.x())<1e-9||std::abs(delta.y())<1e-9;const QPointF dimensionOffset=vertical?QPointF(145,0):QPointF(0,straightAxis?145:80);p.drawLine(a+dimensionOffset,c+dimensionOffset);p.drawLine(a,a+dimensionOffset);p.drawLine(c,c+dimensionOffset);tag("长度 "+b.distanceText(b.length)+" m",(a+c)/2+dimensionOffset+(vertical?QPointF(0,15):QPointF(0,18)),ink);
    p.setPen(QColor("#8296a3"));p.drawText(QRectF(24,550,1052,24),Qt::AlignLeft|Qt::AlignVCenter,"端部量均为节点对本杆的作用；完整表达式、荷载位置及节点荷载说明如下。");
    double y=580;for(const auto&line:legendLines()){const int height=textHeight(p.fontMetrics(),line,1048);p.setPen(ink);p.drawText(QRectF(26,y,1048,height),Qt::TextWordWrap|Qt::TextWrapAnywhere,line);y+=height;}
    p.restore();
}

FreeBodyDialog::FreeBodyDialog(const Model&model,const QString&memberId,QWidget*parent):QDialog(parent){
    auto uiFont=font();uiFont.setPixelSize(14);setFont(uiFont);
    setObjectName("freeBodyDialog");setWindowTitle("杆件受力分析图 · 分离体");resize(1180,900);setMinimumSize(860,650);auto*layout=new QVBoxLayout(this);
    layout->addWidget(label("每根杆单独分离：外荷载与两端节点作用共同构成受力图。节点载荷已包含在端部作用中，不重复施加。符号箭头仅作参考，正负以表达式为准。"));
    auto*controls=new QHBoxLayout;controls->addWidget(label("杆件"));members_=new QComboBox;members_->setObjectName("freeBodyMember");controls->addWidget(members_,1);
    auto*save=new QPushButton("导出当前 PNG");save->setObjectName("freeBodyExportCurrent");auto*batch=new QPushButton("导出全部 PNG");batch->setObjectName("freeBodyExportAll");controls->addWidget(save);controls->addWidget(batch);layout->addLayout(controls);
    summary_=label("");summary_->setObjectName("freeBodySummary");layout->addWidget(summary_);message_=label("");message_->setObjectName("freeBodyMessage");message_->setStyleSheet("color:#ae493e;");layout->addWidget(message_);
    auto*tabs=new QTabWidget;tabs->setObjectName("freeBodyTabs");auto*scroll=new QScrollArea;scroll->setWidgetResizable(true);view_=new FreeBodyView;scroll->setWidget(view_);tabs->addTab(scroll,"受力分析图");
    details_=table({"类型","对象","位置 / 区段","Fx 或 qx","Fy 或 qy","M / kN·m","说明"},"freeBodyDetails");tabs->addTab(details_,"作用明细与平衡式");all_=table({"杆件","端点","长度 / m","端部作用","平衡检查"},"freeBodyAllMembers");tabs->addTab(all_,"全部杆件");layout->addWidget(tabs,1);
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Close);buttons->button(QDialogButtonBox::Close)->setText("关闭");auto*precision=buttons->addButton("数字显示精度",QDialogButtonBox::ActionRole);precision->setObjectName("freeBodyPrecision");layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    try{diagrams_=FreeBodySolver::calculate(model);}catch(const std::exception&e){message_->setText(QString::fromUtf8(e.what()));}
    for(const auto&body:diagrams_)members_->addItem(body.memberId+" · "+body.a.id+" → "+body.b.id,body.memberId);
    save->setEnabled(!diagrams_.isEmpty());batch->setEnabled(!diagrams_.isEmpty());
    connect(members_,&QComboBox::currentIndexChanged,this,[this](int){refreshCurrent();});connect(all_,&QTableWidget::cellDoubleClicked,this,[this,tabs](int r,int){members_->setCurrentIndex(r);tabs->setCurrentIndex(0);});
    connect(precision,&QPushButton::clicked,this,[this]{if(editDisplaySettings(this)){refreshAll();refreshCurrent();}});
    connect(save,&QPushButton::clicked,this,[this]{const auto name=members_->currentData().toString()+"_free_body.png";const auto path=QFileDialog::getSaveFileName(this,"导出当前杆件受力图",name,"PNG 图片 (*.png)");if(!path.isEmpty())saveCurrentPng(path);});
    connect(batch,&QPushButton::clicked,this,[this]{const auto directory=QFileDialog::getExistingDirectory(this,"选择受力图保存目录");if(directory.isEmpty())return;const auto folder=QDir(directory).filePath("杆件受力图_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz"));saveAllPng(folder);});
    refreshAll();const int selected=members_->findData(memberId);if(selected>=0)members_->setCurrentIndex(selected);refreshCurrent();
}
void FreeBodyDialog::refreshAll(){all_->setRowCount(0);for(const auto&b:diagrams_)row(all_,{b.memberId,b.a.id+" → "+b.b.id,b.distanceText(b.length),b.solved?"已求解":"待求示意",b.solved?(b.equilibrium?"通过":"残差超限"):b.error});}
void FreeBodyDialog::refreshCurrent(){
    const int index=members_->currentIndex();if(index<0||index>=diagrams_.size())return;const auto&b=diagrams_[index];view_->setBody(b);details_->setRowCount(0);
    row(details_,{"A 端节点作用",b.a.id,"s=0",b.ends.ax.text()+" kN",b.ends.ay.text()+" kN",b.ends.ma.text(),b.endKind(true)});
    row(details_,{"B 端节点作用",b.b.id,"s="+b.distanceText(b.length),b.ends.bx.text()+" kN",b.ends.by.text()+" kN",b.ends.mb.text(),b.endKind(false)});
    auto add=[&](const FreeBodyLoad&l,bool nodal){row(details_,{nodal?"节点载荷（说明）":l.type=="uniform"?"均布荷载":l.type=="moment"?"集中力偶":"集中力",l.id,location(b,l),l.fx.text()+(l.type=="uniform"?" kN/m":" kN"),l.fy.text()+(l.type=="uniform"?" kN/m":" kN"),l.mz.text(),nodal?"已计入端部作用，不重复画力":"直接施加在本杆"});};
    for(const auto&l:b.loads)add(l,false);
    for(const auto&l:b.nodeLoads)add(l,true);
    row(details_,{"平衡式","ΣFx / ΣFy / ΣM_A","",b.sumFx.text()+" kN",b.sumFy.text()+" kN",b.sumMoment.text(),b.solved?(b.equilibrium?"平衡检查通过":"残差超限"):"待求：三式均应等于 0"});
    const int solved=std::count_if(diagrams_.cbegin(),diagrams_.cend(),[](const auto&body){return body.solved;});summary_->setText(QString("%1 · 长度 %2 m；共 %3 根杆，已求解 %4 根，待求 %5 根。%6").arg(b.memberId,b.distanceText(b.length)).arg(diagrams_.size()).arg(solved).arg(diagrams_.size()-solved).arg(b.solved?(b.equilibrium?"本杆平衡检查通过。":"本杆残差超限。"):"本杆显示待求端部作用。"));
    message_->setText(b.error);details_->resizeRowsToContents();
}
bool FreeBodyDialog::saveCurrentPng(const QString&path){
    if(!view_->body()){message_->setText("没有可导出的杆件。");return false;}
    const auto image=view_->renderImage();const bool ok=!image.isNull()&&image.save(path,"PNG");message_->setText(ok?"已导出："+path:"未能导出图片，请检查目录或图像大小。");return ok;
}
QStringList FreeBodyDialog::saveAllPng(const QString&directory){
    QStringList saved;QDir folder(directory);if(!folder.exists()&&!QDir().mkpath(directory)){message_->setText("无法创建保存目录。");return saved;}
    QProgressDialog progress("正在导出杆件受力图…","取消",0,diagrams_.size(),this);progress.setWindowModality(Qt::WindowModal);progress.setMinimumDuration(500);
    FreeBodyView renderer;int index=0;for(const auto&b:diagrams_){progress.setValue(index++);QApplication::processEvents();if(progress.wasCanceled())break;renderer.setBody(b);QString path=folder.filePath(b.memberId+"_free_body.png");int suffix=2;while(QFileInfo::exists(path))path=folder.filePath(b.memberId+QString("_free_body_%1.png").arg(suffix++));const auto image=renderer.renderImage();if(!image.isNull()&&image.save(path,"PNG"))saved<<path;}
    progress.setValue(diagrams_.size());
    message_->setText(QString("已导出 %1 / %2 张受力图：%3").arg(saved.size()).arg(diagrams_.size()).arg(directory));return saved;
}
