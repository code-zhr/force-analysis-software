#include "model.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <functional>
#include <iostream>
#include <cmath>

namespace {
void require(bool v){if(!v)throw std::runtime_error("assertion failed");}
void close(double a,double b){require(std::abs(a-b)<1e-8);}
void rejects(const std::function<void()>&fn){bool rejected=false;try{fn();}catch(const std::exception&){rejected=true;}require(rejected);}
Model beam(){return Model::example("beam");}
Load point(QString member,double t,double fy){Load l;l.type="point";l.memberId=member;l.t=t;l.fy=fy;return l;}
Load moment(QString member,double t,double mz,QString side="start"){Load l;l.type="moment";l.memberId=member;l.t=t;l.mz=mz;l.splitSide=side;return l;}
Resultant total(const Model&m){Resultant r;for(const auto&l:m.loads){auto f=m.resultant(l);auto p=m.position(l);r.fx+=f.fx;r.fy+=f.fy;r.mz+=f.mz+p.x()*f.fy-p.y()*f.fx;}return r;}
}
int main(int argc,char**argv){
    QCoreApplication app(argc,argv);
    // The converter is also used to cross-check web JSON fixtures with the C++ parser.
    if(argc==4&&QString(argv[1])=="--roundtrip"){
        try{QFile in(QString::fromLocal8Bit(argv[2]));require(in.open(QIODevice::ReadOnly));QJsonParseError error;auto doc=QJsonDocument::fromJson(in.readAll(),&error);require(error.error==QJsonParseError::NoError&&doc.isObject());auto model=Model::fromJson(doc.object());QFile out(QString::fromLocal8Bit(argv[3]));require(out.open(QIODevice::WriteOnly));out.write(QJsonDocument(model.toJson()).toJson(QJsonDocument::Indented));return 0;}
        catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
    }
    QVector<QPair<QString,std::function<void()>>> tests;
    auto test=[&](QString name,std::function<void()> fn){tests.push_back({name,fn});};
    test("symbolic member length adopts one scale and roundtrips version five",[]{auto m=beam();m.setMemberLength("M1","4a");require(m.lengthParameter=="a"&&m.hasSymbols());close(m.length("M1"),4);require(m.distanceText(m.length("M1"))=="4*a");close(m.distanceValue("2*a"),2);close(m.distanceValue("2"),2);auto o=m.toJson();require(o["version"]==5&&o["lengthParameter"]=="a");require(Model::fromJson(o).toJson()==o);m.addLoad(point("M1",.5,-10));rejects([&]{m.resultant(m.loads.first());});});
    test("invalid geometry expressions do not partly modify the model",[]{auto m=beam();auto old=m.toJson();for(const auto&s:QStringList{"a+b","a^2","a+1","-4*a","0*a","4*s"}){rejects([&]{m.setMemberLength("M1",s);});require(m.toJson()==old);}m.setLengthParameter("a");rejects([&]{m.distanceValue("4*b");});rejects([&]{m.setLengthParameter("a+b");});});
    test("geometry schema cannot be silently interpreted as numeric coordinates",[]{auto m=beam();m.setLengthParameter("a");auto o=m.toJson();o["version"]=4;rejects([&]{Model::fromJson(o);});o=m.toJson();o.remove("lengthParameter");rejects([&]{Model::fromJson(o);});});
    test("horizontal vertical inclined members",[]{auto m=beam();m.addMember({6,0},{6,4});m.addMember({6,4},{9,8});require(m.nodes.size()==4&&m.members.size()==3);close(m.length("M3"),5);m.validate();});
    test("crossing is not a connection",[]{Model m;m.addMember({0,0},{4,4});m.addMember({0,4},{4,0});require(m.nodes.size()==4);m.validate();});
    test("endpoint on member splits and connects",[]{auto m=beam();m.addMember({3,0},{3,3});require(m.nodes.size()==4&&m.members.size()==3);require(m.degree("N3")==3);m.validate();});
    test("hinge split preserves length and supports",[]{auto m=beam();auto n=m.split("M1",{2.35,0});m.toggleHinge(n);require(m.node(n).hinge);close(m.length("M1")+m.length("M2"),6);require(m.node("N1").support=="pin"&&m.node("N2").support=="roller");m.validate();});
    test("pin and hinge are independent",[]{auto m=beam();auto n=m.split("M1",{3,0});m.setSupport(n,"pin");require(!m.node(n).hinge);m.toggleHinge(n);require(m.node(n).support=="pin");m.validate();});
    test("hinge rejects fixed support but accepts an extra branch",[]{auto m=beam();auto n=m.split("M1",{3,0});m.toggleHinge(n);rejects([&]{m.setSupport(n,"fixed");});m.addMember({3,0},{3,2});require(m.node(n).hinge&&m.degree(n)==3);m.validate();});
    test("duplicate zero and overlapping bars rejected",[]{auto m=beam();rejects([&]{m.addMember({0,0},{0,0});});rejects([&]{m.addMember({6,0},{0,0});});rejects([&]{m.addMember({-1,0},{2,0});});});
    test("move updates lengths and rejects coincident nodes",[]{auto m=beam();m.moveNode("N2",{3,4});close(m.length("M1"),5);rejects([&]{m.moveNode("N2",{0,0});});});
    test("arbitrary point force retains non grid location",[]{auto m=beam();auto id=m.addLoad(point("M1",2.35/6,-10));close(m.position(m.load(id)).x(),2.35);require(m.nodes.size()==2);m.validate();});
    test("inclined uniform uses actual length",[]{Model m;m.addMember({0,0},{3,4});Load l;l.type="uniform";l.memberId="M1";l.start=.2;l.end=.8;l.qx=2;l.qy=-3;m.addLoad(l);auto r=m.resultant(m.loads[0]);close(r.fx,6);close(r.fy,-9);});
    test("mixed force loads conserve resultant through split",[]{auto m=Model::example("loaded");auto before=total(m);m.split("M1",{4.5,0});m.split("M1",{2.35,0});auto after=total(m);close(after.fx,before.fx);close(after.fy,before.fy);close(after.mz,before.mz);m.validate();});
    test("point at hinge becomes single node force",[]{auto m=beam();m.addLoad(point("M1",.5,-10));auto n=m.split("M1",{3,0});m.toggleHinge(n);require(m.loads.size()==1&&m.loads[0].nodeId==n);m.validate();});
    test("signed couples have no resultant force",[]{auto m=beam();for(double v:{10.,-8.}){auto id=m.addLoad(moment("M1",.4,v));auto r=m.resultant(m.load(id));close(r.fx,0);close(r.fy,0);close(r.mz,v);}m.validate();});
    test("couple at hinge retains chosen member end",[]{for(QString side:{QString("start"),QString("end")}){auto m=beam();auto id=m.addLoad(moment("M1",2.35/6,-7.25,side));auto n=m.split("M1",{2.35,0});m.toggleHinge(n);auto l=m.load(id);require(l.memberId==(side=="start"?"M1":"M2"));close(l.t,side=="start"?1:0);close(m.position(l).x(),2.35);close(l.mz,-7.25);m.validate();}});
    test("shared hinge couple rejected explicit end accepted",[]{auto m=Model::example();Load l;l.type="moment";l.nodeId="N3";l.mz=6;rejects([&]{m.addLoad(l);});m.addLoad(moment("M2",1,6));m.validate();});
    test("nodal couple prevents ambiguous hinge conversion",[]{auto m=beam();auto n=m.split("M1",{3,0});Load l;l.type="moment";l.nodeId=n;m.addLoad(l);rejects([&]{m.toggleHinge(n);});require(!m.node(n).hinge);});
    test("mixed couples force and patches conserve moment",[]{auto m=Model::example("loaded");m.addLoad(moment("M1",.5,-7,"end"));m.addLoad(moment("M1",.2,4));auto before=total(m);auto n=m.split("M1",{3,0});m.toggleHinge(n);m.split("M1",{1.2,0});auto after=total(m);close(before.fx,after.fx);close(before.fy,after.fy);close(before.mz,after.mz);m.validate();});
    test("delete load leaves geometry and other loads",[]{auto m=Model::example("loaded");auto id=m.addLoad(moment("M1",.3,5));m.remove({"load",id});require(m.nodes.size()==2&&m.members.size()==1&&m.loads.size()==2);m.validate();});
    test("delete member removes loads and orphan nodes",[]{auto m=Model::example("loaded");m.addLoad(moment("M1",.3,5));m.remove({"member","M1"});require(m.nodes.isEmpty()&&m.loads.isEmpty());m.validate();});
    test("delete branch retains surviving node couple",[]{auto m=beam();m.addMember({6,0},{6,4});Load l;l.type="moment";l.nodeId="N2";m.addLoad(l);m.remove({"member","M1"});require(m.loads.size()==1&&m.nodes.size()==2);m.validate();});
    test("zero force zero couple invalid range rejected",[]{auto m=beam();auto l=point("M1",.5,0);rejects([&]{m.addLoad(l);});l=moment("M1",.5,0);rejects([&]{m.addLoad(l);});l=point("M1",1.1,-1);rejects([&]{m.addLoad(l);});l.type="uniform";l.start=.8;l.end=.2;rejects([&]{m.addLoad(l);});require(m.loads.isEmpty());});
    test("web JSON versions 1 2 3 roundtrip",[]{for(int version:{1,2,3}){auto m=version==1?Model::example():Model::example("loaded");auto o=m.toJson();o["version"]=version;if(version==1){o.remove("loads");o.remove("forceUnits");}auto parsed=Model::fromJson(o);require(parsed.nodes.size()==m.nodes.size()&&parsed.loads.size()==m.loads.size());require(Model::fromJson(parsed.toJson()).toJson()==parsed.toJson());}});
    test("all examples survive JSON export exactly",[]{for(auto type:{"portal","beam","loaded","couples","cantilever_h","cantilever_v","shear_point","shear_uniform","shear_vertical","shear_portal","moment_point","moment_uniform","moment_cantilever","moment_vertical","moment_couple","moment_portal"}){auto m=Model::example(type);require(Model::fromJson(m.toJson()).toJson()==m.toJson());}});
    test("invalid JSON object and node attributes rejected",[]{rejects([]{Model::fromJson({});});auto o=beam().toJson();auto a=o["nodes"].toArray();auto n=a[0].toObject();n["x"]="0";a[0]=n;o["nodes"]=a;rejects([&]{Model::fromJson(o);});});
    test("wrong version units and duplicate IDs rejected",[]{auto o=beam().toJson();o["version"]=99;rejects([&]{Model::fromJson(o);});o["version"]=3;o["forceUnits"]="N";rejects([&]{Model::fromJson(o);});o=Model::example("couples").toJson();auto a=o["loads"].toArray();a.append(a[0]);o["loads"]=a;rejects([&]{Model::fromJson(o);});});
    test("snapshots restore a deleted couple with its side",[]{auto m=Model::example("couples");auto before=m;auto id=m.loads[1].id;m.remove({"load",id});require(m.loads.size()==1);m=before;require(m.load(id).splitSide=="end"&&m.load(id).mz==-8);});
    test("member endpoint edits are atomic and permit endpoint swaps",[]{auto m=beam();m.setMemberEndpoints("M1",{6,0},{0,0});close(m.node("N1").p.x(),6);close(m.node("N2").p.x(),0);auto before=m.toJson();rejects([&]{m.setMemberEndpoints("M1",{2,2},{2,2});});require(m.toJson()==before);});
    test("translation preserves off grid length and load fractions",[]{Model m;m.addMember({.13,.27},{3.13,4.27});auto id=m.addLoad(point("M1",.37,-12));Load q;q.type="uniform";q.memberId="M1";q.start=.2;q.end=.8;m.addLoad(q);m.addLoad(moment("M1",.4,-7));auto p=m.position(m.load(id));m.moveMember("M1",{1.5,-2});close(m.length("M1"),5);close(m.position(m.load(id)).x(),p.x()+1.5);close(m.position(m.load(id)).y(),p.y()-2);close(m.load(id).t,.37);close(m.loads[1].start,.2);close(m.loads[1].end,.8);close(m.loads[2].mz,-7);});
    test("translation updates connected members supports and node loads",[]{auto m=beam();m.addMember({6,0},{6,4});m.setSupport("N1","fixed");m.setSupportDirection("N1","left");Load l;l.type="point";l.nodeId="N2";auto id=m.addLoad(l);m.moveMember("M1",{1,2});require(m.nodes.size()==3);close(m.node("N3").p.x(),6);close(m.node("N3").p.y(),4);close(m.length("M2"),std::sqrt(5.));close(m.position(m.load(id)).x(),7);close(m.position(m.load(id)).y(),2);require(m.node("N1").supportDirection=="left");m.validate();});
    test("translation into previous endpoint position is valid",[]{auto m=beam();m.moveMember("M1",{6,0});close(m.node("N1").p.x(),6);close(m.node("N2").p.x(),12);});
    test("invalid translation rolls back collision overlap bounds",[]{auto m=beam();m.addMember({6,0},{6,4});auto before=m.toJson();rejects([&]{m.moveMember("M1",{0,4});});require(m.toJson()==before);rejects([&]{m.moveMember("M1",{10000,0});});require(m.toJson()==before);Model x;x.addMember({0,0},{2,0});x.addMember({3,0},{5,0});before=x.toJson();rejects([&]{x.moveMember("M1",{2,0});});require(x.toJson()==before);});
    test("four fixed wall directions survive JSON roundtrip",[]{for(const auto&dir:{"left","right","up","down"}){auto m=beam();m.setSupport("N1","fixed");m.setSupportDirection("N1",dir);auto parsed=Model::fromJson(m.toJson());require(parsed.node("N1").support=="fixed"&&parsed.node("N1").supportDirection==dir);}});
    test("legacy fixed wall defaults down and invalid direction rejected",[]{auto m=beam();m.setSupport("N1","fixed");auto o=m.toJson();auto nodes=o["nodes"].toArray();auto n=nodes[0].toObject();n.remove("supportDirection");nodes[0]=n;o["nodes"]=nodes;require(Model::fromJson(o).node("N1").supportDirection=="down");n["supportDirection"]="diagonal";nodes[0]=n;o["nodes"]=nodes;rejects([&]{Model::fromJson(o);});rejects([&]{m.setSupportDirection("N1","diagonal");});rejects([&]{m.setSupportDirection("N2","left");});});
    int failures=0;
    for(const auto&t:tests){try{t.second();std::cout<<"PASS "<<t.first.toStdString()<<'\n';}catch(const std::exception&e){++failures;std::cerr<<"FAIL "<<t.first.toStdString()<<": "<<e.what()<<'\n';}}
    std::cout<<tests.size()<<" tests, "<<failures<<" failures\n";return failures?1:0;
}
