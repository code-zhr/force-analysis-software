#include "canvas.h"
#include "dimensions.h"
#include "displayformat.h"
#include "selectioneditor.h"
#include "labellayout.h"
#include <QPainter>
#include <QPainterPathStroker>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QTimer>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QApplication>
#include <cmath>
#include <algorithm>

namespace {
constexpr double pi=3.14159265358979323846;
void arrow(QPainter& p,QPointF a,QPointF b,QColor color,double width=2) {
    p.setPen(QPen(color,width));p.drawLine(a,b);auto d=b-a;double l=std::hypot(d.x(),d.y());if(l<1e-9)return;d/=l;QPointF n(-d.y(),d.x());
    p.drawLine(b,b-d*9+n*4);p.drawLine(b,b-d*9-n*4);
}
}
Canvas::Canvas(Model* model,QWidget*parent):QWidget(parent),model_(model) {
    setObjectName("modelCanvas");setAcceptDrops(true);
    setMinimumSize(360,360);setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("二维模型画布");QTimer::singleShot(0,this,[this]{if(!fitted_)fit();});
    qApp->installEventFilter(this);
}
QPointF Canvas::toScreen(QPointF p)const{return {(p.x()-camera_.x())*scale_+width()/2.,height()/2.-(p.y()-camera_.y())*scale_};}
QPointF Canvas::toWorld(QPointF p)const{return {(p.x()-width()/2.)/scale_+camera_.x(),(height()/2.-p.y())/scale_+camera_.y()};}
QPointF Canvas::nodePoint(const QString&id)const {
    if(groupDrag_&&groupNodes_.contains(id))return model_->node(id).p+groupDelta_;
    if(dragging_){
        if((pressed_.type=="node"||pressed_.type=="hinge")&&pressed_.id==id)return preview_;
        if(pressed_.type=="member"){
            const auto& bar=model_->member(pressed_.id);
            if(id==bar.a||id==bar.b)return model_->node(id).p+preview_;
        }
    }
    return model_->node(id).p;
}
QPointF Canvas::loadPoint(const Load&source)const{if(groupDrag_&&independentLoads_.contains(source.id))return model_->position(source)+groupDelta_;const auto&l=loadPreview_&&loadPreview_->id==source.id?*loadPreview_:source;if(!l.nodeId.isEmpty())return nodePoint(l.nodeId);auto m=model_->member(l.memberId);double t=l.type=="uniform"?(l.start+l.end)/2:l.t;return nodePoint(m.a)+(nodePoint(m.b)-nodePoint(m.a))*t;}
void Canvas::setTool(const QString&v){memberArmed_=memberDrag_=false;templateStart_.reset();dropTemplate_.clear();templateInverted_=false;templateModifiers_=Qt::NoModifier;rectangleDrag_=false;geometryDropError_.clear();snappedNodeIds_.clear();loadPreview_.reset();loadDestination_.clear();tool=v;start_.reset();dragging_=false;groupDrag_=false;marquee_=false;groupDelta_={};pan_=false;space_=false;moved_=false;setCursor(tool=="pan"?Qt::OpenHandCursor:tool=="select"?Qt::ArrowCursor:Qt::CrossCursor);update();}
QVector<Selection> Canvas::selectedItems()const{return selections.size()>1?selections:selection.empty()?QVector<Selection>{}:QVector<Selection>{selection};}
void Canvas::choose(const QVector<Selection>&items){selections=items;selection=items.isEmpty()?Selection{}:items.last();if(items.size()>1&&onSelectMany)onSelectMany(items);else if(onSelect)onSelect(selection);update();}
bool Canvas::isSelected(const QString&type,const QString&id)const{
    for(const auto&s:selectedItems()){if(s.type==type&&s.id==id)return true;if(type=="node"&&s.isNode()&&s.id==id)return true;
        if(type=="node"&&selectedItems().size()>1&&s.type=="member"){const auto&bar=model_->member(s.id);if(bar.a==id||bar.b==id)return true;}}
    return false;
}
QVector<Selection> Canvas::boxSelection(QRectF box,bool includeHiddenLoads)const{
    box=box.normalized();QVector<Selection> out;
    if(selectionTarget!="loads")for(const auto&n:model_->nodes)if(box.contains(toScreen(n.p)))out<<Selection{n.hinge?"hinge":!n.support.isEmpty()?"support":"node",n.id};
    if(selectionTarget!="loads"&&selectionTarget!="joints")for(const auto&bar:model_->members)if(box.contains(toScreen(model_->node(bar.a).p))&&box.contains(toScreen(model_->node(bar.b).p)))out<<Selection{"member",bar.id};
    if(selectionTarget!="geometry"&&selectionTarget!="joints")for(const auto&l:model_->loads){if(!includeHiddenLoads&&!display.loadVisible(l.type))continue;bool inside=box.contains(toScreen(model_->position(l)));if(l.type=="uniform")inside=box.contains(toScreen(model_->pointAt(l.memberId,l.start)))&&box.contains(toScreen(model_->pointAt(l.memberId,l.end)));if(inside)out<<Selection{"load",l.id};}
    return out;
}
void Canvas::selectAll(){const auto previous=selectionTarget;selectionTarget="auto";QRectF all(-1e12,-1e12,2e12,2e12);const auto items=boxSelection(all,true);selectionTarget=previous;choose(items);}
void Canvas::fit(){
    fitted_=true;start_.reset();if(model_->nodes.isEmpty()){camera_={3,2};scale_=std::min(75.,width()/9.);update();return;}
    double x0=1e10,x1=-1e10,y0=1e10,y1=-1e10;
    for(const auto&n:model_->nodes){x0=std::min(x0,n.p.x());x1=std::max(x1,n.p.x());y0=std::min(y0,n.p.y());y1=std::max(y1,n.p.y());}
    camera_={(x0+x1)/2,(y0+y1)/2-.25};scale_=std::max(.005,std::min({95.,std::max(100.,width()-200.)/std::max(2.,x1-x0),std::max(100.,height()-210.)/std::max(2.,y1-y0)}));update();
}
void Canvas::zoom(double factor){scale_=std::clamp(scale_*factor,.005,450.);update();}
QVector<Hit> Canvas::hits(QPointF pixel,bool includeLoads)const{
    QVector<Hit> result;
    if(includeLoads&&selectionTarget=="auto")for(const auto&n:model_->nodes){const double d=Model::distance(pixel,toScreen(n.p));if(n.hinge&&d>=6&&d<14)result.push_back({"hinge",n.id,n.p,0});}
    if(includeLoads&&selectionTarget!="geometry"&&selectionTarget!="joints")for(auto i=model_->loads.crbegin();i!=model_->loads.crend();++i)
        if(loadHits_.value(i->id).contains(pixel))result.push_back({"load",i->id,model_->position(*i),0});
    if(includeLoads&&selectionTarget=="loads")return result;
    if(includeLoads)for(const auto&n:model_->nodes){
        if(n.hinge&&Model::distance(pixel,toScreen(n.p))<14){bool exists=false;for(const auto&h:result)if(h.type=="hinge"&&h.id==n.id)exists=true;if(!exists)result.push_back({"hinge",n.id,n.p,0});}
        if(!n.support.isEmpty()&&supportHits_.value(n.id).contains(pixel)&&(selectionTarget=="joints"||Model::distance(pixel,toScreen(n.p))>=13))result.push_back({"support",n.id,n.p,0});
    }
    for(const auto&n:model_->nodes)if(Model::distance(pixel,toScreen(n.p))<13)result.push_back({"node",n.id,n.p,0});
    if(includeLoads&&selectionTarget=="joints")return result;
    QVector<QPair<double,Hit>> bars;
    for(const auto&m:model_->members){const auto q=Model::project(pixel,toScreen(model_->node(m.a).p),toScreen(model_->node(m.b).p));
        if(q.distance<11)bars.push_back({q.distance,{"member",m.id,model_->pointAt(m.id,q.t),q.t}});
    }
    std::stable_sort(bars.begin(),bars.end(),[](const auto&a,const auto&b){return a.first<b.first;});
    for(const auto&bar:bars)result<<bar.second;
    return result;
}
Hit Canvas::hit(QPointF pixel,bool includeLoads)const{const auto all=hits(pixel,includeLoads);return all.isEmpty()?Hit():all.first();}
double Canvas::gridStep()const{double step=.5/model_->coordinateScale();while(step*scale_<15)step*=2;while(step*scale_>80)step/=2;return step;}
QPointF Canvas::snapped(QPointF p)const{if(!snap)return p;const double step=gridStep();return {std::round(p.x()/step)*step,std::round(p.y()/step)*step};}
QPointF Canvas::drawingPoint(QPointF pixel,Qt::KeyboardModifiers modifiers)const{
    auto raw=toWorld(pixel);int axis=0;
    if(tool=="member"&&start_&&!(modifiers&Qt::AltModifier)){
        const auto d=raw-*start_;const double dx=std::abs(d.x()*scale_),dy=std::abs(d.y()*scale_);const bool forced=modifiers&Qt::ShiftModifier;
        if(forced||(automaticAlignment&&std::min(dx,dy)<=std::max(9.,std::max(dx,dy)*.07))){axis=dx>=dy?1:2;if(axis==1)raw.setY(start_->y());else raw.setX(start_->x());}
    }
    const Node*nearest=nullptr;double distance=13;
    for(const auto&node:model_->nodes){if(axis==1&&std::abs(node.p.y()-start_->y())>1e-7)continue;if(axis==2&&std::abs(node.p.x()-start_->x())>1e-7)continue;const double d=Model::distance(pixel,toScreen(node.p));if(d<distance){distance=d;nearest=&node;}}
    if(nearest)return nearest->p;
    auto point=snapped(raw);if(axis==1)point.setY(start_->y());else if(axis==2)point.setX(start_->x());
    if(!snap&&axis==0){const auto h=hit(pixel,false);if(h.type=="member"){const auto&bar=model_->member(h.id);return Model::project(point,model_->node(bar.a).p,model_->node(bar.b).p).p;}}
    return point;
}
QPointF Canvas::candidate(QPointF pixel,Qt::KeyboardModifiers modifiers)const{return drawingPoint(pixel,modifiers);}
TemplatePlacement Canvas::defaultTemplate(const QString&type,QPointF point)const{
    double width=type=="triangle"?6:4,height=4;
    if(snap){const double step=gridStep(),span=type=="triangle"?2*step:step;width=std::max(span,std::round(width/span)*span);height=std::max(step,std::round(height/step)*step);}
    const bool equilateral=type=="triangle"&&(templateModifiers_&Qt::ShiftModifier);
    if(equilateral)height=width*std::sqrt(3.)/2;else if(type=="square")height=width;
    return snapTemplate({type,snapped(point),width,height,templateInverted_,equilateral,{}});
}
TemplatePlacement Canvas::draggedTemplate(const QString&type,QPointF a,QPointF b)const{
    const auto d=b-a;double width=std::abs(d.x()),height=std::abs(d.y());const double step=snap?gridStep():.001;
    const bool constrained=templateModifiers_&Qt::ShiftModifier,equilateral=type=="triangle"&&constrained;
    const QString shape=type=="square"&&!constrained?"rectangle":type;
    if(shape=="square")width=height=std::max(step,std::max(width,height));
    else if(equilateral){const double span=snap?2*step:.001;width=std::max({span,width,height*2/std::sqrt(3.)});if(snap)width=std::round(width/span)*span;height=width*std::sqrt(3.)/2;}
    else{width=std::max(type=="triangle"&&snap?2*step:.001,width);height=std::max(step,height);if(type=="triangle"&&snap)width=std::max(2*step,std::round(width/(2*step))*2*step);}
    return snapTemplate({shape,a+QPointF(d.x()<0?-width:0,d.y()<0?-height:0),width,height,templateInverted_,equilateral,{}});
}
TemplatePlacement Canvas::snapTemplate(TemplatePlacement placement)const{
    if(nodeSnapping&&!(templateModifiers_&Qt::AltModifier))return StructureTools::snapTemplate(*model_,placement,14/scale_);
    return placement;
}
std::optional<TemplatePlacement> Canvas::templatePreview()const{
    if(!dropTemplate_.isEmpty())return defaultTemplate(dropTemplate_,dropPoint_);
    if(templateStart_){const auto type=tool.mid(9);return moved_?draggedTemplate(type,*templateStart_,templateEnd_):defaultTemplate(type,*templateStart_);}return {};
}
void Canvas::paintEvent(QPaintEvent*){
    pendingLabels_.clear();labelMarks_.clear();labelObstacles_.clear();labelNodes_=SelectionEditor::affectedNodes(*model_,selectedItems());
    dimensionMarks_.clear();
    momentMarks_.clear();
    supportHits_.clear();
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#f8fafc"));
    const double step=gridStep();
    auto origin=toScreen({0,0});double grid=step*scale_;
    p.setPen(QPen(QColor("#e5ebf1"),.8));for(double x=std::fmod(origin.x(),grid);x<width();x+=grid)p.drawLine(QPointF(x,0),QPointF(x,height()));for(double y=std::fmod(origin.y(),grid);y<height();y+=grid)p.drawLine(QPointF(0,y),QPointF(width(),y));
    p.setPen(QPen(QColor("#cddde5"),1,Qt::DashLine));p.drawLine(QPointF(origin.x(),0),QPointF(origin.x(),height()));p.drawLine(QPointF(0,origin.y()),QPointF(width(),origin.y()));
    for(const auto&m:model_->members){auto a=toScreen(nodePoint(m.a)),b=toScreen(nodePoint(m.b));bool sel=isSelected("member",m.id);
        if(sel){p.setPen(QPen(QColor("#badfd2"),12,Qt::SolidLine,Qt::RoundCap));p.drawLine(a,b);}p.setPen(QPen(sel?QColor("#137765"):QColor("#354f60"),4.5,Qt::SolidLine,Qt::RoundCap));p.drawLine(a,b);
        const int slices=std::clamp(int(Model::distance(a,b)/32)+1,1,80);for(int i=0;i<slices;++i)labelObstacles_<<QRectF(a+(b-a)*(double(i)/slices),a+(b-a)*(double(i+1)/slices)).normalized().adjusted(-5,-5,5,5);
        if(labels&&(display.memberIds||display.memberLengths)){QPointF d=b-a;double len=std::hypot(d.x(),d.y());QPointF n(len?d.y()/len:0,len?-d.x()/len:1);if(d.x()<0)n=-n;auto center=(a+b)/2+n*(std::abs(n.x())*70+std::abs(n.y())*23);QRectF box(center.x()-58,center.y()-10,116,21);QString text;if(display.memberIds)text=m.id;if(display.memberLengths)text+=(text.isEmpty()?"":" · ")+model_->distanceText(Model::distance(nodePoint(m.a),nodePoint(m.b)))+" m";queueLabel(m.id,"member",text,box,(a+b)/2,QColor("#8296a3"),p.font(),sel);}}
    loadHits_.clear();
    for(const auto&original:model_->loads){if(!display.loadVisible(original.type))continue;const auto&l=loadPreview_&&loadPreview_->id==original.id?*loadPreview_:original;QColor color=l.type=="moment"?QColor("#7463ad"):l.type=="uniform"?QColor("#a27a30"):QColor("#c46145");QPainterPath shape;bool sel=isSelected("load",l.id);
        auto label=[&](const QString&text,QPointF at){if(!labels||text.isEmpty())return;QRectF box(at.x(),at.y()-13,p.fontMetrics().horizontalAdvance(text)+16,25);queueLabel(l.id,"load",text,box,toScreen(loadPoint(l)),color,p.font(),sel);};
        auto trackedArrow=[&](QPointF a,QPointF b){arrow(p,a,b,color,sel?2.8:2);shape.moveTo(a);shape.lineTo(b);};
        if(l.type=="moment"){
            auto at=toScreen(loadPoint(l));int lane=0;for(const auto&other:model_->loads){if(other.id==l.id)break;if(other.type=="moment"&&Model::distance(toScreen(loadPoint(other)),at)<52)++lane;}
            const QPointF center=at;const double radius=22+lane*9;momentMarks_.push_back({l.id,center,radius});
            QRectF arc(center.x()-radius,center.y()-radius,radius*2,radius*2);QPainterPath path;path.arcMoveTo(arc,0);path.arcTo(arc,0,model_->loadReference(l,"mz")>0?270:-270);p.setPen(QPen(color,sel?2.8:2.2));p.setBrush(Qt::NoBrush);p.drawPath(path);shape.addPath(path);
            double sign=model_->loadReference(l,"mz")>0?1:-1,angle=sign*1.5*pi;QPointF tip=center+QPointF(radius*std::cos(angle),-radius*std::sin(angle));QPointF tangent(-sign*std::sin(angle),-sign*std::cos(angle));trackedArrow(tip-tangent*10,tip);QString text=display.loadIds?l.id:QString();if(display.momentValues)text+=(text.isEmpty()?"":" · ")+model_->loadText(l,"mz")+" kN·m";label(text,center+QPointF(radius+12,-30-lane*27));
        }else{
            double x=model_->loadReference(l,l.type=="uniform"?"qx":"fx"),y=model_->loadReference(l,l.type=="uniform"?"qy":"fy");double norm=std::hypot(x,y);if(norm==0)continue;QPointF u(x/norm,-y/norm);
            QString text=display.loadIds?l.id:QString();if(display.loadValueVisible(l.type))text+=(text.isEmpty()?"":" · ")+QString("(")+model_->loadText(l,l.type=="uniform"?"qx":"fx")+", "+model_->loadText(l,l.type=="uniform"?"qy":"fy")+") "+(l.type=="uniform"?"kN/m":"kN");
            if(l.type=="point"){auto at=toScreen(loadPoint(l));int layers=0;for(const auto&q:model_->loads)if(q.type=="uniform"&&display.uniformLoads&&q.memberId==l.memberId)++layers;auto tail=at-u*(70+layers*30);trackedArrow(tail,at-u*8);label(text,tail+QPointF(10,-7));}
            else {auto m=model_->member(l.memberId);auto a=toScreen(nodePoint(m.a)+(nodePoint(m.b)-nodePoint(m.a))*l.start),b=toScreen(nodePoint(m.a)+(nodePoint(m.b)-nodePoint(m.a))*l.end);if(groupDrag_&&independentLoads_.contains(l.id)){const auto shift=toScreen(groupDelta_)-toScreen({0,0});a+=shift;b+=shift;}auto d=b-a;double len=std::hypot(d.x(),d.y());QPointF offset;
                if(len<1e-9)continue;
                if(std::abs((d.x()*u.y()-d.y()*u.x())/std::max(len,1.))<.35)offset={-d.y()/len*28,d.x()/len*28};
                int lane=0;for(const auto&q:model_->loads){if(q.id==l.id)break;if(q.type=="uniform"&&q.memberId==l.memberId&&q.end>l.start&&q.start<l.end)++lane;}
                double extent=46+lane*25;auto ta=a+offset-u*extent,tb=b+offset-u*extent;p.setPen(QPen(color,sel?2.8:1.7));p.drawLine(ta,tb);shape.moveTo(ta);shape.lineTo(tb);
                int count=std::clamp(int(std::ceil(len/35))+1,2,16);for(int i=0;i<count;++i){auto at=a+d*(double(i)/(count-1))+offset;trackedArrow(at-u*extent,at-u*7);}if(!offset.isNull()){p.setPen(QPen(color,1,Qt::DashLine));p.drawLine(a,a+offset);p.drawLine(b,b+offset);}label(text,(ta+tb)/2+QPointF(-50,-20));}}
        if(l.type!="uniform")shape.addEllipse(toScreen(loadPoint(l)),6,6);
        QPainterPathStroker stroke;stroke.setWidth(15);loadHits_[l.id]=shape.united(stroke.createStroke(shape));
        // The open couple arc and its center circle can overlap with odd-even
        // filling. Union the application-point target separately so it stays solid.
        if(l.type!="uniform"){QPainterPath anchor;anchor.addEllipse(toScreen(loadPoint(l)),8,8);loadHits_[l.id]=loadHits_[l.id].united(anchor);}
        labelObstacles_<<loadHits_[l.id].boundingRect();
    }
    for(const auto&n:model_->nodes){auto at=toScreen(nodePoint(n.id));p.setPen(QPen(QColor("#78918f"),1.6));p.setBrush(QColor("#f8fafc"));
        if(!n.support.isEmpty()){
            QPainterPath shape;
            if(n.support=="fixed"){QTransform transform;transform.translate(at.x(),at.y());transform.rotate(n.supportDirection=="left"?90:n.supportDirection=="right"?-90:n.supportDirection=="up"?180:0);shape.addRect(QRectF(-24,10,48,20));supportHits_[n.id]=transform.map(shape);}
            else{shape.addRect(QRectF(at.x()-22,at.y()+5,44,n.support=="roller"?37:35));supportHits_[n.id]=shape;}
            if(isSelected("support",n.id)){p.fillPath(supportHits_[n.id],QColor("#dcefe8"));p.setPen(QPen(QColor("#137765"),2));}
        }
        if(n.support=="pin"||n.support=="roller"){QPolygonF tri;tri<<at+QPointF(0,7)<<at+QPointF(-14,27)<<at+QPointF(14,27);p.drawPolygon(tri);double base=32;if(n.support=="roller"){p.drawEllipse(at+QPointF(-8,32),3,3);p.drawEllipse(at+QPointF(8,32),3,3);base=37;}p.drawLine(at+QPointF(-19,base),at+QPointF(19,base));if(n.support=="pin")for(int i=-16;i<19;i+=7)p.drawLine(at+QPointF(i,32),at+QPointF(i-5,38));}
        if(n.support=="fixed"){
            p.save();p.translate(at);
            double angle=n.supportDirection=="left"?90:n.supportDirection=="right"?-90:n.supportDirection=="up"?180:0;
            p.rotate(angle);
            p.drawLine(QPointF(0,0),QPointF(0,17));p.drawLine(QPointF(-19,17),QPointF(19,17));
            for(int i=-15;i<19;i+=7)p.drawLine(QPointF(i,17),QPointF(i-6,25));
            p.restore();
        }
        if(isSelected("node",n.id)){p.setBrush(QColor("#dcefe8"));p.setPen(QPen(QColor("#52a38d"),1,Qt::DashLine));p.drawEllipse(at,14,14);}
        p.setPen(QPen(QColor("#354f60"),n.hinge?2.3:1));p.setBrush(n.hinge?QColor("#f8fafc"):QColor("#354f60"));p.drawEllipse(at,n.hinge?7:4.5,n.hinge?7:4.5);
        labelObstacles_<<QRectF(at-QPointF(11,11),QSizeF(22,22));if(supportHits_.contains(n.id))labelObstacles_<<supportHits_[n.id].boundingRect();
        if(labels&&(display.nodeIds||(display.hingeText&&n.hinge))){QString text=display.nodeIds?n.id:QString();if(display.hingeText&&n.hinge)text+=(text.isEmpty()?"":" · ")+QString("内铰");queueLabel(n.id,"node",text,QRectF(at+QPointF(12,-30),QSizeF(p.fontMetrics().horizontalAdvance(text)+12,24)),at,QColor("#6e8795"),p.font(),labelNodes_.contains(n.id));}}
    if(dimensions&&labels)drawDimensions(p);
    if(labels)drawLabels(p);
    if(marquee_){p.setPen(QPen(QColor("#17846f"),1.4,Qt::DashLine));p.setBrush(QColor(36,145,121,28));p.drawRect(QRectF(press_,boxEnd_).normalized());p.setBrush(Qt::NoBrush);}
    if(const auto placement=templatePreview()){
        const auto&o=*placement;const auto points=o.points();
        QPolygonF polygon;for(const auto&point:points)polygon<<toScreen(point);p.setPen(QPen(QColor("#16816c"),2.8,Qt::DashLine));p.setBrush(QColor(33,154,119,22));p.drawPolygon(polygon);p.setBrush(Qt::white);for(const auto&point:polygon)p.drawEllipse(point,5,5);p.setBrush(Qt::NoBrush);
        if(o.snappedNodes.isEmpty())for(int i=0;i<2;++i){const auto at=polygon[i];QPolygonF support;support<<at+QPointF(0,7)<<at+QPointF(-11,23)<<at+QPointF(11,23);p.drawPolygon(support);if(i==1){p.drawEllipse(at+QPointF(-6,27),2.5,2.5);p.drawEllipse(at+QPointF(6,27),2.5,2.5);}}
        QString shape=o.type=="triangle"?(o.equilateral?"等边三角形":"三杆三角形"):o.type=="square"?"正方形":"矩形";if(o.type=="triangle"&&o.inverted)shape+="（倒置）";
        p.setPen(QColor("#167765"));p.drawText(QRectF(20,45,width()-40,52),Qt::AlignLeft|Qt::AlignVCenter|Qt::TextWordWrap,shape+QString(" · %1 × %2 m · %3 · Shift 等边 / 正方形，空格切换正倒，Esc 取消").arg(model_->distanceText(o.width),model_->distanceText(o.height),o.snappedNodes.isEmpty()?"松开放置":QString("吸附 %1 个节点，共用边自动合并").arg(o.snappedNodes.size())));
        p.setPen(QPen(QColor("#16a26d"),2.5));for(const auto&id:o.snappedNodes)p.drawEllipse(toScreen(model_->node(id).p),10,10);
    }
    if(tool=="select"){
        p.setPen(QPen(QColor("#17846f"),1.6));p.setBrush(Qt::white);
        for(const auto&bar:model_->members)if(isSelected("member",bar.id)&&StructureTools::rectangleDelta(*model_,bar.id,{})){const auto at=toScreen((nodePoint(bar.a)+nodePoint(bar.b))/2);p.drawRect(QRectF(at-QPointF(4,4),QSizeF(8,8)));}
        p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor("#16a26d"),2.5));for(const auto&id:snappedNodeIds_)p.drawEllipse(toScreen(model_->node(id).p),10,10);
    }
    if(tool=="member"){const auto at=toScreen(hover_);p.setPen(QPen(QColor("#13836d"),1.5));p.setBrush(QColor(240,255,248,220));p.drawEllipse(at,5,5);p.setBrush(Qt::NoBrush);if(start_){QString alignment;if(std::abs(hover_.y()-start_->y())<1e-8)alignment="水平";else if(std::abs(hover_.x()-start_->x())<1e-8)alignment="竖直";if(!alignment.isEmpty())p.drawText(at+QPointF(12,20),alignment+"吸附");}}
    if(start_){auto a=toScreen(*start_),b=toScreen(hover_);p.setPen(QPen(QColor("#15967d"),2,Qt::DashLine));p.drawLine(a,b);p.drawEllipse(a,5,5);p.drawText((a+b)/2+QPointF(10,-10),model_->distanceText(Model::distance(*start_,hover_))+" m");}
    p.setPen(QColor("#8296a3"));p.drawText(QPointF(20,28),model_->name+"  /  "+(model_->symbolicCoordinates()?"符号坐标 · 参数 "+model_->lengthParameter:model_->lengthParameter.isEmpty()?QString("数值坐标 · m"):"数值坐标 · "+model_->lengthParameter+"="+DisplayFormat::number(model_->lengthReference)+" m")+" / kN / kN·m");
    p.drawText(QPointF(20,height()-20),"X 向右 · Y 向上     滚轮缩放 / 空格拖动     当前："+QMap<QString,QString>{{"select","选择 / 移动"},{"member","绘制杆件"},{"template_triangle","三角形模板"},{"template_square","矩形模板"},{"hinge","插入内铰"},{"pin","固定铰支座"},{"roller","活动铰支座"},{"fixed","固定端"},{"point","集中力"},{"uniform","均布载荷"},{"moment","集中力偶"},{"pan","平移画布"}}.value(tool));
    if(!geometryDropError_.isEmpty()){p.setPen(QColor("#ae493e"));p.drawText(QRectF(20,height()-68,width()-40,35),Qt::AlignLeft|Qt::AlignVCenter|Qt::TextWordWrap,geometryDropError_);}
    else if(rectangleDrag_&&dragging_&&moved_){p.setPen(QColor("#167765"));p.drawText(QRectF(20,height()-55,width()-40,26),Qt::AlignLeft|Qt::AlignVCenter,"调整矩形边界：邻边随动，保持直角；松开提交，Esc 取消。");}
    else if(dragging_&&moved_&&pressed_.type=="load"&&!loadDropError_.isEmpty()){p.setPen(QColor("#ae493e"));p.drawText(QRectF(20,height()-65,width()-40,32),Qt::AlignLeft|Qt::AlignVCenter|Qt::TextWordWrap,loadDropError_);}
    else if(!display.pointLoads||!display.uniformLoads||!display.moments){QStringList hidden;if(!display.pointLoads)hidden<<"集中力";if(!display.uniformLoads)hidden<<"均布荷载";if(!display.moments)hidden<<"力偶";p.setPen(QColor("#a16a24"));p.drawText(QRectF(20,height()-53,width()-40,24),Qt::AlignLeft|Qt::AlignVCenter,"已隐藏 "+hidden.join("、")+" 图形；计算仍包含全部荷载。");}
    if(model_->members.isEmpty()){p.drawText(rect(),Qt::AlignCenter,"选择“绘制杆件”，依次点击起点和终点。\n也可以使用“坐标绘杆”。");}
}
void Canvas::drawDimensions(QPainter&p){
    if(!display.segmentLengths&&!display.totalLengths)return;
    Model scene=*model_;for(auto&node:scene.nodes)node.p=nodePoint(node.id);
    if(loadPreview_)for(auto&load:scene.loads)if(load.id==loadPreview_->id)load=*loadPreview_;
    p.save();auto font=p.font();font.setPixelSize(13);p.setFont(font);const QColor ink("#526d7a");
    for(const auto&chain:Dimensions::chains(scene)){
        bool selected=false;for(const auto&s:selectedItems()){
            if(s.type=="member"&&chain.memberIds.contains(s.id))selected=true;
            else if(s.isNode()&&Model::project(scene.node(s.id).p,chain.start,chain.end).distance<1e-7)selected=true;
            else if(s.type=="load"){const auto&l=scene.load(s.id);if(chain.memberIds.contains(l.memberId)||(!l.nodeId.isEmpty()&&Model::project(scene.node(l.nodeId).p,chain.start,chain.end).distance<1e-7))selected=true;}
        }
        if(display.selectedOnly&&!selected)continue;
        const auto start=toScreen(chain.start),end=toScreen(chain.end);auto tangent=end-start;const double span=std::hypot(tangent.x(),tangent.y());if(span<1||chain.length<=0)continue;tangent/=span;
        QPointF normal(-tangent.y(),tangent.x());if(std::abs(tangent.x())<.1&&normal.x()>0)normal=-normal;
        auto point=[&](double s,double offset){return start+(end-start)*(s/chain.length)+normal*offset;};
        auto tick=[&](QPointF at){p.setPen(QPen(ink,1.2));p.drawLine(at-tangent*4-normal*4,at+tangent*4+normal*4);};
        auto text=[&](QString value,QPointF center,bool total){const double width=p.fontMetrics().horizontalAdvance(value)+12;QRectF box(center.x()-width/2,center.y()-12,width,24);const int index=dimensionMarks_.size();dimensionMarks_.push_back({value,box,total});queueLabel(QString::number(index),"dimension",value,box,center,ink,p.font(),selected,index);return box;};
        double outside=0;QVector<QRectF> occupied;
        if(display.segmentLengths){
            p.setPen(QPen(ink,1));p.drawLine(point(0,65),point(chain.length,65));for(double s:chain.cuts){p.setPen(QPen(QColor("#9baeba"),.8));p.drawLine(point(s,10),point(s,72));tick(point(s,65));}
            for(int i=0;i+1<chain.cuts.size();++i){const double a=chain.cuts[i],b=chain.cuts[i+1];const auto value=scene.distanceText(b-a);auto center=point((a+b)/2,51);const double width=p.fontMetrics().horizontalAdvance(value)+12;QRectF box(center.x()-width/2,center.y()-12,width,24);int lane=0;
                while(std::any_of(occupied.cbegin(),occupied.cend(),[&](const QRectF&prior){return prior.adjusted(-4,-2,4,2).intersects(box);})&&lane<12){++lane;center=point((a+b)/2,83+lane*27);box.moveCenter(center);}
                if(lane){if(display.leaders){p.setPen(QPen(QColor("#9baeba"),.8));p.drawLine(point((a+b)/2,65),center);}outside=std::max(outside,18.+lane*27);}occupied<<text(value,center,false);
            }
        }
        if(display.totalLengths&&(chain.cuts.size()>2||!display.segmentLengths)){const double offset=display.segmentLengths?107+outside:65;p.setPen(QPen(ink,1));p.drawLine(point(0,offset),point(chain.length,offset));p.setPen(QPen(QColor("#9baeba"),.8));p.drawLine(point(0,10),point(0,offset+6));p.drawLine(point(chain.length,10),point(chain.length,offset+6));tick(point(0,offset));tick(point(chain.length,offset));text("总长 "+scene.distanceText(chain.length),point(chain.length/2,offset-13),true);}
    }
    p.restore();
}
void Canvas::queueLabel(QString id,QString kind,QString text,QRectF preferred,QPointF anchor,QColor color,const QFont&font,bool selected,int dimension){
    if(display.selectedOnly&&!selected)return;
    if(!rect().adjusted(-100,-100,100,100).contains(anchor.toPoint())&&!preferred.intersects(rect()))return;
    QFontMetrics metrics(font);const double maxWidth=std::max(100.,std::min(440.,width()*.66));const double width=std::min(maxWidth,double(metrics.horizontalAdvance(text)+16));const auto measured=metrics.boundingRect(QRect(0,0,int(width-12),100000),Qt::TextWordWrap|Qt::TextWrapAnywhere,text);const QSizeF size(width,std::max(24,measured.height()+10));const auto center=preferred.center();preferred.setSize(size);preferred.moveCenter(center);pendingLabels_<<PendingLabel{id,kind,text,preferred,anchor,color,font,selected,dimension};
}
void Canvas::drawLabels(QPainter&p){
    p.save();
    LabelLayout layout(QRectF(12,45,std::max(100,width()-24),std::max(100,height()-88)));for(const auto&obstacle:labelObstacles_)layout.addObstacle(obstacle);
    std::stable_sort(pendingLabels_.begin(),pendingLabels_.end(),[](const PendingLabel&a,const PendingLabel&b){auto rank=[](const PendingLabel&r){return r.selected?0:r.kind=="load"?1:r.kind=="node"?2:r.kind=="member"?3:4;};return rank(a)<rank(b);});
    for(const auto&request:pendingLabels_){const auto box=automaticLabels?layout.place(request.preferred):request.preferred;const bool leader=display.leaders&&automaticLabels&&Model::distance(box.center(),request.preferred.center())>12;
        if(leader){const QPointF end(std::clamp(request.anchor.x(),box.left(),box.right()),std::clamp(request.anchor.y(),box.top(),box.bottom()));p.setPen(QPen(QColor("#9cafb4"),.8,Qt::DashLine));p.drawLine(request.anchor,end);}
        p.setFont(request.font);p.setPen(QPen(request.selected?request.color:QColor("#e3e8e8"),request.selected?1.4:.6));p.setBrush(QColor(255,255,253,246));p.drawRoundedRect(box,3,3);p.setBrush(Qt::NoBrush);p.setPen(request.color);p.drawText(box.adjusted(6,3,-6,-3),Qt::AlignCenter|Qt::TextWordWrap|Qt::TextWrapAnywhere,request.text);labelMarks_<<LabelMark{request.id,request.kind,request.text,box,request.anchor,leader};
        if(request.kind=="load"){QPainterPath label;label.addRect(box);loadHits_[request.id]=loadHits_[request.id].united(label);}
        if(request.dimension>=0&&request.dimension<dimensionMarks_.size())dimensionMarks_[request.dimension].bounds=box;
    }
    p.restore();
}
void Canvas::mousePressEvent(QMouseEvent*e){
    if(e->button()!=Qt::LeftButton&&e->button()!=Qt::MiddleButton)return;
    setFocus();loadPreview_.reset();loadDestination_.clear();geometryDropError_.clear();snappedNodeIds_.clear();rectangleDrag_=false;templateModifiers_=e->modifiers();hoverPixel_=press_=boxEnd_=e->position();cameraBefore_=camera_;pickLoads_=tool=="select"&&!(e->modifiers()&Qt::AltModifier);pressed_=hit(press_,pickLoads_);moved_=false;groupDrag_=false;marquee_=false;dragging_=false;groupDelta_={};additive_=e->modifiers()&(Qt::ShiftModifier|Qt::ControlModifier);pan_=tool=="pan"||space_||e->button()==Qt::MiddleButton;
    if(pan_){setCursor(Qt::ClosedHandCursor);return;}
    if(tool=="member"){memberArmed_=true;memberDrag_=false;memberOrigin_=start_?*start_:candidate(press_,e->modifiers());return;}
    if(tool.startsWith("template_")){templateStart_=snapped(toWorld(press_));templateEnd_=*templateStart_;update();return;}
    if(tool!="select")return;
    if(pressed_.id.isEmpty()){marquee_=true;boxBefore_=additive_?selectedItems():QVector<Selection>{};return;}
    if(additive_)return;
    if(pressed_.type=="member"&&!(e->modifiers()&Qt::AltModifier)&&StructureTools::rectangleDelta(*model_,pressed_.id,{})){
        rectangleDrag_=dragging_=true;preview_={};choose({{"member",pressed_.id}});const auto&b=model_->member(pressed_.id);setCursor(std::abs(model_->node(b.a).p.x()-model_->node(b.b).p.x())<1e-7?Qt::SizeHorCursor:Qt::SizeVerCursor);return;
    }
    if(selectedItems().size()>1&&(isSelected(pressed_.type,pressed_.id)||(Selection{pressed_.type,pressed_.id}.isNode()&&isSelected("node",pressed_.id)))){
        groupDrag_=true;groupNodes_=SelectionEditor::affectedNodes(*model_,selectedItems());independentLoads_.clear();
        for(const auto&s:selectedItems())if(s.type=="load"){const auto&l=model_->load(s.id);bool follow=groupNodes_.contains(l.nodeId);if(!l.memberId.isEmpty()){const auto&bar=model_->member(l.memberId);follow=groupNodes_.contains(bar.a)||groupNodes_.contains(bar.b);}if(!follow)independentLoads_<<s.id;}
        return;
    }
    if(pressed_.type=="node"||pressed_.type=="hinge"||pressed_.type=="member"||pressed_.type=="load"){
        dragging_=true;preview_=(pressed_.type=="node"||pressed_.type=="hinge")?pressed_.point:QPointF();choose({{pressed_.type,pressed_.id}});
    }
}
QPointF Canvas::geometryTranslation(QPointF delta,const QSet<QString>&nodes,bool rectangle,bool snapDelta){
    geometryDropError_.clear();snappedNodeIds_.clear();auto base=snapDelta?snapped(delta):delta;
    try{
        if(rectangle){const auto constrained=StructureTools::rectangleDelta(*model_,pressed_.id,base);if(constrained)base=*constrained;}
        if(!nodeSnapping||(templateModifiers_&Qt::AltModifier))return base;
        auto candidate=StructureTools::snapTranslation(*model_,nodes,base,14/scale_,&snappedNodeIds_);
        if(rectangle){
            const auto constrained=StructureTools::rectangleDelta(*model_,pressed_.id,candidate);
            if(constrained&&Model::distance(*constrained,candidate)>1e-7){snappedNodeIds_.clear();return base;}
        }
        return candidate;
    }catch(const ModelError&e){geometryDropError_=QString::fromUtf8(e.what());snappedNodeIds_.clear();return {};}
}
void Canvas::updateDrag(QPointF pixel){
    auto delta=toWorld(pixel)-toWorld(press_);
    if(pressed_.type=="load"){
        loadPreview_.reset();loadDestination_.clear();loadDropError_="请把荷载拖到杆件上；释放在空白处将保留原位置。";
        const auto desired=snapped(pressed_.point+delta);double best=22/scale_;
        for(const auto&bar:model_->members){const auto q=Model::project(desired,model_->node(bar.a).p,model_->node(bar.b).p);
            if(q.distance>best)continue;
            if(!loadDestination_.isEmpty()&&std::abs(q.distance-best)<1e-12&&bar.id!=model_->load(pressed_.id).memberId)continue;
            best=q.distance;loadDestination_=bar.id;loadDestinationT_=q.t;
        }
        if(!loadDestination_.isEmpty())try{loadPreview_=model_->relocatedLoad(pressed_.id,loadDestination_,loadDestinationT_);loadDropError_.clear();}
            catch(const std::exception&e){loadDropError_=QString::fromUtf8(e.what());loadDestination_.clear();}
        return;
    }
    if(pressed_.type=="member"){
        // Snap the displacement, preserving the length of off-grid members.
        const auto&bar=model_->member(pressed_.id);preview_=geometryTranslation(delta,{bar.a,bar.b},rectangleDrag_);
    }else preview_=pressed_.point+geometryTranslation(snapped(pressed_.point+delta)-pressed_.point,{pressed_.id},false,false);
}
void Canvas::mouseMoveEvent(QMouseEvent*e){
    auto pixel=e->position();templateModifiers_=e->modifiers();hoverPixel_=pixel;hover_=candidate(pixel,e->modifiers());
    if(e->buttons()&(Qt::LeftButton|Qt::MiddleButton)){
        if(Model::distance(pixel,press_)>4)moved_=true;
        if(pan_){auto d=pixel-press_;camera_=cameraBefore_+QPointF(-d.x()/scale_,d.y()/scale_);}
        else if(templateStart_)templateEnd_=snapped(toWorld(pixel));
        else if(tool=="member"&&memberArmed_&&moved_){memberDrag_=true;start_=memberOrigin_;hover_=candidate(pixel,e->modifiers());}
        else if(marquee_)boxEnd_=pixel;
        else if(groupDrag_&&moved_)groupDelta_=geometryTranslation(toWorld(pixel)-toWorld(press_),groupNodes_);
        else if(dragging_&&moved_)updateDrag(pixel);
    }
    QString tip;for(auto i=labelMarks_.crbegin();i!=labelMarks_.crend();++i)if(i->bounds.contains(pixel)){tip=i->text;break;}
    if(tool=="select"&&!(e->buttons()&Qt::LeftButton)){
        const auto h=hit(pixel,!(e->modifiers()&Qt::AltModifier));bool resize=false;
        if(h.type=="member"&&!(e->modifiers()&Qt::AltModifier)&&StructureTools::rectangleDelta(*model_,h.id,{})){const auto&bar=model_->member(h.id);resize=true;setCursor(std::abs(model_->node(bar.a).p.x()-model_->node(bar.b).p.x())<1e-7?Qt::SizeHorCursor:Qt::SizeVerCursor);tip="拖动边杆调整矩形宽高；Alt 拖动按原选择整体移动。";}
        if(!resize)setCursor(Qt::ArrowCursor);
    }
    if(toolTip()!=tip)setToolTip(tip);
    if(onMessage){auto w=toWorld(pixel);onMessage("x "+model_->distanceText(w.x())+" · y "+model_->distanceText(w.y())+" m");}update();
}
void Canvas::mouseReleaseEvent(QMouseEvent*e){
    if(pan_){pan_=false;setCursor(tool=="pan"?Qt::OpenHandCursor:Qt::ArrowCursor);return;}
    if(e->button()!=Qt::LeftButton)return;
    if(templateStart_){templateModifiers_=e->modifiers();templateEnd_=snapped(toWorld(e->position()));const auto placement=Model::distance(e->position(),press_)>4?draggedTemplate(tool.mid(9),*templateStart_,templateEnd_):defaultTemplate(tool.mid(9),*templateStart_);templateStart_.reset();if(onTemplate)onTemplate(placement);update();return;}
    if(tool=="member"&&memberDrag_){const auto end=candidate(e->position(),e->modifiers());const auto origin=memberOrigin_;memberDrag_=memberArmed_=false;if(onMember&&onMember(origin,end))start_.reset();update();return;}memberArmed_=false;
    if(marquee_){marquee_=false;auto items=boxBefore_;if(Model::distance(e->position(),press_)>4){for(const auto&s:boxSelection(QRectF(press_,e->position()))){if(std::none_of(items.cbegin(),items.cend(),[&](const Selection&old){return old.type==s.type&&old.id==s.id;}))items<<s;}}choose(items);return;}
    if(groupDrag_){const auto delta=geometryTranslation(toWorld(e->position())-toWorld(press_),groupNodes_);const bool changed=Model::distance(e->position(),press_)>4&&!delta.isNull();groupDrag_=false;groupDelta_={};snappedNodeIds_.clear();if(changed&&onMoveGroup)onMoveGroup(selectedItems(),delta);update();return;}
    if(tool=="select"&&additive_){const auto h=hit(e->position(),pickLoads_);if(!h.id.isEmpty()){auto items=selectedItems();const auto it=std::find_if(items.begin(),items.end(),[&](const Selection&s){return s.type==h.type&&s.id==h.id;});if(it==items.end())items<<Selection{h.type,h.id};else items.erase(it);choose(items);}return;}
    if(dragging_&&Model::distance(e->position(),press_)>4){
        updateDrag(e->position());QString id=pressed_.id;auto p=preview_;auto type=pressed_.type;dragging_=false;snappedNodeIds_.clear();setCursor(Qt::ArrowCursor);
        if(!geometryDropError_.isEmpty()){if(onMessage)onMessage(geometryDropError_);rectangleDrag_=false;update();return;}
        if(type=="load"){
            const auto target=loadDestination_;const double t=loadDestinationT_;bool changed=false;
            if(loadPreview_){const auto&old=model_->load(id);const auto&next=*loadPreview_;changed=old.nodeId!=next.nodeId||old.memberId!=next.memberId||(old.type=="uniform"?(std::abs(old.start-next.start)>1e-10||std::abs(old.end-next.end)>1e-10):(next.nodeId.isEmpty()&&std::abs(old.t-next.t)>1e-10));}
            loadPreview_.reset();loadDestination_.clear();
            if(!target.isEmpty()){if(changed&&onMoveLoad)onMoveLoad(id,target,t);}else if(onMessage)onMessage(loadDropError_);
        }else if(type=="member"){if(!p.isNull()){if(rectangleDrag_&&onResizeEdge)onResizeEdge(id,p);else if(onMoveMember)onMoveMember(id,p);}}
        else if(Model::distance(p,pressed_.point)>1e-10&&onMove)onMove(id,p);
        rectangleDrag_=false;update();return;
    }
    dragging_=false;rectangleDrag_=false;snappedNodeIds_.clear();setCursor(Qt::ArrowCursor);
    if(moved_)return;
    auto h=hit(e->position(),pickLoads_);
    if(tool=="select"){
        QVector<Selection> chosen;
        if(!h.id.isEmpty())chosen.push_back(Selection{h.type,h.id});
        choose(chosen);
        return;
    }
    if(tool=="member"){auto p=candidate(e->position(),e->modifiers());if(!start_){start_=p;hover_=p;}else{if(onMember&&onMember(*start_,p))start_.reset();}update();return;}
    if(onAction)onAction(tool,h);
}
void Canvas::mouseDoubleClickEvent(QMouseEvent*e){
    if(e->button()==Qt::LeftButton&&tool=="select"){
        dragging_=false;groupDrag_=false;marquee_=false;groupDelta_={};loadPreview_.reset();loadDestination_.clear();moved_=true;auto h=hit(e->position(),!(e->modifiers()&Qt::AltModifier));
        if(!h.id.isEmpty()&&onEdit)onEdit({h.type,h.id});
    }
}
void Canvas::wheelEvent(QWheelEvent*e){auto before=toWorld(e->position());scale_=std::clamp(scale_*(e->angleDelta().y()>0?1.12:1/1.12),.005,450.);camera_+=before-toWorld(e->position());e->accept();update();}
void Canvas::keyPressEvent(QKeyEvent*e){
    if(e->key()==Qt::Key_Space){
        if(tool=="template_triangle"){if(!e->isAutoRepeat())templateInverted_=!templateInverted_;space_=false;update();}
        else space_=true;
        e->accept();
    }else if(e->key()==Qt::Key_Escape){
        memberArmed_=memberDrag_=false;templateStart_.reset();dropTemplate_.clear();start_.reset();dragging_=false;groupDrag_=false;marquee_=false;rectangleDrag_=false;groupDelta_={};snappedNodeIds_.clear();geometryDropError_.clear();loadPreview_.reset();loadDestination_.clear();pan_=false;space_=false;moved_=true;setCursor(tool=="select"?Qt::ArrowCursor:Qt::CrossCursor);update();
    }else if(e->key()==Qt::Key_Shift||e->key()==Qt::Key_Alt){
        templateModifiers_=e->modifiers()|(e->key()==Qt::Key_Shift?Qt::ShiftModifier:Qt::AltModifier);hover_=candidate(hoverPixel_,templateModifiers_);update();QWidget::keyPressEvent(e);
    }else QWidget::keyPressEvent(e);
}
void Canvas::keyReleaseEvent(QKeyEvent*e){
    if(e->key()==Qt::Key_Space)space_=false;
    else{
        if(e->key()==Qt::Key_Shift||e->key()==Qt::Key_Alt){templateModifiers_=e->modifiers()&~(e->key()==Qt::Key_Shift?Qt::ShiftModifier:Qt::AltModifier);hover_=candidate(hoverPixel_,templateModifiers_);update();}
        QWidget::keyReleaseEvent(e);
    }
}
bool Canvas::eventFilter(QObject*object,QEvent*event){
    if(!dropTemplate_.isEmpty()&&(event->type()==QEvent::KeyPress||event->type()==QEvent::KeyRelease||event->type()==QEvent::ShortcutOverride)){
        auto*key=static_cast<QKeyEvent*>(event);
        if(dropTemplate_=="triangle"&&key->key()==Qt::Key_Space){
            if(event->type()==QEvent::KeyPress&&!key->isAutoRepeat()){templateInverted_=!templateInverted_;update();}
            key->accept();return true;
        }
        if(event->type()!=QEvent::ShortcutOverride&&(key->key()==Qt::Key_Shift||key->key()==Qt::Key_Alt)){
            const auto modifier=key->key()==Qt::Key_Shift?Qt::ShiftModifier:Qt::AltModifier;
            templateModifiers_=event->type()==QEvent::KeyPress?key->modifiers()|modifier:key->modifiers()&~modifier;update();
        }
    }
    return QWidget::eventFilter(object,event);
}

bool Canvas::focusNextPrevChild(bool next){
    if(tool!="select"||!hasFocus())return QWidget::focusNextPrevChild(next);
    const auto all=hits(hoverPixel_);if(all.isEmpty())return QWidget::focusNextPrevChild(next);
    int index=-1;for(int i=0;i<all.size();++i)if(all[i].type==selection.type&&all[i].id==selection.id){index=i;break;}
    index=(index+(next?1:int(all.size())-1)+all.size())%all.size();const auto&chosen=all[index];choose({{chosen.type,chosen.id}});return true;
}
void Canvas::dragEnterEvent(QDragEnterEvent*event){
    const auto type=QString::fromUtf8(event->mimeData()->data("application/x-rod-studio-template"));if(type!="triangle"&&type!="square"){event->ignore();return;}
    dropTemplate_=type;templateInverted_=false;templateModifiers_=event->modifiers();dropPoint_=snapped(toWorld(event->position()));event->setDropAction(Qt::CopyAction);event->accept();update();
}
void Canvas::dragMoveEvent(QDragMoveEvent*event){if(dropTemplate_.isEmpty()){event->ignore();return;}templateModifiers_=event->modifiers();dropPoint_=snapped(toWorld(event->position()));event->setDropAction(Qt::CopyAction);event->accept();update();}
void Canvas::dragLeaveEvent(QDragLeaveEvent*event){dropTemplate_.clear();event->accept();update();}
void Canvas::dropEvent(QDropEvent*event){
    const auto type=QString::fromUtf8(event->mimeData()->data("application/x-rod-studio-template"));if(type!="triangle"&&type!="square"){event->ignore();return;}templateModifiers_=event->modifiers();const auto placement=defaultTemplate(type,snapped(toWorld(event->position())));dropTemplate_.clear();const bool ok=onTemplate&&onTemplate(placement);if(ok){event->setDropAction(Qt::CopyAction);event->accept();}else event->ignore();update();
}
