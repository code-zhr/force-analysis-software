#include "structuretools.h"
#include "selectioneditor.h"
#include "freebody.h"
#include <QCoreApplication>
#include <functional>
#include <iostream>
#include <cmath>

namespace {
void require(bool yes,const char*message="assertion failed"){if(!yes)throw std::runtime_error(message);}
void close(double a,double b){require(std::abs(a-b)<1e-8*std::max({1.,std::abs(a),std::abs(b)}),"geometry differs");}
template<class F>void rejected(F fn){try{fn();}catch(const ModelError&){return;}throw std::runtime_error("expected geometry rejection");}
const double h=2*std::sqrt(3.);
QVector<Selection> selection(const QVector<QString>&ids){QVector<Selection> result;for(const auto&id:ids)result<<Selection{"member",id};return result;}
Model triangle(){Model m;m.addStructure("triangle",{},4,h,true,true);return m;}
void balanced(const Model&m){for(const auto&b:FreeBodySolver::calculate(m))require(b.solved&&b.equilibrium,"member balance failed");for(const auto&n:JointFreeBodySolver::calculate(m))require(n.solved&&n.equilibrium,"joint balance failed");}
Load point(QString id,double t){Load p;p.type="point";p.memberId=id;p.t=t;p.fy=-3;return p;}
}
int main(int argc,char**argv){
    QCoreApplication app(argc,argv);QVector<QPair<QString,std::function<void()>>> tests;auto test=[&](QString name,std::function<void()>fn){tests.push_back({name,fn});};
    test("upright and inverted equilateral templates retain three exact equal sides",[]{
        for(bool inverted:{false,true}){Model m;m.addStructure("triangle",{1,2},4,h,true,false,inverted);for(const auto&bar:m.members)close(m.length(bar.id),4);close(m.node("N1").p.y(),inverted?2+h:2);close(m.node("N3").p.y(),inverted?2:2+h);m.validate();}
    });
    test("rectangle dimensions are independent and legacy square remains square",[]{
        Model m;m.addStructure("rectangle",{},6,2,false,false);close(m.length("M1"),6);close(m.length("M2"),2);close(m.length("M3"),6);close(m.length("M4"),2);
        Model square;square.addStructure("square",{},4,99,false,false);for(const auto&bar:square.members)close(square.length(bar.id),4);
    });
    test("opposite triangles share two nodes and one edge to form a four-node parallelogram",[]{
        auto m=triangle();const auto original=m;const auto ids=m.addStructure("triangle",{2,0},4,h,true,true,true,true);
        require(m.nodes.size()==4&&m.members.size()==5&&ids.size()==3&&ids[2]=="M2");require(m.degree("N2")==3&&m.degree("N3")==3);require(m.node("N4").support.isEmpty());
        for(const auto&n:original.nodes){require(m.node(n.id).support==n.support&&m.node(n.id).hinge==n.hinge);close(Model::distance(m.node(n.id).p,n.p),0);}
        auto p=point({},0);p.nodeId="N4";m.addLoad(p);balanced(m);require(m.toJson()["version"].toInt()==7);require(Model::fromJson(m.toJson()).toJson()==m.toJson());
    });
    test("shared boundary loads keep their IDs positions and intensity",[]{
        auto m=triangle();const auto id=m.addLoad(point("M2",.37));const auto old=m.load(id);const auto pos=m.position(old);m.addStructure("triangle",{2,0},4,h,true,true,true,true);
        require(m.loads.size()==1&&m.load(id).memberId=="M2");close(Model::distance(m.position(m.load(id)),pos),0);close(m.load(id).fy,-3);
    });
    test("a completely coincident template reuses the whole structure",[]{
        auto m=triangle();const auto saved=m.toJson();const auto ids=m.addStructure("triangle",{},4,h,true,true,false,true);require(ids==QVector<QString>({"M1","M2","M3"})&&m.toJson()==saved);
    });
    test("joining preserves a fixed existing joint instead of turning it into a hinge",[]{
        Model m;m.addMember({0,0},{0,-3});m.setSupport("N1","fixed");m.addStructure("triangle",{},4,h,true,true,false,true);
        require(m.node("N1").support=="fixed"&&!m.node("N1").hinge);require(m.nodes.size()==4&&m.node("N3").support.isEmpty());m.validate();
    });
    test("strict insertion and partial overlapping edges remain atomic failures",[]{
        auto m=triangle();const auto saved=m.toJson();rejected([&]{m.addStructure("triangle",{2,0},4,h,true,true,true,false);});require(m.toJson()==saved);
        rejected([&]{m.addStructure("triangle",{1,0},4,h,true,true,false,true);});require(m.toJson()==saved);
    });
    test("corner on an existing member requires an explicit node before connection",[]{
        Model m;m.addMember({0,0},{6,0});const auto saved=m.toJson();rejected([&]{m.addStructure("triangle",{3,0},4,h,true,false,false,true);});require(m.toJson()==saved);
    });
    test("two-corner magnetic fit preserves the equilateral constraint",[]{
        const auto m=triangle();TemplatePlacement p{"triangle",{2.07,.03},4.04,4.04*std::sqrt(3.)/2,true,true,{}};
        const auto result=StructureTools::snapTemplate(m,p,.2);require(result.snappedNodes.size()==2);close(result.width,4);close(result.height,h);close(Model::distance(result.origin,{2,0}),0);
    });
    test("one-corner snap translates without changing template dimensions",[]{
        const auto m=triangle();TemplatePlacement p{"rectangle",{-.05,-.04},2,1,false,false,{}};const auto r=StructureTools::snapTemplate(m,p,.1);require(r.snappedNodes==QStringList{"N1"});close(r.width,2);close(r.height,1);close(Model::distance(r.origin,{}),0);
    });
    test("out-of-range template and zero radius do not magnetize geometry",[]{
        const auto m=triangle();TemplatePlacement p{"triangle",{10,10},4,h,false,true,{}};const auto r=StructureTools::snapTemplate(m,p,.1);require(r.snappedNodes.isEmpty()&&r.origin==p.origin);p.origin={.05,.05};require(StructureTools::snapTemplate(m,p,0).origin==p.origin);
    });
    test("existing off-grid node coordinates remain authoritative during snapping",[]{
        Model m;m.addMember({.13,.27},{3.13,.27});TemplatePlacement p{"triangle",{.1,.3},3,h,false,false,{}};const auto r=StructureTools::snapTemplate(m,p,.1);require(r.snappedNodes.size()==2);close(r.origin.x(),.13);close(r.origin.y(),.27);close(r.width,3);
    });
    test("moving a whole triangle can join an existing triangle with four final nodes",[]{
        auto m=triangle();const auto ids=m.addStructure("triangle",{12,0},4,h,true,false,true);const auto items=selection(ids);const auto nodes=SelectionEditor::affectedNodes(m,items);
        const auto snap=StructureTools::snapTranslation(m,nodes,{-9.95,.03},.1);close(snap.x(),-10);close(snap.y(),0);const auto chosen=SelectionEditor::translate(m,items,snap,true);
        require(m.nodes.size()==4&&m.members.size()==5&&chosen.size()==3);require(chosen.last().id=="M2");m.validate();
    });
    test("duplicate reversed edge remaps point uniform and couple attachment coordinates",[]{
        auto m=triangle();const auto ids=m.addStructure("triangle",{12,0},4,h,true,false,true);const auto bar=ids.last();for(auto&member:m.members)if(member.id==bar)std::swap(member.a,member.b);const auto p=m.addLoad(point(bar,.2));
        Load q;q.type="uniform";q.memberId=bar;q.start=.1;q.end=.6;q.qy=-2;const auto qId=m.addLoad(q);Load c;c.type="moment";c.memberId=bar;c.t=.3;c.splitSide="end";c.mz=7;const auto cId=m.addLoad(c);
        QMap<QString,QPointF> expected;for(const auto&l:m.loads)expected[l.id]=m.position(l)+QPointF(-10,0);
        SelectionEditor::translate(m,selection(ids),{-10,0},true);require(m.loads.size()==3);for(const auto&l:m.loads){require(l.memberId=="M2");close(Model::distance(m.position(l),expected[l.id]),0);}
        close(m.load(p).t,.8);close(m.load(qId).start,.4);close(m.load(qId).end,.9);close(m.load(cId).t,.7);require(m.load(cId).splitSide=="start");close(m.load(cId).mz,7);
    });
    test("nodal loads follow their merged node once",[]{
        auto m=triangle();const auto ids=m.addStructure("triangle",{12,0},4,h,true,false,true);const auto bar=m.member(ids.first());Load l;l.type="point";l.nodeId=bar.a;l.fx=2;l.fy=-4;const auto id=m.addLoad(l);
        SelectionEditor::translate(m,selection(ids),{-10,0},true);require(m.loads.size()==1&&m.load(id).nodeId=="N3");close(m.load(id).fx,2);
    });
    test("support conflicts cancel the entire join without moving loads or nodes",[]{
        auto m=triangle();const auto ids=m.addStructure("triangle",{12,0},4,h,true,false,true);const auto&bar=m.member(ids.last());m.setSupport(bar.a,"pin");const auto saved=m.toJson();
        rejected([&]{SelectionEditor::translate(m,selection(ids),{-10,0},true);});require(m.toJson()==saved);
    });
    test("disabling joining preserves the previous overlap rejection",[]{
        auto m=triangle();const auto ids=m.addStructure("triangle",{12,0},4,h,true,false,true);const auto saved=m.toJson();rejected([&]{SelectionEditor::translate(m,selection(ids),{-10,0},false);});require(m.toJson()==saved);
    });
    test("a rectangle boundary moves only along its normal",[]{
        Model m;m.addStructure("rectangle",{},4,3,false,false);const auto vertical=StructureTools::rectangleDelta(m,"M2",{2,.8}),horizontal=StructureTools::rectangleDelta(m,"M3",{.9,2});require(vertical&&horizontal);require(*vertical==QPointF(2,0)&&*horizontal==QPointF(0,2));
    });
    test("resizing a rectangle updates adjacent rods and load locations",[]{
        Model m;m.addStructure("square",{},4,4,false,true);const auto load=m.addLoad(point("M1",.25));const auto delta=*StructureTools::rectangleDelta(m,"M2",{2,1});SelectionEditor::translate(m,{{"member","M2"}},delta);
        close(m.length("M1"),6);close(m.length("M2"),4);close(m.length("M3"),6);close(m.length("M4"),4);close(m.position(m.load(load)).x(),1.5);require(m.node("N2").support=="roller");
    });
    test("rectangle collapse inversion and crossing of a shared opposite edge are rejected",[]{
        Model m;m.addStructure("rectangle",{},4,3,false,false);const auto saved=m.toJson();rejected([&]{StructureTools::rectangleDelta(m,"M2",{-4,0});});rejected([&]{StructureTools::rectangleDelta(m,"M2",{-5,0});});require(m.toJson()==saved);
        m.addStructure("rectangle",{4,0},2,3,false,false,false,true);rejected([&]{StructureTools::rectangleDelta(m,"M2",{3,0});});
    });
    test("an ordinary member or skew quadrilateral has no rectangle constraint",[]{
        Model m;m.addMember({0,0},{4,0});require(!StructureTools::rectangleDelta(m,"M1",{1,1}));m.addMember({4,0},{5,3});m.addMember({5,3},{1,3});m.addMember({1,3},{0,0});require(!StructureTools::rectangleDelta(m,"M1",{1,1}));
    });
    test("joined symbolic geometry retains its parameter and serialization",[]{
        auto m=triangle();m.setLengthParameter("a");m.addStructure("triangle",{2,0},4,h,true,true,true,true);require(m.distanceText(m.length("M1"))=="4*a");const auto saved=m.toJson();require(saved["version"].toInt()==7&&Model::fromJson(saved).toJson()==saved);balanced(m);
    });
    int failures=0;for(const auto&t:tests){try{t.second();std::cout<<"PASS "<<t.first.toStdString()<<'\n';}catch(const std::exception&e){++failures;std::cerr<<"FAIL "<<t.first.toStdString()<<": "<<e.what()<<'\n';}}
    std::cout<<tests.size()<<" structure geometry tests, "<<failures<<" failures\n";return failures?1:0;
}
