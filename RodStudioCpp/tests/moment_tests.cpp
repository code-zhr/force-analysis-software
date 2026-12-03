#include "moment.h"
#include <QCoreApplication>
#include <functional>
#include <iostream>
#include <cmath>

namespace {
void require(bool value,const char* message="assertion failed"){if(!value)throw std::runtime_error(message);}
void close(double a,double b){require(std::abs(a-b)<=1e-7+1e-12*std::max(std::abs(a),std::abs(b)),"moment result differs");}
void rejects(const std::function<void()>&fn,const QString&word){bool rejected=false;try{fn();}catch(const ModelError&e){rejected=QString::fromUtf8(e.what()).contains(word);}require(rejected,"expected rejection missing");}
Load point(QString bar,double t,double fy,double fx=0){Load l;l.type="point";l.memberId=bar;l.t=t;l.fx=fx;l.fy=fy;return l;}
Load uniform(QString bar,double qy,double from=0,double to=1,double qx=0){Load l;l.type="uniform";l.memberId=bar;l.start=from;l.end=to;l.qx=qx;l.qy=qy;return l;}
Load couple(QString bar,double t,double mz){Load l;l.type="moment";l.memberId=bar;l.t=t;l.mz=mz;return l;}
Load nodeCouple(QString node,double mz){Load l;l.type="moment";l.nodeId=node;l.mz=mz;return l;}
Load nodeForce(QString node,double fy,double fx=0){Load l;l.type="point";l.nodeId=node;l.fy=fy;l.fx=fx;return l;}
Model beam(){return Model::example("beam");}
MomentResult calculate(const Model&m,QPointF a={0,0},QPointF b={6,0}){return MomentSolver::calculate(m,a,b);}
Model gerber(){auto m=Model::example("cantilever_h");m.loads.clear();auto hinge=m.split("M1",{3,0});m.toggleHinge(hinge);m.setSupport("N2","roller");return m;}
}
int main(int argc,char**argv){
    QCoreApplication app(argc,argv);QVector<QPair<QString,std::function<void()>>> tests;
    auto test=[&](QString name,std::function<void()>fn){tests.push_back({name,fn});};
    test("packaged moment examples match elementary reference values",[]{
        close(calculate(Model::example("moment_point")).maxAbs,15);
        close(calculate(Model::example("moment_uniform")).maxAbs,9);
        close(calculate(Model::example("moment_cantilever")).valueAt(0),-60);
        close(calculate(Model::example("moment_vertical"),{0,0},{0,4}).valueAt(0),-40);
        auto couple=calculate(Model::example("moment_couple"));close(couple.valueAt(3,false),6);close(couple.valueAt(3,true),-6);
        close(calculate(Model::example("moment_portal"),{0,4},{6,4}).valueAt(0),-15);
    });
    test("central point force gives a continuous triangular moment diagram",[]{auto r=calculate(Model::example("shear_point"));close(r.valueAt(0),0);close(r.valueAt(1),5);close(r.valueAt(3,false),15);close(r.valueAt(3,true),15);close(r.valueAt(5),5);close(r.valueAt(6),0);close(r.maxAbs,15);close(r.peakS,3);});
    test("eccentric point force maximum lies at its application point",[]{auto m=beam();m.addLoad(point("M1",1./3,-12));auto r=calculate(m);close(r.valueAt(1),8);close(r.valueAt(2),16);close(r.valueAt(4),8);close(r.maxAbs,16);close(r.peakS,2);});
    test("uniform load produces the exact parabola and its interior maximum",[]{auto r=calculate(Model::example("shear_uniform"));for(double s:{0.,.25,1.5,3.,4.5,6.})close(r.valueAt(s),6*s-s*s);close(r.maxAbs,9);close(r.peakS,3);close(r.valueAt(1.5),6.75);});
    test("partial uniform load has straight and curved intervals",[]{auto m=beam();m.addLoad(uniform("M1",-3,1./6,4./6));auto r=calculate(m);close(r.valueAt(1),5.25);close(r.valueAt(2),9);close(r.valueAt(4),7.5);close(r.valueAt(5),3.75);close(r.valueAt(6),0);close(r.maxAbs,9.84375);close(r.peakS,2.75);});
    test("overlapping uniform loads sum their moment curvatures",[]{auto m=beam();m.addLoad(uniform("M1",-1));m.addLoad(uniform("M1",-2,1./6,5./6));auto r=calculate(m);close(r.valueAt(3),12.5);close(r.maxAbs,12.5);close(r.valueAt(6),0);});
    test("upward uniform load gives a negative parabola",[]{auto m=beam();m.addLoad(uniform("M1",2));auto r=calculate(m);close(r.valueAt(3),-9);close(r.maxAbs,9);close(r.peakValue,-9);});
    test("positive applied couple makes a negative moment jump without a shear jump",[]{auto m=beam();m.addLoad(couple("M1",.5,12));auto r=calculate(m);close(r.valueAt(3,false),6);close(r.valueAt(3,true),-6);close(r.valueAt(6),0);close(r.shear.valueAt(3,false),2);close(r.shear.valueAt(3,true),2);close(r.maxAbs,6);});
    test("eccentric couple has unequal limits and a jump extremum",[]{auto m=beam();m.addLoad(couple("M1",1./3,12));auto r=calculate(m);close(r.valueAt(2,false),4);close(r.valueAt(2,true),-8);close(r.maxAbs,8);close(r.peakS,2);close(r.peakValue,-8);});
    test("multiple couples retain each signed jump",[]{auto r=calculate(Model::example("couples"));close(r.valueAt(2,false),2./3);close(r.valueAt(2,true),-28./3);close(r.valueAt(4,false),-26./3);close(r.valueAt(4,true),-2./3);close(r.valueAt(6),0);close(r.maxAbs,28./3);});
    test("point force and couple combine without spurious moment jumps at the force",[]{auto m=beam();m.addLoad(point("M1",.5,-10));m.addLoad(couple("M1",1./3,6));auto r=calculate(m);close(r.valueAt(2,false),12);close(r.valueAt(2,true),6);close(r.valueAt(3,false),12);close(r.valueAt(3,true),12);close(r.valueAt(6),0);});
    test("horizontal cantilever tip force has a negative root moment",[]{auto r=calculate(Model::example("cantilever_h"));for(double s:{0.,1.,3.,6.})close(r.valueAt(s),-60+10*s);close(r.maxAbs,60);close(r.peakS,0);});
    test("reversed cantilever query reverses the moment sign",[]{auto m=Model::example("cantilever_h");auto r=calculate(m,{6,0},{0,0});for(double s:{0.,1.,3.,6.})close(r.valueAt(s),10*s);close(r.peakS,6);});
    test("vertical cantilever follows the same local convention",[]{auto m=Model::example("cantilever_v");auto r=calculate(m,{0,0},{0,4});for(double s:{0.,1.,2.,4.})close(r.valueAt(s),-40+10*s);close(r.maxAbs,40);auto rev=calculate(m,{0,4},{0,0});close(rev.valueAt(3),30);});
    test("downward vertical member and reversal",[]{Model m;m.addMember({0,4},{0,0});m.setSupport("N1","fixed");m.addLoad(nodeForce("N2",0,10));auto r=calculate(m,{0,4},{0,0});close(r.valueAt(1),30);auto rev=calculate(m,{0,0},{0,4});close(rev.valueAt(1),-10);});
    test("horizontal cantilever under uniform load",[]{auto m=Model::example("cantilever_h");m.loads.clear();m.addLoad(uniform("M1",-2));auto r=calculate(m);for(double s:{0.,1.,2.5,6.})close(r.valueAt(s),-(6-s)*(6-s));close(r.maxAbs,36);});
    test("vertical cantilever under uniform horizontal load",[]{auto m=Model::example("cantilever_v");m.loads.clear();m.addLoad(uniform("M1",0,0,1,2));auto r=calculate(m,{0,0},{0,4});for(double s:{0.,.5,2.,4.})close(r.valueAt(s),-(4-s)*(4-s));close(r.maxAbs,16);});
    test("axial force alone has no bending moment",[]{auto m=beam();m.addLoad(point("M1",.5,0,5));auto r=calculate(m);close(r.maxAbs,0);});
    test("interior cantilever couple produces a step in moment",[]{auto m=Model::example("cantilever_h");m.loads.clear();m.addLoad(couple("M1",.5,12));auto r=calculate(m);close(r.valueAt(0),12);close(r.valueAt(3,false),12);close(r.valueAt(3,true),0);close(r.valueAt(6),0);});
    test("free-end member couple leaves a nonzero end-section moment",[]{auto m=Model::example("cantilever_h");m.loads.clear();m.addLoad(couple("M1",1,12));auto r=calculate(m);close(r.valueAt(0),12);close(r.valueAt(6),12);close(r.shear.maxAbs,0);});
    test("free-end nodal couple leaves a constant moment",[]{auto m=Model::example("cantilever_h");m.loads.clear();m.addLoad(nodeCouple("N2",12));auto r=calculate(m);close(r.valueAt(0),12);close(r.valueAt(6),12);});
    test("couple directly at the fixed support does not bend the span",[]{auto m=Model::example("cantilever_h");m.loads.clear();m.addLoad(nodeCouple("N1",12));close(calculate(m).maxAbs,0);m.loads.clear();m.addLoad(couple("M1",0,12));close(calculate(m).maxAbs,0);});
    test("force directly at fixed support leaves the span unloaded",[]{auto m=Model::example("cantilever_h");m.loads.clear();m.addLoad(point("M1",0,-10));close(calculate(m).maxAbs,0);});
    test("unloaded structure has a zero moment diagram",[]{auto r=calculate(beam());close(r.maxAbs,0);close(r.valueAt(3),0);});
    test("ideal internal hinge has zero moment on both member sides",[]{auto m=gerber();m.addLoad(point("M2",.5,-10));auto r=calculate(m);close(r.valueAt(0),-15);close(r.valueAt(3,false),0);close(r.valueAt(3,true),0);close(r.valueAt(4.5),7.5);close(r.valueAt(6),0);});
    test("couple applied on the first hinge-side member is not erased",[]{auto m=gerber();m.addLoad(couple("M1",1,10));auto r=calculate(m);close(r.valueAt(0),10);close(r.valueAt(3,false),10);close(r.valueAt(3,true),0);for(const auto&e:r.shear.endActions)if(e.memberId=="M1")close(e.momentB,0);});
    test("couple applied on the second hinge-side member keeps its own jump",[]{auto m=gerber();m.addLoad(couple("M2",0,10));auto r=calculate(m);close(r.valueAt(0),-10);close(r.valueAt(3,false),0);close(r.valueAt(3,true),-10);close(r.valueAt(6),0);});
    test("three-hinged portal roof and column moments",[]{auto m=Model::example("shear_portal");auto roof=calculate(m,{0,4},{6,4});close(roof.valueAt(0),-15);close(roof.valueAt(3,false),0);close(roof.valueAt(3,true),0);close(roof.valueAt(6),-15);auto column=calculate(m,{0,0},{0,4});close(column.valueAt(0),0);close(column.valueAt(4),-15);});
    test("uniformly loaded portal roof reaches zero at the crown hinge",[]{auto m=Model::example("portal");m.addLoad(uniform("M2",-2));m.addLoad(uniform("M3",-2));auto r=calculate(m,{0,4},{6,4});for(double s:{0.,1.,3.,4.5,6.})close(r.valueAt(s),-9+6*s-s*s);close(r.maxAbs,9);});
    test("rigid L frame transmits end moments around its corner",[]{Model m;m.addMember({0,0},{0,4});m.addMember({0,4},{6,4});m.setSupport("N1","fixed");m.addLoad(nodeForce("N3",-10));auto roof=calculate(m,{0,4},{6,4});close(roof.valueAt(0),-60);close(roof.valueAt(6),0);auto column=calculate(m,{0,0},{0,4});close(column.valueAt(0),-60);close(column.valueAt(4),-60);});
    test("symmetric branched frame has continuous roof moment and a shear jump",[]{Model m;m.addMember({0,0},{0,4});m.addMember({0,4},{-3,4});m.addMember({0,4},{3,4});m.setSupport("N1","fixed");m.addLoad(nodeForce("N3",-5));m.addLoad(nodeForce("N4",-5));auto r=calculate(m,{-3,4},{3,4});close(r.valueAt(0),0);close(r.valueAt(3,false),-15);close(r.valueAt(3,true),-15);close(r.valueAt(6),0);});
    test("collinear members stored in opposite directions retain moment continuity",[]{Model m;m.addMember({3,0},{0,0});m.addMember({3,0},{6,0});m.setSupport("N2","pin");m.setSupport("N3","roller");m.addLoad(nodeForce("N1",-10));auto r=calculate(m);close(r.valueAt(1),5);close(r.valueAt(3,false),15);close(r.valueAt(3,true),15);close(r.valueAt(5),5);});
    test("subsegment retains its actual boundary moments",[]{auto m=Model::example("shear_point");auto r=calculate(m,{1,0},{5,0});close(r.valueAt(0),5);close(r.valueAt(2),15);close(r.valueAt(4),5);close(r.peakS,2);});
    test("reversal swaps one-sided limits and negates moment",[]{auto m=beam();m.addLoad(couple("M1",1./3,12));auto forward=calculate(m),reverse=calculate(m,{6,0},{0,0});for(double s:{0.,1.,2.,3.,4.,5.,6.}){close(reverse.valueAt(s,false),-forward.valueAt(6-s,true));close(reverse.valueAt(s,true),-forward.valueAt(6-s,false));}});
    test("nonzero moment is preserved for a small couple on a long beam",[]{Model m;m.addMember({-10000,0},{10000,0});m.setSupport("N1","pin");m.setSupport("N2","roller");m.addLoad(couple("M1",.5,1e-7));auto r=calculate(m,{-10000,0},{10000,0});require(r.maxAbs>0&&std::abs(r.maxAbs-5e-8)<1e-20);});
    test("internal zero moments are found on a curved segment",[]{auto m=beam();m.addLoad(uniform("M1",-2));m.addLoad(couple("M1",1./3,20));auto r=calculate(m);close(r.valueAt(2,false),44./3);close(r.valueAt(2,true),-16./3);close(r.valueAt(10./3),0);close(r.valueAt(14./3),16./9);bool zero=false;for(const auto&s:r.stations)if(std::abs(s.s-10./3)<1e-8&&s.before==0&&s.after==0)zero=true;require(zero);});
    test("moment derivative agrees with the shear between events",[]{auto m=Model::example("loaded");m.addLoad(couple("M1",.2,4));auto r=calculate(m);for(const auto&p:r.pieces){const double s=(p.s0+p.s1)/2,h=(p.s1-p.s0)*1e-5;if(h<1e-10)continue;close((p.valueAt(s+h)-p.valueAt(s-h))/(2*h),r.shear.valueAt(s));}});
    test("nodal couple at a rigid intermediate connection makes its correct jump",[]{auto m=beam();auto n=m.split("M1",{3,0});m.addLoad(nodeCouple(n,12));auto r=calculate(m);close(r.valueAt(3,false),6);close(r.valueAt(3,true),-6);});
    test("large global coordinate offsets do not change the diagram",[]{Model m;m.addMember({9994,9994},{10000,9994});m.setSupport("N1","pin");m.setSupport("N2","roller");m.addLoad(point("M1",.5,-10));auto r=calculate(m,{9994,9994},{10000,9994});close(r.valueAt(3),15);close(r.valueAt(6),0);});
    test("small and large member lengths give PL over four",[]{for(double length:{.001,20000.}){Model m;m.addMember({-length/2,0},{length/2,0});m.setSupport("N1","pin");m.setSupport("N2","roller");m.addLoad(point("M1",.5,-1));auto r=calculate(m,{-length/2,0},{length/2,0});close(r.maxAbs,length/4);}});
    test("moment calculation preserves model JSON",[]{auto m=Model::example("loaded");const auto before=m.toJson();auto r=calculate(m);require(m.toJson()==before);auto copy=Model::fromJson(before);close(calculate(copy).valueAt(3),r.valueAt(3));});
    test("unsupported structures and invalid input remain explicit failures",[]{Model m;m.addMember({0,0},{6,0});rejects([&]{calculate(m);},"约束不足");m.setSupport("N1","fixed");m.setSupport("N2","fixed");rejects([&]{calculate(m);},"超静定");rejects([&]{calculate(m,{0,0},{1,1});},"连续");rejects([&]{MomentSolver::fromShear(m,{});},"有效");});
    int failures=0;for(const auto&t:tests){try{t.second();std::cout<<"PASS "<<t.first.toStdString()<<'\n';}catch(const std::exception&e){++failures;std::cerr<<"FAIL "<<t.first.toStdString()<<": "<<e.what()<<'\n';}}
    std::cout<<tests.size()<<" moment tests, "<<failures<<" failures\n";return failures?1:0;
}
