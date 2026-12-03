#include "selectioneditor.h"
#include "structuretools.h"
#include <algorithm>
#include <cmath>

namespace {
void check(bool ok,const QString&message){if(!ok)throw ModelError(message);}
bool contains(const QVector<Selection>&items,const QString&type,const QString&id){return std::any_of(items.cbegin(),items.cend(),[&](const Selection&s){return s.type==type&&s.id==id;});}
bool follows(const Model&m,const Load&l,const QSet<QString>&nodes){if(!l.nodeId.isEmpty())return nodes.contains(l.nodeId);const auto&bar=m.member(l.memberId);return nodes.contains(bar.a)||nodes.contains(bar.b);}
Load relocated(const Model&source,const Load&original,const Model&target,QPointF desired){
    Load next=original;
    if(!original.nodeId.isEmpty())for(const auto&n:target.nodes)if(Model::distance(n.p,desired)<1e-7&&(original.type!="moment"||!n.hinge)){next.nodeId=n.id;next.memberId.clear();return next;}
    const double span=original.type=="uniform"?source.length(original.memberId)*(original.end-original.start):0;
    QString best;double bestT=0;bool originalChosen=false;
    for(const auto&bar:target.members){const auto q=Model::project(desired,target.node(bar.a).p,target.node(bar.b).p);if(q.distance>1e-7)continue;
        const double length=target.length(bar.id),center=q.t*length;if(span>0&&(center<span/2-1e-9||center>length-span/2+1e-9))continue;
        if(best.isEmpty()||(!originalChosen&&bar.id==original.memberId)){best=bar.id;bestT=q.t;originalChosen=bar.id==original.memberId;}
    }
    check(!best.isEmpty(),"所选荷载移动后没有合适的作用杆件。请沿杆移动荷载，或同时选择其所属杆件。");
    next.nodeId.clear();next.memberId=best;
    if(original.type=="uniform"){const double length=target.length(best);next.start=std::max(0.,bestT-span/(2*length));next.end=std::min(1.,bestT+span/(2*length));}
    else{next.t=bestT;next.splitSide=bestT>=.5?"end":"start";}
    return next;
}
}
QVector<Selection> SelectionEditor::normalize(const Model&m,const QVector<Selection>&items){
    QVector<Selection> out;
    for(const auto&s:items){if(s.empty())continue;
        if(s.isNode()){const auto&n=m.node(s.id);check(s.type!="hinge"||n.hinge,"所选内铰已经不存在。");check(s.type!="support"||!n.support.isEmpty(),"所选支座已经不存在。");}
        else if(s.type=="member")m.member(s.id);else if(s.type=="load")m.load(s.id);else throw ModelError("无效的选择类型。");
        if(!contains(out,s.type,s.id))out<<s;
    }
    return out;
}
QSet<QString> SelectionEditor::affectedNodes(const Model&m,const QVector<Selection>&items){
    QSet<QString> nodes;for(const auto&s:items){if(s.isNode())nodes<<s.id;else if(s.type=="member"){const auto&bar=m.member(s.id);nodes<<bar.a<<bar.b;}}return nodes;
}
QRectF SelectionEditor::bounds(const Model&m,const QVector<Selection>&items){
    const auto nodes=affectedNodes(m,items);QRectF rect;bool first=true;auto point=[&](QPointF p){if(first){rect=QRectF(p,p);first=false;}else rect=QRectF(QPointF(std::min(rect.left(),p.x()),std::min(rect.top(),p.y())),QPointF(std::max(rect.right(),p.x()),std::max(rect.bottom(),p.y())));};
    for(const auto&n:m.nodes)if(nodes.contains(n.id))point(n.p);
    for(const auto&s:items)if(s.type=="load")point(m.position(m.load(s.id)));
    return rect;
}
QVector<Selection> SelectionEditor::translate(Model&m,const QVector<Selection>&items,QPointF delta,bool joinCoincident){
    const auto selected=normalize(m,items);check(!selected.isEmpty(),"请先选择要平移的对象。");check(std::isfinite(delta.x())&&std::isfinite(delta.y()),"平移距离须为有限数值。");
    const auto nodes=affectedNodes(m,selected);Model next=m;
    for(auto&n:next.nodes)if(nodes.contains(n.id))n.p+=delta;
    for(const auto&s:selected)if(s.type=="load"){const auto&load=m.load(s.id);if(!follows(m,load,nodes)){const auto changed=relocated(m,load,next,m.position(load)+delta);for(auto&l:next.loads)if(l.id==s.id)l=changed;}}
    const auto mapping=joinCoincident?StructureTools::joinCoincident(next,nodes):JoinMapping{};
    QVector<Selection> result=selected;
    for(auto&s:result){
        if(s.type=="member")s.id=mapping.members.value(s.id,s.id);
        else if(s.isNode()){s.id=mapping.nodes.value(s.id,s.id);const auto&n=next.node(s.id);if((s.type=="hinge"&&!n.hinge)||(s.type=="support"&&n.support.isEmpty()))s.type="node";}
    }
    result=normalize(next,result);next.validate();m=std::move(next);return result;
}
QPair<Model,QVector<Selection>> SelectionEditor::snapshot(const Model&source,const QVector<Selection>&items){
    const auto selected=normalize(source,items);QSet<QString> chosenBars,geometryNodes,contextBars;
    for(const auto&s:selected)if(s.type=="member"){chosenBars<<s.id;const auto&b=source.member(s.id);geometryNodes<<b.a<<b.b;}
    contextBars=chosenBars;
    for(const auto&s:selected){
        if(s.isNode())check(geometryNodes.contains(s.id),"复制节点、内铰或支座时，请同时选择相连杆件。");
        if(s.type=="load"){const auto&l=source.load(s.id);if(!l.memberId.isEmpty())contextBars<<l.memberId;else for(const auto&b:source.members)if(b.a==l.nodeId||b.b==l.nodeId){contextBars<<b.id;break;}}
    }
    Model model;model.name="复制的结构";model.lengthParameter=source.lengthParameter;model.numericCoordinates=source.numericCoordinates;model.lengthReference=source.lengthReference;QSet<QString> nodeIds;
    for(const auto&b:source.members)if(contextBars.contains(b.id)){model.members<<b;nodeIds<<b.a<<b.b;}
    for(const auto&n:source.nodes)if(nodeIds.contains(n.id)){auto copy=n;copy.hinge=n.hinge&&model.degree(n.id)>=2;model.nodes<<copy;}
    for(const auto&l:source.loads)if(chosenBars.contains(l.memberId)||geometryNodes.contains(l.nodeId)||contains(selected,"load",l.id))model.loads<<l;
    model=Model::fromJson(model.toJson());QVector<Selection> mapped=selected;for(auto&s:mapped)if(s.type=="hinge"&&!model.node(s.id).hinge)s.type="node";return {model,normalize(model,mapped)};
}
QVector<Selection> SelectionEditor::duplicate(Model&target,const Model&source,const QVector<Selection>&items,QPointF delta){
    source.validate();const auto selected=normalize(source,items);check(!selected.isEmpty(),"请先选择要复制的杆件或荷载。");
    check(source.lengthParameter==target.lengthParameter&&source.numericCoordinates==target.numericCoordinates&&source.lengthReference==target.lengthReference,"粘贴目标须使用与复制源相同的坐标模式、长度参数和参考值。");
    check(std::isfinite(delta.x())&&std::isfinite(delta.y()),"复制位移须为有限数值。");
    QSet<QString> members,nodes;for(const auto&s:selected)if(s.type=="member"){members<<s.id;const auto&b=source.member(s.id);nodes<<b.a<<b.b;}
    for(const auto&s:selected)if(s.isNode())check(nodes.contains(s.id),"复制节点、内铰或支座时，请同时选择至少一根相连杆件。");
    Model next=target;QMap<QString,QString> nodeIds,memberIds,loadIds;
    for(const auto&n:source.nodes)if(nodes.contains(n.id)){
        const auto p=n.p+delta;for(const auto&old:target.nodes)check(Model::distance(old.p,p)>=.001,"复制后的节点与现有节点重合，请调整复制位移。");
        for(const auto&bar:target.members)check(Model::project(p,target.node(bar.a).p,target.node(bar.b).p).distance>=.001,"复制后的节点落在现有杆件上，请调整复制位移。");
        nodeIds[n.id]=next.addNode(p);
    }
    for(const auto&bar:source.members)if(members.contains(bar.id))memberIds[bar.id]=next.addMember(next.node(nodeIds[bar.a]).p,next.node(nodeIds[bar.b]).p);
    for(const auto&n:source.nodes)if(nodes.contains(n.id)){auto&copy=next.node(nodeIds[n.id]);copy.support=n.support;copy.supportDirection=n.supportDirection;copy.hinge=n.hinge&&next.degree(copy.id)>=2;}
    for(const auto&l:source.loads){
        const bool attached=members.contains(l.memberId)||nodes.contains(l.nodeId);if(!attached&&!contains(selected,"load",l.id))continue;
        Load copy=l;
        if(attached){if(!l.nodeId.isEmpty())copy.nodeId=nodeIds[l.nodeId];else copy.memberId=memberIds[l.memberId];}
        else copy=relocated(source,l,next,source.position(l)+delta);
        copy.id.clear();loadIds[l.id]=next.addLoad(copy);
    }
    next.validate();QVector<Selection> out;
    for(const auto&bar:source.members)if(memberIds.contains(bar.id))out<<Selection{"member",memberIds[bar.id]};
    for(const auto&s:selected){if(s.isNode()){const auto id=nodeIds[s.id];out<<Selection{s.type=="hinge"&&!next.node(id).hinge?"node":s.type,id};}else if(s.type=="load"&&loadIds.contains(s.id))out<<Selection{"load",loadIds[s.id]};}
    target=std::move(next);return normalize(target,out);
}
void SelectionEditor::remove(Model&m,const QVector<Selection>&items){
    const auto selected=normalize(m,items);Model next=m;
    for(const auto&s:selected)if(!s.isNode()||s.type=="node")next.remove(s);
    for(const auto&s:selected)if(s.type=="hinge"||s.type=="support")for(auto&n:next.nodes)if(n.id==s.id){if(s.type=="hinge")n.hinge=false;else n.support.clear();}
    next.validate();m=std::move(next);
}
