#include "templatebutton.h"
#include <QApplication>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QPainter>

TemplateButton::TemplateButton(QString type,QWidget*parent):QPushButton(type=="triangle"?"△ 三角形 · Shift 等边":"□ 矩形 / 正方形",parent),type_(std::move(type)){
    setObjectName("palette_"+type_);setCheckable(true);setMinimumHeight(36);setToolTip(type_=="triangle"?"点击后拖出三角形，Shift 等边，拖动中按空格切换正倒；靠近已有节点可吸附共用边。也可从按钮直接拖放。":"点击后拖出任意宽高矩形，Shift 正方形；放置后拖动边杆调整宽高。也可从按钮直接拖放。");
}
void TemplateButton::mousePressEvent(QMouseEvent*e){press_=e->pos();dragged_=false;QPushButton::mousePressEvent(e);}
void TemplateButton::mouseMoveEvent(QMouseEvent*e){
    if(!(e->buttons()&Qt::LeftButton)||(e->pos()-press_).manhattanLength()<QApplication::startDragDistance()){QPushButton::mouseMoveEvent(e);return;}
    if(dragged_)return;
    dragged_=true;setDown(false);auto*drag=new QDrag(this);auto*mime=new QMimeData;mime->setData("application/x-rod-studio-template",type_.toUtf8());drag->setMimeData(mime);
    QPixmap preview(112,84);preview.fill(Qt::transparent);QPainter p(&preview);p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(QColor("#17846f"),3));p.setBrush(QColor(235,248,242,200));if(type_=="triangle"){QPolygonF polygon;polygon<<QPointF(8,68)<<QPointF(104,68)<<QPointF(56,8);p.drawPolygon(polygon);}else p.drawRect(QRectF(20,6,72,72));p.end();drag->setPixmap(preview);drag->setHotSpot(QPoint(12,68));drag->exec(Qt::CopyAction);drag->deleteLater();
}
void TemplateButton::mouseReleaseEvent(QMouseEvent*e){if(dragged_){dragged_=false;setDown(false);e->accept();return;}QPushButton::mouseReleaseEvent(e);}
