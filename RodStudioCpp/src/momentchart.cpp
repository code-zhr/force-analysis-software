#include "displayformat.h"
#include "momentchart.h"
#include "diagramannotations.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <algorithm>
#include <cmath>

namespace {
QString f(double x){return DisplayFormat::number(x);}
double rangeFor(double value){
    if(value<=0)return 1;
    const double power=std::pow(10.,std::floor(std::log10(value)));
    if(power==0)return value;
    for(double factor:{1.,2.,5.,10.})if(factor*power>=value)return factor*power;
    return power*10;
}
}
MomentChart::MomentChart(QWidget*parent):QWidget(parent){setObjectName("momentChart");setMinimumSize(420,220);setMouseTracking(true);setAccessibleName("弯矩图 M(s)");}
void MomentChart::setResult(MomentResult result,bool preview){result_=std::move(result);preview_=preview;hover_.reset();update();}
void MomentChart::clear(){result_.reset();hover_.reset();update();}
QRectF MomentChart::plotRect()const{return QRectF(100,55,std::max(100,width()-145),std::max(100,height()-125));}
void MomentChart::paintEvent(QPaintEvent*){
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),Qt::white);
    if(!result_){p.setPen(QColor("#647986"));p.drawText(rect().adjusted(25,25,-25,-25),Qt::AlignCenter|Qt::TextWordWrap,"输入杆段的起终点坐标（可为斜杆），点击“计算并绘图”。\n弯矩使用当前模型中的支座和荷载。");return;}
    const auto&r=*result_;const auto area=plotRect();const double range=rangeFor(r.maxAbs*1.1);
    auto point=[&](double s,double m){return QPointF(area.left()+s/r.shear.length*area.width(),area.center().y()-m/range*area.height()/2);};
    p.setPen(QColor("#176d5e"));auto heading=p.font();heading.setBold(true);p.setFont(heading);p.drawText(QRectF(15,10,width()-30,30),Qt::AlignCenter,preview_?"弯矩图 M(s) · 代入值预览":"弯矩图 M(s)");heading.setBold(false);p.setFont(heading);
    for(int i=-2;i<=2;++i){
        const double moment=range*i/2,y=point(0,moment).y();p.setPen(QPen(i==0?QColor("#80959d"):QColor("#e3eaf0"),i==0?1.3:1));p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));
        p.setPen(QColor("#405766"));p.drawText(QRectF(0,y-12,area.left()-9,24),Qt::AlignRight|Qt::AlignVCenter,f(moment));
    }
    for(int i=0;i<=4;++i){const double s=r.shear.length*i/4,x=point(s,0).x();p.setPen(QColor("#e3eaf0"));p.drawLine(QPointF(x,area.top()),QPointF(x,area.bottom()));p.setPen(QColor("#405766"));p.drawText(QRectF(x-48,area.bottom()+8,96,24),Qt::AlignCenter,f(s));}
    p.setPen(QColor("#405766"));p.drawText(QPointF(12,area.top()-14),"M / kN·m");p.drawText(QRectF(area.left(),area.bottom()+36,area.width(),25),Qt::AlignCenter,"s / m  （沿输入起点 → 终点）");
    for(int i=0;i<r.pieces.size();++i){
        const auto&part=r.pieces[i];const auto a=point(part.s0,part.m0),b=point(part.s1,part.m1);
        const auto control=point((part.s0+part.s1)/2,part.m0+part.slope0*(part.s1-part.s0)/2);
        const QColor color(part.valueAt((part.s0+part.s1)/2)>=0?"#167b67":"#bd5d4e");
        QPainterPath fill;fill.moveTo(point(part.s0,0));fill.lineTo(a);fill.quadTo(control,b);fill.lineTo(point(part.s1,0));fill.closeSubpath();
        auto shade=color;shade.setAlpha(38);p.setPen(Qt::NoPen);p.setBrush(shade);p.drawPath(fill);p.setBrush(Qt::NoBrush);
        QPainterPath curve;curve.moveTo(a);curve.quadTo(control,b);p.setPen(QPen(color,2.5));p.drawPath(curve);
        if(i>0){const auto&before=r.pieces[i-1];p.setPen(QPen(QColor("#526d7a"),2));p.drawLine(point(before.s1,before.m1),a);}
    }
    if(r.maxAbs==0){p.setPen(QColor("#176d5e"));p.drawText(QRectF(area.left(),area.center().y()-35,area.width(),28),Qt::AlignCenter,"M(s) = 0 kN·m");}
    drawDiagramBoundaries(p,area,r.shear.length,r.shear.boundaries,[](double s){return f(s);});
    if(r.stations.size()<=12){
        for(const auto&station:r.stations){
            auto annotate=[&](double value,bool other){const auto at=point(station.s,value);p.setPen(QColor("#354f60"));p.setBrush(Qt::white);p.drawEllipse(at,3,3);p.setBrush(Qt::NoBrush);
                const double dx=station.s>=r.shear.length*.95||other?-78:5;
                p.drawText(QRectF(at.x()+dx,at.y()+(value>=0?-25:4),78,22),Qt::AlignLeft|Qt::AlignVCenter,f(value));};
            annotate(station.after,false);if(station.before!=station.after)annotate(station.before,true);
        }
    }
    if(hover_){
        const double s=*hover_;p.setPen(QPen(QColor("#6c8290"),1,Qt::DashLine));p.drawLine(point(s,-range),point(s,range));p.setPen(QColor("#304b59"));
        p.drawText(QRectF(area.left(),area.top()-28,area.width(),22),Qt::AlignRight,QString("s=%1 m   M−=%2，M+=%3 kN·m").arg(f(s),f(r.valueAt(s,false)),f(r.valueAt(s,true))));
    }
}
void MomentChart::mouseMoveEvent(QMouseEvent*event){
    if(!result_||!plotRect().contains(event->position())){hover_.reset();update();return;}
    double s=(event->position().x()-plotRect().left())/plotRect().width()*result_->shear.length;
    for(const auto&at:result_->stations)if(std::abs(at.s-s)/result_->shear.length*plotRect().width()<4){s=at.s;break;}
    hover_=std::clamp(s,0.,result_->shear.length);update();
}
void MomentChart::leaveEvent(QEvent*){hover_.reset();update();}
