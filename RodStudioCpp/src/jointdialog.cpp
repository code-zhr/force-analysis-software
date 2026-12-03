#include "jointdialog.h"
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
#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include <QProgressDialog>
#include <QApplication>
#include <algorithm>
#include <cmath>

namespace {
const QColor ink("#304b59"),external("#bd5d4e"),reaction("#a16a24");
const QVector<QColor> colors{QColor("#167b67"),QColor("#3e66a0"),QColor("#8560a3"),QColor("#548233")};
QLabel*label(const QString&s){auto*w=new QLabel(s);w->setWordWrap(true);w->setTextFormat(Qt::PlainText);w->setTextInteractionFlags(Qt::TextSelectableByMouse);return w;}
QTableWidget*table(QStringList titles,const char*name){auto*w=new QTableWidget;w->setObjectName(name);w->setColumnCount(titles.size());w->setHorizontalHeaderLabels(titles);w->setEditTriggers(QAbstractItemView::NoEditTriggers);w->setAlternatingRowColors(true);w->setSelectionBehavior(QAbstractItemView::SelectRows);w->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);w->horizontalHeader()->setStretchLastSection(true);return w;}
void row(QTableWidget*w,const QStringList&cells){const int r=w->rowCount();w->insertRow(r);for(int i=0;i<cells.size();++i){auto*item=new QTableWidgetItem(cells[i]);item->setToolTip(cells[i]);w->setItem(r,i,item);}}
QString values(const Expression&x,const Expression&y,const Expression&m){return "Fx="+x.text()+" kN，Fy="+y.text()+" kN，M="+m.text()+" kN·m";}
QString loadValues(const FreeBodyLoad&l){return l.type=="moment"?"C="+l.mz.text()+" kN·m":values(l.fx,l.fy,l.mz);}
int lineHeight(const QFontMetrics&fm,const QString&s){return std::max(26,fm.boundingRect(QRect(0,0,1048,100000),Qt::TextWordWrap|Qt::TextWrapAnywhere,s).height()+8);}
double reference(const Expression&e){return e.isZero()?0:e.isConstant()?e.constantValue():e.referenceSign()<0?-1:1;}
void arrow(QPainter&p,QPointF from,QPointF to,QColor color){const auto d=to-from;const auto length=std::hypot(d.x(),d.y());if(length<=0)return;const auto u=d/length;const QPointF n(-u.y(),u.x());p.setPen(QPen(color,2.6));p.drawLine(from,to);p.drawLine(to,to-u*11+n*4);p.drawLine(to,to-u*11-n*4);}
}
JointFreeBodyView::JointFreeBodyView(QWidget*parent):QWidget(parent){setObjectName("jointFreeBodyView");setMinimumWidth(760);setAccessibleName("铰链与节点分离受力分析图");}
void JointFreeBodyView::setBody(JointFreeBodyDiagram body){body_=std::move(body);setMinimumHeight(logicalHeight());updateGeometry();update();}
QStringList JointFreeBodyView::legendLines()const{
    if(!body_)return {};
    const auto&b=*body_;QStringList lines;
    for(const auto&m:b.members)lines<<m.memberId+" 对 "+b.node.id+" 的作用："+values(m.fx,m.fy,m.mz);
    for(const auto&l:b.nodeLoads)lines<<"节点外荷载 "+l.id+"："+loadValues(l);
    if(!b.node.support.isEmpty())lines<<"支座对节点的反力："+values(b.rx,b.ry,b.rm);
    lines<<"平衡式：ΣFx="+b.sumFx.text()+"，ΣFy="+b.sumFy.text()+"，ΣM="+b.sumMoment.text()+(b.solved?(b.equilibrium?"（平衡检查通过）":"（残差超出容差）"):"；待求量应满足三式均为 0。");
    if(!b.error.isEmpty())lines<<"端部作用待求："+b.error;
    lines<<"实线箭头表示杆对节点的作用，方向与杆件受力图中该端节点对杆的作用相反。虚线仅表示相连杆的方向；杆上的荷载不在节点图中重复施加。";
    lines<<"约定：X 向右、Y 向上，力矩逆时针为正；数值合力方向由 Fx、Fy 确定。符号箭头仅表示参考方向，以表达式正负为准；箭头长度不表示大小比例。";return lines;
}
int JointFreeBodyView::logicalHeight()const{auto f=font();f.setPixelSize(14);QFontMetrics fm(f);int h=550;for(const auto&line:legendLines())h+=lineHeight(fm,line);return std::max(700,h+12);}
QSize JointFreeBodyView::sizeHint()const{return {1100,logicalHeight()};}
QImage JointFreeBodyView::renderImage(int width){const int height=qRound(double(width)*logicalHeight()/1100);if(width<100||width>6000||height>30000||double(width)*height>60000000)return {};QImage image(width,height,QImage::Format_ARGB32_Premultiplied);if(image.isNull())return {};image.fill(Qt::white);QPainter p(&image);p.setFont(font());draw(p,QRectF(0,0,width,height));return image;}
void JointFreeBodyView::paintEvent(QPaintEvent*){QPainter p(this);draw(p,rect());}
void JointFreeBodyView::draw(QPainter&p,const QRectF&area){
    glyphs_.clear();p.fillRect(area,Qt::white);if(!body_)return;const auto&b=*body_;p.save();const double scale=std::min(area.width()/1100,area.height()/logicalHeight());p.translate(area.left()+(area.width()-1100*scale)/2,area.top());p.scale(scale,scale);p.setRenderHint(QPainter::Antialiasing);
    auto f=font();f.setPixelSize(21);f.setBold(true);p.setFont(f);p.setPen(ink);p.drawText(QRectF(24,14,1052,32),Qt::AlignLeft|Qt::AlignVCenter,b.node.id+" · "+b.kind()+(b.solved?"受力分析图":"待求受力示意图"));f.setPixelSize(14);f.setBold(false);p.setFont(f);
    p.drawText(QRectF(24,52,1052,45),Qt::TextWordWrap,b.coordinateCaption+"；位置 ("+b.coordinateText(b.node.p.x())+", "+b.coordinateText(b.node.p.y())+") m；连接 "+QString::number(b.members.size())+" 根杆");
    p.setPen(b.solved?QColor("#167b67"):reaction);p.drawText(QRectF(24,105,1052,40),Qt::TextWordWrap,b.solved?"彩色：相连杆对节点的作用    红色：节点外荷载    棕色：支座反力":"待求量保留符号；此图为分离体示意，不是已求出的数值结果。");
    const QPointF center(550,325);int lane=0;
    auto tag=[&](const QString&text,QPointF point,QColor color){p.setPen(color);const bool left=point.x()<center.x()-10;QRectF rect(left?point.x()-195:point.x()+7,point.y()-12,188,26);p.fillRect(rect,QColor(255,255,255,235));p.drawText(rect,(left?Qt::AlignRight:Qt::AlignLeft)|Qt::AlignVCenter,text);};
    auto action=[&](const QString&id,const QString&kind,const Expression&x,const Expression&y,const Expression&m,QColor color){const int index=lane++;
        if(!x.isZero()||!y.isZero()){double rx=reference(x),ry=reference(y),mag=std::hypot(rx,ry);if(!std::isfinite(mag)){rx=x.isZero()?0:x.referenceSign();ry=y.isZero()?0:y.referenceSign();mag=std::hypot(rx,ry);}if(mag>0){const auto vector=QPointF(rx,-ry)/mag*(110+18*(index%4));arrow(p,center,center+vector,color);tag(id,center+vector+QPointF(0,12*(index%3)),color);glyphs_<<FreeBodyGlyph{id,kind,center,vector};}}
        if(!m.isZero()){const double sign=m.referenceSign()<0?-1:1,r=38+9*(index%4),pi=3.14159265358979323846;QRectF arc(center.x()-r,center.y()-r,r*2,r*2);QPainterPath path;path.arcMoveTo(arc,0);path.arcTo(arc,0,sign*270);p.setPen(QPen(color,2.4));p.drawPath(path);const double angle=sign*1.5*pi;const QPointF tip=center+QPointF(r*std::cos(angle),-r*std::sin(angle)),tangent(-sign*std::sin(angle),-sign*std::cos(angle));arrow(p,tip-tangent*10,tip,color);tag(id+" · M",center+QPointF(-80-r,38+index*16),color);glyphs_<<FreeBodyGlyph{id+".M",kind,center,QPointF(0,sign)};}
    };
    for(int i=0;i<b.members.size();++i){const auto&m=b.members[i];const auto unit=QPointF(m.direction.x(),-m.direction.y())/std::hypot(m.direction.x(),m.direction.y());p.setPen(QPen(QColor("#bdc8d0"),2,Qt::DashLine));p.drawLine(center,center+unit*90);tag("连接 "+m.memberId+" → "+m.otherNodeId,center+unit*90+QPointF(-unit.y()*25,unit.x()*25),QColor("#8b9aa5"));}
    for(int i=0;i<b.members.size();++i){const auto&m=b.members[i];action(m.memberId,"member",m.fx,m.fy,m.mz,colors[i%colors.size()]);}
    for(const auto&l:b.nodeLoads)action(l.id,"load",l.fx,l.fy,l.mz,external);
    if(!b.node.support.isEmpty())action("R · "+b.node.id,"reaction",b.rx,b.ry,b.rm,reaction);
    p.setPen(QPen(ink,2));p.setBrush(Qt::white);p.drawEllipse(center,b.node.hinge?9:6,b.node.hinge?9:6);p.setBrush(Qt::NoBrush);p.setPen(ink);p.drawText(center+QPointF(12,-13),b.node.id);
    p.setPen(QColor("#8296a3"));p.drawText(QRectF(24,510,1052,26),Qt::AlignLeft|Qt::AlignVCenter,"完整分量与节点平衡式如下。每项外荷载只在其实际作用的分离体中计入一次。");
    double y=550;for(const auto&line:legendLines()){const int h=lineHeight(p.fontMetrics(),line);p.setPen(ink);p.drawText(QRectF(26,y,1048,h),Qt::TextWordWrap|Qt::TextWrapAnywhere,line);y+=h;}p.restore();
}
JointFreeBodyDialog::JointFreeBodyDialog(const Model&model,const QString&nodeId,QWidget*parent):QDialog(parent){
    auto f=font();f.setPixelSize(14);setFont(f);setObjectName("jointFreeBodyDialog");setWindowTitle("铰链 / 节点受力分析图");resize(1180,900);setMinimumSize(860,650);auto*layout=new QVBoxLayout(this);layout->addWidget(label("单独取出铰链或节点，显示相连杆对它的作用、节点外荷载及支座反力。每根杆对节点的力，与杆件图中的对应端部力等大反向。"));
    auto*controls=new QHBoxLayout;controls->addWidget(label("铰链 / 节点"));nodes_=new QComboBox;nodes_->setObjectName("jointFreeBodyNode");controls->addWidget(nodes_,1);auto*save=new QPushButton("导出当前 PNG");save->setObjectName("jointExportCurrent");auto*batch=new QPushButton("导出全部节点 PNG");batch->setObjectName("jointExportAll");controls->addWidget(save);controls->addWidget(batch);layout->addLayout(controls);
    summary_=label("");summary_->setObjectName("jointSummary");layout->addWidget(summary_);message_=label("");message_->setObjectName("jointMessage");message_->setStyleSheet("color:#ae493e");layout->addWidget(message_);
    auto*tabs=new QTabWidget;tabs->setObjectName("jointTabs");auto*scroll=new QScrollArea;scroll->setWidgetResizable(true);view_=new JointFreeBodyView;scroll->setWidget(view_);tabs->addTab(scroll,"节点受力图");details_=table({"作用来源","对象","Fx / kN","Fy / kN","M / kN·m","说明"},"jointDetails");tabs->addTab(details_,"作用明细与平衡式");all_=table({"节点","连接类型","相连杆数","求解状态","平衡检查"},"jointAllNodes");tabs->addTab(all_,"全部节点");layout->addWidget(tabs,1);
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Close);buttons->button(QDialogButtonBox::Close)->setText("关闭");auto*precision=buttons->addButton("数字显示精度",QDialogButtonBox::ActionRole);precision->setObjectName("jointPrecision");layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    try{diagrams_=JointFreeBodySolver::calculate(model);}catch(const std::exception&e){message_->setText(QString::fromUtf8(e.what()));}
    for(const auto&b:diagrams_)nodes_->addItem(b.node.id+" · "+b.kind(),b.node.id);
    save->setEnabled(!diagrams_.isEmpty());batch->setEnabled(!diagrams_.isEmpty());
    connect(nodes_,&QComboBox::currentIndexChanged,this,[this](int){refreshCurrent();});connect(all_,&QTableWidget::cellDoubleClicked,this,[this,tabs](int r,int){nodes_->setCurrentIndex(r);tabs->setCurrentIndex(0);});
    connect(precision,&QPushButton::clicked,this,[this]{if(editDisplaySettings(this)){refreshAll();refreshCurrent();}});
    connect(save,&QPushButton::clicked,this,[this]{const auto path=QFileDialog::getSaveFileName(this,"导出节点受力图",nodes_->currentData().toString()+"_joint_free_body.png","PNG 图片 (*.png)");if(!path.isEmpty())saveCurrentPng(path);});
    connect(batch,&QPushButton::clicked,this,[this]{const auto folder=QFileDialog::getExistingDirectory(this,"选择节点受力图保存目录");if(!folder.isEmpty())saveAllPng(QDir(folder).filePath("节点受力图_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz")));});
    refreshAll();int selected=nodes_->findData(nodeId);if(selected<0)for(int i=0;i<diagrams_.size();++i)if(diagrams_[i].node.hinge){selected=i;break;}if(selected>=0)nodes_->setCurrentIndex(selected);refreshCurrent();
}
void JointFreeBodyDialog::refreshAll(){all_->setRowCount(0);for(const auto&b:diagrams_)row(all_,{b.node.id,b.kind(),QString::number(b.members.size()),b.solved?"已求解":"待求示意",b.solved?(b.equilibrium?"通过":"残差超限"):b.error});}
void JointFreeBodyDialog::refreshCurrent(){
    const int i=nodes_->currentIndex();if(i<0||i>=diagrams_.size())return;const auto&b=diagrams_[i];view_->setBody(b);details_->setRowCount(0);
    for(const auto&m:b.members)row(details_,{"相连杆的作用",m.memberId,m.fx.text(),m.fy.text(),m.mz.text(),"杆对节点；与杆件图端部作用相反"});
    for(const auto&l:b.nodeLoads)row(details_,{"节点外荷载",l.id,l.fx.text(),l.fy.text(),l.mz.text(),"直接施加在节点"});
    if(!b.node.support.isEmpty())row(details_,{"支座反力",b.node.id,b.rx.text(),b.ry.text(),b.rm.text(),"支座对节点"});
    row(details_,{"平衡式","ΣFx / ΣFy / ΣM",b.sumFx.text(),b.sumFy.text(),b.sumMoment.text(),b.solved?(b.equilibrium?"平衡检查通过":"残差超限"):"待求：三式均应为 0"});details_->resizeRowsToContents();
    summary_->setText(b.node.id+" · "+b.kind()+"；连接 "+QString::number(b.members.size())+" 根杆；"+(b.solved?(b.equilibrium?"平衡检查通过。":"残差超限。"):"端部作用待求。"));message_->setText(b.error);
}
bool JointFreeBodyDialog::saveCurrentPng(const QString&path){if(!view_->body()){message_->setText("没有可导出的节点。");return false;}const auto image=view_->renderImage();const bool ok=!image.isNull()&&image.save(path,"PNG");message_->setText(ok?"已导出："+path:"未能导出，请检查目录或图像大小。");return ok;}
QStringList JointFreeBodyDialog::saveAllPng(const QString&directory){
    QStringList saved;QDir folder(directory);if(!folder.exists()&&!QDir().mkpath(directory)){message_->setText("无法创建保存目录。");return saved;}QProgressDialog progress("正在导出节点受力图…","取消",0,diagrams_.size(),this);progress.setWindowModality(Qt::WindowModal);progress.setMinimumDuration(500);JointFreeBodyView renderer;int i=0;
    for(const auto&b:diagrams_){progress.setValue(i++);QApplication::processEvents();if(progress.wasCanceled())break;renderer.setBody(b);QString path=folder.filePath(b.node.id+"_joint_free_body.png");int suffix=2;while(QFileInfo::exists(path))path=folder.filePath(b.node.id+QString("_joint_free_body_%1.png").arg(suffix++));const auto image=renderer.renderImage();if(!image.isNull()&&image.save(path,"PNG"))saved<<path;}progress.setValue(diagrams_.size());message_->setText(QString("已导出 %1 / %2 张：%3").arg(saved.size()).arg(diagrams_.size()).arg(directory));return saved;
}
