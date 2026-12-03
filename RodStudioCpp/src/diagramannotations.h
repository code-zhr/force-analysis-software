#pragma once
#include "shear.h"
#include <QPainter>
#include <functional>
#include <algorithm>

// Keep the real joint visible when multiple members share one diagram axis.
inline void drawDiagramBoundaries(QPainter&p,const QRectF&area,double length,
                                  const QVector<DiagramBoundary>&boundaries,
                                  const std::function<QString(double)>&distanceText){
    p.save();
    QRectF previous;
    for(const auto&boundary:boundaries){
        if(boundary.s<=0||boundary.s>=length)continue;
        const double x=area.left()+boundary.s/length*area.width();
        const QColor color(boundary.hinge?"#7861aa":"#66818d");
        p.setPen(QPen(color,1.2,Qt::DashLine));p.drawLine(QPointF(x,area.top()),QPointF(x,area.bottom()));
        const QString text=boundary.label()+" · s="+distanceText(boundary.s);
        const double w=std::min(area.width(),double(p.fontMetrics().horizontalAdvance(text)+12));
        QRectF box(std::clamp(x-w/2,area.left(),area.right()-w),area.top()+3,w,23);
        if(box.intersects(previous))box.translate(0,25);
        p.fillRect(box,QColor(255,255,255,235));p.setPen(color);p.drawText(box,Qt::AlignCenter,p.fontMetrics().elidedText(text,Qt::ElideRight,int(w)-8));
        previous=box;
    }
    p.restore();
}
