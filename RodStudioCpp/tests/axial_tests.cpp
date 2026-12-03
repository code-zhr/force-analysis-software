#include "symbolic.h"
#include <QCoreApplication>
#include <functional>
#include <iostream>
#include <cmath>

namespace {
void require(bool value,const char*why="assertion failed"){if(!value)throw std::runtime_error(why);}
void close(double a,double b){require(std::abs(a-b)<=1e-9*std::max({1.,std::abs(a),std::abs(b)}),"axial force differs");}
Model cantilever(){auto m=Model::example("cantilever_h");m.loads.clear();return m;}
Load point(QString id,double t,double fx,double fy=0){Load l;l.type="point";l.memberId=id;l.t=t;l.fx=fx;l.fy=fy;return l;}
Load node(QString id,double fx,double fy=0){auto l=point({},0,fx,fy);l.nodeId=id;return l;}
Load uniform(QString id,double qx,double from=0,double to=1){Load l;l.type="uniform";l.memberId=id;l.qx=qx;l.qy=0;l.start=from;l.end=to;return l;}
ShearResult solve(const Model&m,QPointF a={0,0},QPointF b={6,0}){return ShearSolver::calculate(m,a,b);}
void compare(const SymbolicResult&r,const QMap<QString,double>&values){
    const auto m=SymbolicSolver::substitute(r.activeModel,values);const double scale=r.activeModel.evaluatedLengthScale(values);
    const auto numeric=solve(m,r.start*scale,r.end*scale);const auto combined=r.combinedDiagram(values).shear;
    for(int i=0;i<=120;++i){const double s=r.length*i/120;for(bool after:{false,true}){close(r.axialAt(s,after).evaluate(values),numeric.axialAt(s*scale,after));close(combined.axialAt(s,after),numeric.axialAt(s*scale,after));}}
    for(const auto&at:r.stations)for(bool after:{false,true})close(r.axialAt(at.s,after).evaluate(values),numeric.axialAt(at.s*scale,after));
}
}
int main(int argc,char**argv){
    QCoreApplication app(argc,argv);QVector<QPair<QString,std::function<void()>>> tests;
    auto test=[&](QString name,std::function<void()>fn){tests.push_back({name,fn});};
    test("horizontal tip tension is positive",[]{auto m=cantilever();m.addLoad(node("N2",10));auto r=solve(m);close(r.axialAt(0),10);close(r.axialAt(6),10);close(r.maxAbsAxial,10);close(r.maxAbs,0);});
    test("horizontal tip compression is negative",[]{auto m=cantilever();m.addLoad(node("N2",-10));auto r=solve(m);close(r.axialAt(3),-10);close(r.maxAbsAxial,10);});
    test("member point load jumps axial force on its actual two sides",[]{auto m=cantilever();m.addLoad(point("M1",.5,6));m.addLoad(node("N2",4));auto r=solve(m);close(r.axialAt(3,false),10);close(r.axialAt(3,true),4);});
    test("uniform axial load varies linearly",[]{auto m=cantilever();m.addLoad(uniform("M1",2));auto r=solve(m);for(double s:{0.,1.,3.,6.})close(r.axialAt(s),12-2*s);});
    test("partial axial intensity has constant exterior segments",[]{auto m=cantilever();m.addLoad(uniform("M1",3,1./6,4./6));auto r=solve(m);close(r.axialAt(.5),9);close(r.axialAt(2),6);close(r.axialAt(5),0);});
    test("axial sign change is split at its zero",[]{auto m=cantilever();m.addLoad(uniform("M1",2));m.addLoad(node("N2",-6));auto r=solve(m);close(r.axialAt(0),6);close(r.axialAt(3),0);close(r.axialAt(6),-6);require(r.axialPieces.size()==2);close(r.axialPieces[0].s1,3);});
    test("reversing a query preserves tension sign and swaps station sides",[]{auto m=Model::example("axial_numeric");const auto f=solve(m,{0,0},{4,0}),r=solve(m,{4,0},{0,0});for(double s:{.25,1.,2.,3.,3.75}){close(r.axialAt(s,false),f.axialAt(4-s,true));close(r.axialAt(s,true),f.axialAt(4-s,false));}});
    test("oppositely stored members preserve whole beam axial response",[]{auto m=Model::example("axial_numeric");for(auto&bar:m.members)std::swap(bar.a,bar.b);auto r=solve(m,{0,0},{4,0});close(r.axialAt(0),8);close(r.axialAt(2),4);close(r.axialAt(3,true),-2);require(r.boundaries[0].hinge);});
    test("inner hinge transmits axial force without forcing it to zero",[]{auto m=Model::example("axial_numeric");auto r=solve(m,{0,0},{4,0});close(r.axialAt(2,false),4);close(r.axialAt(2,true),4);require(r.spans.size()==2);});
    test("concentrated force at hinge produces the correct axial jump",[]{auto m=Model::example("axial_numeric");m.addLoad(node("N2",3));auto r=solve(m,{0,0},{4,0});close(r.axialAt(2,false),7);close(r.axialAt(2,true),4);});
    test("vertical tension and reversed direction use tension positive",[]{auto m=Model::example("cantilever_v");m.loads.clear();m.addLoad(node("N2",0,9));close(solve(m,{0,0},{0,4}).axialAt(2),9);close(solve(m,{0,4},{0,0}).axialAt(2),9);});
    test("lateral load is not counted as axial force",[]{auto m=Model::example("cantilever_v");auto r=solve(m,{0,0},{0,4});close(r.maxAbsAxial,0);close(r.maxAbs,10);});
    test("rigid corner transfers compression into a vertical column",[]{Model m;m.addMember({0,0},{0,4});m.addMember({0,4},{6,4});m.setSupport("N1","fixed");m.addLoad(node("N3",0,-10));close(solve(m,{0,0},{0,4}).axialAt(2),-10);close(solve(m,{0,4},{6,4}).maxAbsAxial,0);});
    test("three hinged portal roof carries axial compression",[]{auto m=Model::example("shear_portal");auto r=solve(m,{0,4},{6,4});close(r.axialAt(1),-3.75);close(r.axialAt(5),-3.75);});
    test("free applied couple creates no fictitious axial load",[]{auto m=cantilever();Load l;l.type="moment";l.memberId="M1";l.mz=12;m.addLoad(l);close(solve(m).maxAbsAxial,0);});
    test("symbolic lengths and axial loads agree with substituted equilibrium",[]{auto m=Model::example("axial_symbolic");auto r=SymbolicSolver::calculate(m,{0,0},{4,0});require(r.distanceText(4)=="4*a");for(auto values:{QMap<QString,double>{{"a",3},{"p",2},{"F",6},{"P",2}},QMap<QString,double>{{"a",.5},{"p",-2},{"F",-3},{"P",7}}})compare(r,values);});
    test("symbolic formula uses physical cumulative distance",[]{auto r=SymbolicSolver::calculate(Model::example("axial_symbolic"),{0,0},{4,0});auto values=QMap<QString,double>{{"a",3},{"p",2},{"F",6},{"P",2},{"s",3}};close(r.pieces[0].axialFormula().evaluate(values),10);close(r.axialAt(1).evaluate(values),10);require(r.axialAt(3,false).text()=="F - P"&&r.axialAt(3,true).text()=="-P");});
    test("independent axial parameters with different shapes do not merge",[]{auto m=cantilever();auto f=point("M1",1./3,0);f.setComponent("fx",QString("F"));m.addLoad(f);f.t=2./3;f.setComponent("fx",QString("P"));m.addLoad(f);auto r=SymbolicSolver::calculate(m,{0,0},{6,0});require(r.components.size()==2);close(r.axialAt(1).evaluate({{"F",4},{"P",7}}),11);close(r.axialAt(3).evaluate({{"F",4},{"P",7}}),7);compare(r,{{"F",4},{"P",-7}});});
    test("mixed axial shear and moment loads retain independent responses",[]{auto m=Model::example("symbol_mixed");auto p=point("M1",.25,0);p.setComponent("fx",QString("P"));m.addLoad(p);auto r=SymbolicSolver::calculate(m,{0,0},{6,0});compare(r,{{"F",5},{"q",2},{"a",3},{"P",8}});close(r.axialAt(1).evaluate({{"P",8}}),8);close(r.axialAt(2).evaluate({{"P",8}}),0);});
    test("zero and small axial forces retain their actual magnitude",[]{auto m=cantilever();close(solve(m).maxAbsAxial,0);m.addLoad(node("N2",1e-10));const auto r=solve(m);require(r.maxAbsAxial>0);require(std::abs(r.axialAt(2)-1e-10)<1e-20);});
    test("subrange starts with accumulated axial force from full structure",[]{auto m=Model::example("axial_numeric");auto r=solve(m,{1,0},{3.5,0});close(r.length,2.5);close(r.axialAt(0),6);close(r.axialAt(1),4);close(r.axialAt(2,false),4);close(r.axialAt(2,true),-2);});
    test("axial calculation and projection preserve saved model and transverse result",[]{auto m=Model::example("axial_numeric");const auto saved=m.toJson();auto r=solve(m,{0,0},{4,0});auto axial=r.axialDiagram();close(axial.valueAt(0),8);close(r.valueAt(0),0);require(m.toJson()==saved);});
    int failures=0;for(const auto&t:tests){try{t.second();std::cout<<"PASS "<<t.first.toStdString()<<'\n';}catch(const std::exception&e){++failures;std::cerr<<"FAIL "<<t.first.toStdString()<<": "<<e.what()<<'\n';}}
    std::cout<<tests.size()<<" axial tests, "<<failures<<" failures\n";return failures?1:0;
}
