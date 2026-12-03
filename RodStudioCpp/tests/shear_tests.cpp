#include "shear.h"
#include <QCoreApplication>
#include <QSet>
#include <functional>
#include <iostream>
#include <cmath>

namespace {
void require(bool value,const char*message="assertion failed"){if(!value)throw std::runtime_error(message);}
void close(double a,double b){require(std::abs(a-b)<=1e-7+1e-12*std::max(std::abs(a),std::abs(b)),"numeric result differs");}
void rejects(const std::function<void()>&fn,const QString&message){bool rejected=false;try{fn();}catch(const ModelError&e){rejected=QString::fromUtf8(e.what()).contains(message);}require(rejected,"expected solver rejection missing");}
Load point(QString bar,double t,double fy,double fx=0){Load l;l.type="point";l.memberId=bar;l.t=t;l.fx=fx;l.fy=fy;return l;}
Load uniform(QString bar,double qy,double start=0,double end=1,double qx=0){Load l;l.type="uniform";l.memberId=bar;l.start=start;l.end=end;l.qx=qx;l.qy=qy;return l;}
Load couple(QString bar,double t,double mz){Load l;l.type="moment";l.memberId=bar;l.t=t;l.mz=mz;return l;}
Load nodeForce(QString node,double fy,double fx=0){Load l;l.type="point";l.nodeId=node;l.fy=fy;l.fx=fx;return l;}
SupportReaction reaction(const ShearResult&r,const QString&id){for(auto value:r.reactions)if(value.nodeId==id)return value;throw std::runtime_error("reaction missing");}
void equilibria(const Model&m,const ShearResult&r){
    QSet<QString> nodes,memberIds;
    for(const auto&e:r.endActions){
        const auto&bar=m.member(e.memberId);const auto a=m.node(bar.a).p,b=m.node(bar.b).p,d=b-a;
        nodes.insert(bar.a);nodes.insert(bar.b);memberIds.insert(bar.id);
        double fx=e.forceA.x()+e.forceB.x(),fy=e.forceA.y()+e.forceB.y();
        double moment=e.momentA+e.momentB+d.x()*e.forceB.y()-d.y()*e.forceB.x();
        for(const auto&load:m.loads)if(load.memberId==bar.id){const auto f=m.resultant(load);const auto p=m.position(load)-a;fx+=f.fx;fy+=f.fy;moment+=p.x()*f.fy-p.y()*f.fx+f.mz;}
        close(fx,0);close(fy,0);close(moment,0);
        if(m.node(bar.a).hinge)close(e.momentA,0);if(m.node(bar.b).hinge)close(e.momentB,0);
    }
    for(const auto&node:m.nodes)if(nodes.contains(node.id)){
        QPointF force;double moment=0;
        for(const auto&e:r.endActions){const auto&bar=m.member(e.memberId);if(bar.a==node.id){force-=e.forceA;moment-=e.momentA;}if(bar.b==node.id){force-=e.forceB;moment-=e.momentB;}}
        for(const auto&support:r.reactions)if(support.nodeId==node.id){force+=support.force;moment+=support.moment;}
        for(const auto&load:m.loads)if(load.nodeId==node.id){const auto f=m.resultant(load);force+=QPointF(f.fx,f.fy);moment+=f.mz;}
        close(force.x(),0);close(force.y(),0);close(moment,0);
    }
    double fx=0,fy=0,moment=0;
    for(const auto&support:r.reactions){fx+=support.force.x();fy+=support.force.y();moment+=support.position.x()*support.force.y()-support.position.y()*support.force.x()+support.moment;}
    for(const auto&load:m.loads)if(memberIds.contains(load.memberId)||nodes.contains(load.nodeId)){
        const auto f=m.resultant(load);const auto p=m.position(load);fx+=f.fx;fy+=f.fy;moment+=p.x()*f.fy-p.y()*f.fx+f.mz;
    }
    close(fx,0);close(fy,0);close(moment,0);
}
ShearResult calculate(const Model&m,QPointF a={0,0},QPointF b={6,0}){auto r=ShearSolver::calculate(m,a,b);equilibria(m,r);return r;}
Model beam(){return Model::example("beam");}
}
int main(int argc,char**argv){
    QCoreApplication app(argc,argv);QVector<QPair<QString,std::function<void()>>> tests;
    auto test=[&](QString name,std::function<void()>fn){tests.push_back({name,fn});};
    test("packaged shear examples match elementary reference values",[]{
        auto point=calculate(Model::example("shear_point"));close(point.valueAt(1),5);
        auto uniform=calculate(Model::example("shear_uniform"));close(uniform.valueAt(1),4);
        auto vertical=calculate(Model::example("shear_vertical"),{0,0},{0,4});close(vertical.valueAt(1),10);
        auto portal=calculate(Model::example("shear_portal"),{0,4},{6,4});close(portal.valueAt(1),5);
    });
    test("central point force has exact one sided jump",[]{auto m=beam();m.addLoad(point("M1",.5,-10));auto r=calculate(m);close(reaction(r,"N1").force.y(),5);close(reaction(r,"N2").force.y(),5);close(r.valueAt(3,false),5);close(r.valueAt(3,true),-5);close(r.maxAbs,5);});
    test("eccentric point force",[]{auto m=beam();m.addLoad(point("M1",1./3,-12));auto r=calculate(m);close(reaction(r,"N1").force.y(),8);close(reaction(r,"N2").force.y(),4);close(r.valueAt(1),8);close(r.valueAt(5),-4);});
    test("full uniform load is linear with exact zero crossing",[]{auto m=beam();m.addLoad(uniform("M1",-2));auto r=calculate(m);for(double s:{0.,1.,3.,5.,6.})close(r.valueAt(s),6-2*s);close(reaction(r,"N2").force.y(),6);bool zero=false;for(auto s:r.stations)if(s.s==3&&s.after==0)zero=true;require(zero);});
    test("partial uniform load has constant outer intervals",[]{auto m=beam();m.addLoad(uniform("M1",-3,1./6,4./6));auto r=calculate(m);close(r.valueAt(0),5.25);close(r.valueAt(1),5.25);close(r.valueAt(2),2.25);close(r.valueAt(4),-3.75);close(r.valueAt(6),-3.75);});
    test("overlapping uniform loads superpose",[]{auto m=beam();m.addLoad(uniform("M1",-1));m.addLoad(uniform("M1",-2,1./6,5./6));auto r=calculate(m);close(r.valueAt(0),7);close(r.valueAt(1),6);close(r.valueAt(3),0);close(r.valueAt(5),-6);close(r.valueAt(6),-7);});
    test("coincident forces produce one combined jump",[]{auto m=beam();m.addLoad(point("M1",.5,-10));m.addLoad(point("M1",.5,4));auto r=calculate(m);close(r.valueAt(3,false),3);close(r.valueAt(3,true),-3);});
    test("opposite loads cancel without making the structure unstable",[]{auto m=beam();m.addLoad(point("M1",.5,-10));m.addLoad(point("M1",.5,10));auto r=calculate(m);close(r.maxAbs,0);});
    test("node load at support is carried by the reaction",[]{auto m=beam();m.addLoad(nodeForce("N1",-10));auto r=calculate(m);close(reaction(r,"N1").force.y(),10);close(r.maxAbs,0);});
    test("member load at support is included on the correct side",[]{auto m=beam();m.addLoad(point("M1",0,-10));auto r=calculate(m);close(reaction(r,"N1").force.y(),10);close(r.maxAbs,0);});
    test("horizontal cantilever tip node force",[]{auto m=Model::example("cantilever_h");auto r=calculate(m);close(r.valueAt(0),10);close(r.valueAt(6),10);close(reaction(r,"N1").moment,60);});
    test("horizontal cantilever member endpoint force",[]{auto m=Model::example("cantilever_h");m.loads.clear();m.addLoad(point("M1",1,-10));auto r=calculate(m);close(r.valueAt(0),10);close(r.valueAt(6),10);});
    test("vertical cantilever with horizontal tip force",[]{auto m=Model::example("cantilever_v");auto r=calculate(m,{0,0},{0,4});close(r.valueAt(2),10);close(reaction(r,"N1").force.x(),-10);close(reaction(r,"N1").moment,40);});
    test("vertical uniform transverse loading",[]{auto m=Model::example("cantilever_v");m.loads.clear();m.addLoad(uniform("M1",0,0,1,2));auto r=calculate(m,{0,0},{0,4});for(double s:{0.,1.,2.,4.})close(r.valueAt(s),8-2*s);close(reaction(r,"N1").moment,16);});
    test("downward vertical member and reversed query follow local sign",[]{Model m;m.addMember({0,4},{0,0});m.setSupport("N1","fixed");m.addLoad(nodeForce("N2",0,10));auto r=calculate(m,{0,4},{0,0});close(r.valueAt(1),-10);auto reversed=calculate(m,{0,0},{0,4});close(reversed.valueAt(1),-10);});
    test("reversed horizontal query mirrors station limits",[]{auto m=beam();m.addLoad(point("M1",.5,-10));auto r=calculate(m,{6,0},{0,0});close(r.valueAt(1),-5);close(r.valueAt(3,false),-5);close(r.valueAt(3,true),5);close(r.valueAt(5),5);});
    test("rigid intermediate node and nodal point force",[]{auto m=beam();auto n=m.split("M1",{3,0});m.addLoad(nodeForce(n,-10));auto r=calculate(m);close(r.valueAt(3,false),5);close(r.valueAt(3,true),-5);require(r.componentMembers==2);});
    test("oppositely stored collinear members share one diagram",[]{Model m;m.addMember({3,0},{0,0});m.addMember({3,0},{6,0});m.setSupport("N2","pin");m.setSupport("N3","roller");m.addLoad(nodeForce("N1",-10));auto r=calculate(m);close(r.valueAt(1),5);close(r.valueAt(5),-5);});
    test("subsegment query uses the full structure reactions",[]{auto m=beam();m.addLoad(point("M1",.5,-10));auto r=calculate(m,{1,0},{5,0});close(r.length,4);close(r.valueAt(0),5);close(r.valueAt(2,false),5);close(r.valueAt(2,true),-5);close(r.valueAt(4),-5);});
    test("reversed subsegment query",[]{auto m=beam();m.addLoad(point("M1",.5,-10));auto r=calculate(m,{4,0},{1,0});close(r.valueAt(0),-5);close(r.valueAt(1,false),-5);close(r.valueAt(1,true),5);});
    test("couple changes reactions but does not jump shear",[]{auto m=beam();m.addLoad(couple("M1",.5,12));auto r=calculate(m);close(reaction(r,"N1").force.y(),2);close(reaction(r,"N2").force.y(),-2);close(r.valueAt(3,false),2);close(r.valueAt(3,true),2);});
    test("pure cantilever couple has zero shear",[]{auto m=Model::example("cantilever_h");m.loads.clear();m.addLoad(couple("M1",.5,12));auto r=calculate(m);close(r.maxAbs,0);close(reaction(r,"N1").moment,-12);});
    test("free end nodal couple has zero shear",[]{auto m=Model::example("cantilever_h");m.loads.clear();Load l;l.type="moment";l.nodeId="N2";l.mz=12;m.addLoad(l);auto r=calculate(m);close(r.maxAbs,0);close(reaction(r,"N1").moment,-12);});
    test("axial forces do not become shear",[]{auto m=beam();m.addLoad(point("M1",.5,0,5));auto r=calculate(m);close(r.maxAbs,0);close(reaction(r,"N1").force.x(),-5);});
    test("three hinged portal transmits horizontal and vertical reactions",[]{auto m=Model::example("portal");m.addLoad(nodeForce("N3",-10));auto roof=calculate(m,{0,4},{6,4});close(reaction(roof,"N1").force.x(),3.75);close(reaction(roof,"N1").force.y(),5);close(reaction(roof,"N5").force.x(),-3.75);close(roof.valueAt(3,false),5);close(roof.valueAt(3,true),-5);auto column=calculate(m,{0,0},{0,4});close(column.valueAt(2),-3.75);});
    test("three hinged portal under roof uniform loads",[]{auto m=Model::example("portal");m.addLoad(uniform("M2",-2));m.addLoad(uniform("M3",-2));auto r=calculate(m,{0,4},{6,4});close(reaction(r,"N1").force.x(),2.25);close(reaction(r,"N1").force.y(),6);for(double s:{0.,1.,3.,5.,6.})close(r.valueAt(s),6-2*s);});
    test("rigid L frame transfers loads around the corner",[]{Model m;m.addMember({0,0},{0,4});m.addMember({0,4},{6,4});m.setSupport("N1","fixed");m.addLoad(nodeForce("N3",-10));auto roof=calculate(m,{0,4},{6,4});close(roof.valueAt(3),10);close(reaction(roof,"N1").moment,60);auto column=calculate(m,{0,0},{0,4});close(column.maxAbs,0);});
    test("branch force creates a shear jump in a queried straight path",[]{Model m;m.addMember({0,0},{0,4});m.addMember({0,4},{-3,4});m.addMember({0,4},{3,4});m.setSupport("N1","fixed");m.addLoad(nodeForce("N3",-5));m.addLoad(nodeForce("N4",-5));auto r=calculate(m,{-3,4},{3,4});close(r.valueAt(1),-5);close(r.valueAt(3,false),-5);close(r.valueAt(3,true),5);close(r.valueAt(5),5);});
    test("internal hinge releases moments in a determinate propped system",[]{auto m=Model::example("cantilever_h");m.loads.clear();auto hinge=m.split("M1",{3,0});m.toggleHinge(hinge);m.setSupport("N2","roller");m.addLoad(point("M2",.5,-10));auto r=calculate(m);close(reaction(r,"N1").force.y(),5);close(reaction(r,"N2").force.y(),5);close(reaction(r,"N1").moment,15);close(r.valueAt(3),5);close(r.valueAt(4.5,false),5);close(r.valueAt(4.5,true),-5);});
    test("hinge side couple remains an applied member couple",[]{auto m=Model::example("cantilever_h");m.loads.clear();auto hinge=m.split("M1",{3,0});m.toggleHinge(hinge);m.setSupport("N2","roller");m.addLoad(couple("M1",1,10));auto r=calculate(m);close(r.maxAbs,0);close(reaction(r,"N1").moment,-10);});
    test("disconnected unsupported or inclined structures are outside the query",[]{auto m=beam();m.addLoad(point("M1",.5,-10));m.addMember({10,10},{12,13});auto r=calculate(m);require(r.componentMembers==1);close(r.valueAt(1),5);});
    test("inclined query and connected members participate in equilibrium",[]{Model m;m.addMember({0,0},{3,4});m.setSupport("N1","fixed");m.addLoad(nodeForce("N2",-10));auto slope=calculate(m,{0,0},{3,4});close(slope.valueAt(2),6);close(slope.axialAt(2),-8);m.addMember({3,4},{6,4});m.addLoad(nodeForce("N3",-5));auto roof=calculate(m,{3,4},{6,4});require(roof.componentMembers==2);close(roof.valueAt(1),5);close(reaction(roof,"N1").moment,60);});
    test("shallow members retain their actual tangent",[]{Model m;m.addMember({0,0},{.001,1e-7});m.setSupport("N1","fixed");m.addLoad(nodeForce("N2",-1));auto r=calculate(m,{0,0},{.001,1e-7});require(r.tangent.y()>0);close(r.tangent.y()/r.tangent.x(),.0001);});
    test("mechanisms and missing supports are not reported as zero shear",[]{Model m;m.addMember({0,0},{6,0});rejects([&]{calculate(m);},"约束不足");m.setSupport("N1","pin");rejects([&]{calculate(m);},"约束不足");});
    test("existing Y roller does not restrain a vertical beam sideways",[]{Model m;m.addMember({0,0},{0,4});m.setSupport("N1","pin");m.setSupport("N2","roller");rejects([&]{calculate(m,{0,0},{0,4});},"约束不足");});
    test("statically indeterminate fixed fixed beam is rejected",[]{auto m=beam();m.setSupport("N1","fixed");m.setSupport("N2","fixed");rejects([&]{calculate(m);},"超静定");});
    test("gaps noncollinear and identical endpoint queries are rejected",[]{auto m=beam();rejects([&]{calculate(m,{0,0},{7,0});},"连续");rejects([&]{calculate(m,{0,1},{6,1});},"连续");rejects([&]{calculate(m,{0,0},{0,0});},"0.001");});
    test("small and large beam lengths remain well scaled",[]{for(double length:{.001,20000.}){Model m;m.addMember({-length/2,0},{length/2,0});m.setSupport("N1","pin");m.setSupport("N2","roller");m.addLoad(point("M1",.5,-1));auto r=calculate(m,{-length/2,0},{length/2,0});close(r.valueAt(0),.5);close(r.valueAt(length),-.5);}});
    test("non grid load and JSON roundtrip preserve result without mutating model",[]{auto m=beam();m.addLoad(point("M1",2.35/6,-10));const auto before=m.toJson();auto r=calculate(m);require(m.toJson()==before);auto copy=Model::fromJson(before);auto other=calculate(copy);close(r.valueAt(2),10*(6-2.35)/6);close(other.valueAt(3),r.valueAt(3));});
    int failures=0;for(const auto&t:tests){try{t.second();std::cout<<"PASS "<<t.first.toStdString()<<'\n';}catch(const std::exception&e){++failures;std::cerr<<"FAIL "<<t.first.toStdString()<<": "<<e.what()<<'\n';}}
    std::cout<<tests.size()<<" shear tests, "<<failures<<" failures\n";return failures?1:0;
}
