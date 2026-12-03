#include "structuretools.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr double tol=1e-7;
void check(bool yes,const QString&text){if(!yes)throw ModelError(text);}
QString other(const Member&b,const QString&id){return b.a==id?b.b:b.a;}
QString edge(const Model&m,const QString&a,const QString&b){for(const auto&bar:m.members)if((bar.a==a&&bar.b==b)||(bar.a==b&&bar.b==a))return bar.id;return {};}
QStringList matches(const Model&m,const QVector<QPointF>&points){QStringList ids;for(const auto&p:points)for(const auto&n:m.nodes)if(Model::distance(p,n.p)<tol){if(!ids.contains(n.id))ids<<n.id;break;}return ids;}
}
TemplatePlacement StructureTools::snapTemplate(const Model&m,const TemplatePlacement&input,double radius){
    auto best=input;best.snappedNodes=matches(m,input.points());if(radius<=0||m.nodes.isEmpty())return best;
    const auto original=input.points();double bestCost=best.snappedNodes.isEmpty()?1e100:0;
    auto consider=[&](TemplatePlacement p){
        if(p.width<.001||p.height<.001||!std::isfinite(p.width)||!std::isfinite(p.height))return;
        const auto points=p.points();double cost=0;
        for(int i=0;i<points.size();++i){const double d=Model::distance(points[i],original[i]);if(d>radius+tol)return;cost+=d*d;}
        p.snappedNodes=matches(m,points);
        if(p.snappedNodes.size()>best.snappedNodes.size()||(p.snappedNodes.size()==best.snappedNodes.size()&&cost<bestCost)){best=std::move(p);bestCost=cost;}
    };
    QVector<QVector<const Node*>> nearby(original.size());
    for(int i=0;i<original.size();++i)for(const auto&n:m.nodes)if(Model::distance(original[i],n.p)<=radius){nearby[i]<<&n;auto p=input;p.origin+=n.p-original[i];consider(p);}
    // Fit two corresponding corners, rather than merely translating a near fit.
    // This lets two rough mouse drags share an exact edge. Equilateral/square
    // constraints remain exact and take precedence over grid quantization.
    const auto unit=Model::structurePoints(input.type,{},1,1,input.inverted);
    for(int i=0;i<original.size();++i)for(int j=i+1;j<original.size();++j)for(const auto*a:nearby[i])for(const auto*b:nearby[j]){
        if(a==b)continue;
        const auto d=unit[j]-unit[i],target=b->p-a->p;auto p=input;
        if(std::abs(d.x())<tol){if(std::abs(target.x())>tol)continue;}else p.width=target.x()/d.x();
        if(std::abs(d.y())<tol){if(std::abs(target.y())>tol)continue;}else p.height=target.y()/d.y();
        if(input.equilateral||input.type=="square"){
            const double ratio=input.equilateral?std::sqrt(3.)/2:1;
            if(std::abs(d.x())<tol)p.width=p.height/ratio;else p.height=p.width*ratio;
            if(Model::distance(QPointF(d.x()*p.width,d.y()*p.height),target)>tol)continue;
        }
        p.origin=a->p-QPointF(unit[i].x()*p.width,unit[i].y()*p.height);consider(p);
    }
    return best;
}
QPointF StructureTools::snapTranslation(const Model&m,const QSet<QString>&moving,QPointF delta,double radius,QStringList*out){
    QPointF best=delta;QStringList ids;int bestCount=0;double bestDistance=radius+tol;
    for(const auto&source:m.nodes)if(moving.contains(source.id))for(const auto&target:m.nodes)if(!moving.contains(target.id)){
        const auto candidate=target.p-source.p;const double distance=Model::distance(candidate,delta);if(distance>radius)continue;
        QStringList aligned;
        for(const auto&n:m.nodes)if(moving.contains(n.id))for(const auto&t:m.nodes)if(!moving.contains(t.id)&&Model::distance(n.p+candidate,t.p)<tol){aligned<<t.id;break;}
        if(aligned.size()>bestCount||(aligned.size()==bestCount&&distance<bestDistance)){best=candidate;ids=aligned;bestCount=aligned.size();bestDistance=distance;}
    }
    if(out)*out=ids;
    return best;
}
JoinMapping StructureTools::joinCoincident(Model&m,const QSet<QString>&moving){
    Model next=m;JoinMapping mapping;
    for(const auto&n:m.nodes)if(moving.contains(n.id))for(const auto&t:m.nodes)if(!moving.contains(t.id)&&Model::distance(n.p,t.p)<tol){mapping.nodes[n.id]=t.id;break;}
    if(mapping.nodes.isEmpty())return mapping;
    for(auto it=mapping.nodes.cbegin();it!=mapping.nodes.cend();++it){
        const auto&source=m.node(it.key());auto&target=next.node(it.value());
        check(source.support.isEmpty()||target.support.isEmpty()||(source.support==target.support&&(source.support!="fixed"||source.supportDirection==target.supportDirection)),"待合并节点的支座约束不一致，请先调整支座。");
        if(target.support.isEmpty()&&!source.support.isEmpty()){target.support=source.support;target.supportDirection=source.supportDirection;}
        check(!(target.hinge&&target.support=="fixed"),"内铰不能与固定端合并，请先调整连接方式。");
    }
    // Prefer the stationary edge as the surviving edge of a shared boundary.
    std::stable_sort(next.members.begin(),next.members.end(),[&](const Member&a,const Member&b){const bool am=moving.contains(a.a)||moving.contains(a.b),bm=moving.contains(b.a)||moving.contains(b.b);return am<bm;});
    QVector<Member> kept;
    for(auto bar:next.members){bar.a=mapping.nodes.value(bar.a,bar.a);bar.b=mapping.nodes.value(bar.b,bar.b);check(bar.a!=bar.b,"吸附会使杆件两端重合，已取消本次移动。");
        const Member*same=nullptr;for(const auto&old:kept)if((old.a==bar.a&&old.b==bar.b)||(old.a==bar.b&&old.b==bar.a)){same=&old;break;}
        if(!same){kept<<bar;continue;}
        mapping.members[bar.id]=same->id;const bool reverse=same->a!=bar.a;
        for(auto&load:next.loads)if(load.memberId==bar.id){load.memberId=same->id;if(reverse){if(load.type=="uniform"){const double start=load.start;load.start=1-load.end;load.end=1-start;}else load.t=1-load.t;if(load.type=="moment")load.splitSide=load.splitSide=="start"?"end":"start";}}
    }
    // Keep surviving members in their original order for stable diagrams/IDs.
    next.members.clear();for(const auto&original:m.members)for(const auto&bar:kept)if(original.id==bar.id){next.members<<bar;break;}
    for(auto&l:next.loads)if(!l.nodeId.isEmpty())l.nodeId=mapping.nodes.value(l.nodeId,l.nodeId);
    next.nodes.erase(std::remove_if(next.nodes.begin(),next.nodes.end(),[&](const Node&n){return mapping.nodes.contains(n.id);}),next.nodes.end());
    for(auto&n:next.nodes)if(n.hinge&&next.degree(n.id)<2)n.hinge=false;
    next.validate();m=std::move(next);return mapping;
}
std::optional<QPointF> StructureTools::rectangleDelta(const Model&m,const QString&id,QPointF delta){
    const auto&bar=m.member(id);const auto a=m.node(bar.a).p,b=m.node(bar.b).p,d=b-a;const bool vertical=std::abs(d.x())<tol,horizontal=std::abs(d.y())<tol;
    if(!vertical&&!horizontal)return {};
    QVector<double> opposite;
    for(const auto&adj:m.members)if(adj.id!=id&&(adj.a==bar.a||adj.b==bar.a)){
        const auto cId=other(adj,bar.a);const auto c=m.node(cId).p;const auto side=c-a;
        if(vertical?(std::abs(side.y())>tol||std::abs(side.x())<.001):(std::abs(side.x())>tol||std::abs(side.y())<.001))continue;
        const auto expected=c+d;
        for(const auto&n:m.nodes)if(n.id!=bar.a&&n.id!=bar.b&&n.id!=cId&&Model::distance(n.p,expected)<tol&&!edge(m,cId,n.id).isEmpty()&&!edge(m,n.id,bar.b).isEmpty())opposite<< (vertical?c.x():c.y());
    }
    if(opposite.isEmpty())return {};
    const QPointF constrained=vertical?QPointF(delta.x(),0):QPointF(0,delta.y());const double from=vertical?a.x():a.y(),to=from+(vertical?constrained.x():constrained.y());
    for(double side:opposite)check((side-from)*(side-to)>0&&std::abs(side-to)>=.001,"矩形边不能越过对边或使宽高小于 0.001 m，已取消调整。");
    return constrained;
}
