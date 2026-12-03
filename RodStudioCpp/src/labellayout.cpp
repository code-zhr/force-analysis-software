#include "labellayout.h"
#include <QSet>
#include <cmath>
#include <algorithm>
#include <limits>
namespace {constexpr double tile=64;quint64 key(int x,int y){return (quint64(quint32(x))<<32)|quint32(y);}}
LabelLayout::LabelLayout(QRectF available):area_(available.normalized()){}
void LabelLayout::insert(QRectF rect,QVector<QRectF>&items,QHash<quint64,QVector<int>>&grid){
    rect=rect.intersected(area_);if(rect.isEmpty())return;const int index=items.size();items<<rect;
    for(int x=int(std::floor(rect.left()/tile));x<=int(std::floor(rect.right()/tile));++x)for(int y=int(std::floor(rect.top()/tile));y<=int(std::floor(rect.bottom()/tile));++y)grid[key(x,y)]<<index;
}
void LabelLayout::addObstacle(QRectF rect){insert(rect,geometry_,geometryGrid_);}
double LabelLayout::overlap(QRectF rect,const QVector<QRectF>&items,const QHash<quint64,QVector<int>>&grid)const{
    QSet<int> indices;for(int x=int(std::floor(rect.left()/tile));x<=int(std::floor(rect.right()/tile));++x)for(int y=int(std::floor(rect.top()/tile));y<=int(std::floor(rect.bottom()/tile));++y)for(int i:grid.value(key(x,y)))indices<<i;
    double total=0;for(int i:indices){const auto intersection=items[i].intersected(rect);if(!intersection.isEmpty())total+=intersection.width()*intersection.height();}return total;
}
QRectF LabelLayout::place(QRectF preferred){
    preferred.setSize({std::min(preferred.width(),area_.width()),std::min(preferred.height(),area_.height())});QRectF best;double score=std::numeric_limits<double>::infinity();
    auto candidate=[&](QPointF offset){auto rect=preferred.translated(offset);rect.moveLeft(std::clamp(rect.left(),area_.left(),area_.right()-rect.width()));rect.moveTop(std::clamp(rect.top(),area_.top(),area_.bottom()-rect.height()));
        const auto distance=rect.center()-preferred.center();const double cost=overlap(rect.adjusted(-4,-3,4,3),occupied_,occupiedGrid_)*1e6+overlap(rect,geometry_,geometryGrid_)*180+std::hypot(distance.x(),distance.y());if(cost<score){score=cost;best=rect;}};
    candidate({0,0});
    for(int ring=1;ring<=8&&score>0;++ring){const double d=ring*22;for(const auto&offset:QVector<QPointF>{{0,-d},{d,0},{0,d},{-d,0},{d,-d},{d,d},{-d,d},{-d,-d},{d/2,-d},{-d/2,d},{-d,d/2},{d,-d/2}})candidate(offset);if(overlap(best.adjusted(-4,-3,4,3),occupied_,occupiedGrid_)==0&&overlap(best,geometry_,geometryGrid_)==0)break;}
    if(overlap(best.adjusted(-4,-3,4,3),occupied_,occupiedGrid_)>0)for(double y=area_.top();y<=area_.bottom()-preferred.height();y+=30)for(double x=area_.left();x<=area_.right()-preferred.width();x+=38)candidate(QPointF(x,y)-preferred.topLeft());
    insert(best,occupied_,occupiedGrid_);return best;
}
