#include "symbolic.h"
#include "freebody.h"
#include "dimensions.h"
#include <QCoreApplication>
#include <functional>
#include <iostream>
#include <cmath>

namespace {
void require(bool yes,const char*why="assertion failed"){if(!yes)throw std::runtime_error(why);}
void close(double a,double b){
    if(std::abs(a-b)>2e-8*std::max({1.,std::abs(a),std::abs(b)}))
        throw std::runtime_error(QString("expected %1, got %2").arg(b,0,'g',15).arg(a,0,'g',15).toStdString());
}
double cross(QPointF a,QPointF b){return a.x()*b.y()-a.y()*b.x();}
void rejects(const std::function<void()>&fn,const QString&message){
    try{fn();}catch(const ModelError&e){require(QString::fromUtf8(e.what()).contains(message),e.what());return;}
    throw std::runtime_error("expected explicit solver failure");
}
Load nodal(QString id,QPointF force){Load l;l.type="point";l.nodeId=id;l.fx=force.x();l.fy=force.y();return l;}
Load point(QString id,double t,QPointF force){auto l=nodal({},force);l.memberId=id;l.t=t;return l;}
Load uniform(QString id,QPointF q,double a=0,double b=1){Load l;l.type="uniform";l.memberId=id;l.qx=q.x();l.qy=q.y();l.start=a;l.end=b;return l;}
Load couple(QString id,double t,double moment){Load l;l.type="moment";l.memberId=id;l.t=t;l.mz=moment;return l;}
Model cantilever(QPointF end={3,4},QPointF start={0,0}){Model m;m.addMember(start,end);m.setSupport("N1","fixed");return m;}
MomentResult solve(const Model&m,const QString&id="M1",bool reverse=false){const auto&b=m.member(id);return MomentSolver::calculate(m,m.node(reverse?b.b:b.a).p,m.node(reverse?b.a:b.b).p);}

// Independently balance each member, each node, and the whole structure in
// global coordinates, then balance cut faces at interior sample sections.
void equilibrium(const Model&m,const MomentResult&r){
    for(const auto&e:r.shear.endActions){
        const auto&bar=m.member(e.memberId);const auto origin=m.node(bar.a).p;
        QPointF sum=e.forceA+e.forceB;double moment=e.momentA+e.momentB+cross(m.node(bar.b).p-origin,e.forceB);
        for(const auto&l:m.loads)if(l.memberId==bar.id){const auto f=m.resultant(l);sum+=QPointF(f.fx,f.fy);moment+=cross(m.position(l)-origin,{f.fx,f.fy})+f.mz;}
        close(sum.x(),0);close(sum.y(),0);close(moment,0);
        if(m.node(bar.a).hinge)close(e.momentA,0);
        if(m.node(bar.b).hinge)close(e.momentB,0);
    }
    QPointF global;double globalMoment=0;
    for(const auto&node:m.nodes){
        bool active=false;QPointF sum;double moment=0;
        for(const auto&e:r.shear.endActions){const auto&bar=m.member(e.memberId);
            if(bar.a==node.id){active=true;sum-=e.forceA;moment-=e.momentA;}
            if(bar.b==node.id){active=true;sum-=e.forceB;moment-=e.momentB;}
        }
        if(!active)continue;
        for(const auto&l:m.loads)if(l.nodeId==node.id){const auto f=m.resultant(l);sum+=QPointF(f.fx,f.fy);moment+=f.mz;}
        for(const auto&support:r.shear.reactions)if(support.nodeId==node.id){sum+=support.force;moment+=support.moment;global+=support.force;globalMoment+=cross(support.position,support.force)+support.moment;}
        close(sum.x(),0);close(sum.y(),0);close(moment,0);
    }
    for(const auto&l:m.loads){const auto f=m.resultant(l);global+=QPointF(f.fx,f.fy);globalMoment+=cross(m.position(l),{f.fx,f.fy})+f.mz;}
    close(global.x(),0);close(global.y(),0);close(globalMoment,0);
    for(const auto&span:r.shear.spans){
        const auto&bar=m.member(span.memberId);const auto a=m.node(bar.a).p,b=m.node(bar.b).p;
        const auto unit=(b-a)/m.length(bar.id);const bool forward=QPointF::dotProduct(unit,r.shear.tangent)>0;
        const MemberEndAction*ends=nullptr;for(const auto&e:r.shear.endActions)if(e.memberId==bar.id)ends=&e;require(ends);
        for(double fraction:{.137,.371,.683,.917}){
            const double s=span.s0+(span.s1-span.s0)*fraction;const auto cut=r.shear.start+r.shear.tangent*s;
            const double native=Model::project(cut,a,b).t*m.length(bar.id);
            QPointF sum=forward?ends->forceA:ends->forceB;
            double moment=(forward?ends->momentA:ends->momentB)+cross((forward?a:b)-cut,sum);
            for(const auto&l:m.loads)if(l.memberId==bar.id){
                if(l.type=="uniform"){
                    const double lo=forward?l.start*m.length(bar.id):std::max(native,l.start*m.length(bar.id));
                    const double hi=forward?std::min(native,l.end*m.length(bar.id)):l.end*m.length(bar.id);
                    if(hi>lo){const QPointF force=QPointF(l.qx,l.qy)*(hi-lo);sum+=force;moment+=cross(a+unit*((lo+hi)/2)-cut,force);}
                }else if(forward?l.t*m.length(bar.id)<native:l.t*m.length(bar.id)>native){
                    if(l.type=="moment")moment+=l.mz;
                    else{const QPointF force(l.fx,l.fy);sum+=force;moment+=cross(m.position(l)-cut,force);}
                }
            }
            sum+=r.shear.tangent*r.shear.axialAt(s)-r.shear.normal*r.shear.valueAt(s);
            close(sum.x(),0);close(sum.y(),0);close(moment+r.valueAt(s),0);
        }
    }
}
void compareSymbolic(const SymbolicResult&r,const QMap<QString,double>&values){
    const double scale=r.activeModel.evaluatedLengthScale(values);
    const auto numeric=MomentSolver::calculate(SymbolicSolver::substitute(r.activeModel,values),r.start*scale,r.end*scale);
    const auto combined=r.combinedDiagram(values);
    for(int i=0;i<=73;++i)for(bool after:{false,true}){
        const double s=r.length*i/73;
        close(r.shearAt(s,after).evaluate(values),numeric.shear.valueAt(s*scale,after));
        close(r.axialAt(s,after).evaluate(values),numeric.shear.axialAt(s*scale,after));
        close(r.momentAt(s,after).evaluate(values),numeric.valueAt(s*scale,after));
        close(combined.shear.valueAt(s,after),numeric.shear.valueAt(s*scale,after));
        close(combined.shear.axialAt(s,after),numeric.shear.axialAt(s*scale,after));
        close(combined.valueAt(s,after),numeric.valueAt(s*scale,after));
    }
}
}
int main(int argc,char**argv){
    QCoreApplication app(argc,argv);QVector<QPair<QString,std::function<void()>>> tests;
    auto test=[&](QString name,std::function<void()>fn){tests.push_back({name,fn});};
    test("3-4-5 cantilever resolves global vertical force into N Q and M",[]{
        const auto m=Model::example("inclined_cantilever");const auto r=solve(m);equilibrium(m,r);
        close(r.shear.length,5);close(r.shear.tangent.x(),.6);close(r.shear.tangent.y(),.8);
        close(r.shear.axialAt(2),-8);close(r.shear.valueAt(2),6);close(r.valueAt(0),-30);close(r.valueAt(2),-18);close(r.valueAt(5),0);
        close(r.shear.reactions[0].force.y(),10);close(r.shear.reactions[0].moment,30);
    });
    test("arbitrary angles in all quadrants agree with a tip-force closed form",[]{
        for(double angle:{.173,.785398,1.21,2.73,3.42,4.23,5.69,6.11}){
            const QPointF unit(std::cos(angle),std::sin(angle)),origin(17,-23),force(7,-11);const double length=7.3;
            auto m=cantilever(origin+unit*length,origin);m.addLoad(nodal("N2",force));const auto r=solve(m);equilibrium(m,r);
            for(double s:{0.,1.1,3.9,7.3}){close(r.shear.axialAt(s),QPointF::dotProduct(force,unit));close(r.shear.valueAt(s),-cross(unit,force));close(r.valueAt(s),cross(unit,force)*(length-s));}
        }
    });
    test("pure inclined tension does not create shear or moment",[]{
        auto m=cantilever();m.addLoad(nodal("N2",{6,8}));const auto r=solve(m);equilibrium(m,r);
        close(r.shear.axialAt(2),10);close(r.shear.maxAbs,0);close(r.maxAbs,0);
    });
    test("pure inclined compression remains negative when queried backwards",[]{
        auto m=cantilever();m.addLoad(nodal("N2",{-6,-8}));const auto r=solve(m,"M1",true);equilibrium(m,r);
        close(r.shear.axialAt(2),-10);close(r.shear.maxAbs,0);close(r.maxAbs,0);
    });
    test("normal tip force has no axial response",[]{
        auto m=cantilever();m.addLoad(nodal("N2",{8,-6}));const auto r=solve(m);equilibrium(m,r);
        close(r.shear.maxAbsAxial,0);close(r.shear.valueAt(2),10);close(r.valueAt(2),-30);
    });
    test("uniform intensity integrates over true slope length",[]{
        auto m=cantilever();m.addLoad(uniform("M1",{2,-3}));const auto r=solve(m);equilibrium(m,r);
        close(r.shear.reactions[0].force.x(),-10);close(r.shear.reactions[0].force.y(),15);close(r.shear.reactions[0].moment,42.5);
        for(double s:{0.,1.,2.5,4.,5.}){close(r.shear.axialAt(s),-1.2*(5-s));close(r.shear.valueAt(s),3.4*(5-s));close(r.valueAt(s),-1.7*(5-s)*(5-s));}
    });
    test("partial overlapping uniform forces and a couple balance every cut",[]{
        auto m=cantilever();m.addLoad(uniform("M1",{2,-3},.1,.8));m.addLoad(uniform("M1",{-1,4},.4,1));
        m.addLoad(point("M1",.3,{5,-7}));m.addLoad(couple("M1",.6,9));m.addLoad(nodal("N2",{2,-3}));
        const auto r=solve(m);equilibrium(m,r);close(r.valueAt(3,true)-r.valueAt(3,false),-9);close(r.shear.valueAt(3,true),r.shear.valueAt(3,false));
    });
    test("point force station retains one sided Q and N jumps at true distance",[]{
        auto m=cantilever();m.addLoad(point("M1",.4,{7,-11}));const auto r=solve(m);equilibrium(m,r);
        close(r.shear.valueAt(2,true)-r.shear.valueAt(2,false),-12.2);
        close(r.shear.axialAt(2,true)-r.shear.axialAt(2,false),4.6);close(r.valueAt(2,false),r.valueAt(2,true));
    });
    test("reversing an inclined mixed-load query mirrors Q N and reverses M",[]{
        auto m=cantilever();m.addLoad(uniform("M1",{2,-3},.2,.9));m.addLoad(point("M1",.4,{5,-7}));m.addLoad(couple("M1",.6,9));
        const auto f=solve(m),r=solve(m,"M1",true);equilibrium(m,r);
        for(double s:{0.,.37,1.,2.,2.51,3.,4.83,5.})for(bool after:{false,true}){
            close(r.shear.valueAt(s,after),f.shear.valueAt(5-s,!after));close(r.shear.axialAt(s,after),f.shear.axialAt(5-s,!after));close(r.valueAt(s,after),-f.valueAt(5-s,!after));
        }
    });
    test("inclined subrange uses whole-structure actions and correct global positions",[]{
        auto m=cantilever();m.addLoad(point("M1",.5,{0,-10}));const auto r=MomentSolver::calculate(m,{.6,.8},{2.4,3.2});equilibrium(m,r);
        close(r.shear.length,3);close(r.valueAt(0),-9);close(r.shear.valueAt(1.5,false),6);close(r.shear.valueAt(1.5,true),0);
        require(r.shear.spans.size()==1);
    });
    test("inclined simply supported beam retains global-Y roller",[]{
        Model m;m.addMember({0,0},{3,4});m.setSupport("N1","pin");m.setSupport("N2","roller");m.addLoad(point("M1",.5,{0,-10}));const auto r=solve(m);equilibrium(m,r);
        close(r.shear.reactions[0].force.y(),5);close(r.shear.reactions[1].force.y(),5);close(r.shear.reactions[1].force.x(),0);
        close(r.valueAt(2.5),7.5);close(r.shear.valueAt(2,false),3);close(r.shear.valueAt(3),-3);close(r.shear.axialAt(2),-4);close(r.shear.axialAt(3),4);
    });
    test("triangular pin-jointed structure has analytical tension and compression",[]{
        const auto m=Model::example("inclined_triangle");const auto before=m.toJson();
        for(const auto&bar:m.members){const auto r=solve(m,bar.id);equilibrium(m,r);require(r.shear.componentMembers==3);close(r.shear.axialAt(r.shear.length/2),bar.id=="M1"?3.75:-6.25);require(r.shear.maxAbs==0&&r.maxAbs==0,"pure truss member has a fictitious transverse diagram");
            const auto symbols=SymbolicSolver::calculate(m,m.node(bar.a).p,m.node(bar.b).p);require(symbols.shearAt(symbols.length/2).isZero()&&symbols.momentAt(symbols.length/2).isZero());}
        for(const auto&body:FreeBodySolver::calculate(m))require(body.solved&&body.equilibrium);
        for(const auto&joint:JointFreeBodySolver::calculate(m))require(joint.solved&&joint.equilibrium);
        require(m.toJson()==before);
    });
    test("pin-jointed triangle also accepts bending loads directly on slope members",[]{
        auto m=Model::example("inclined_triangle");m.addLoad(uniform("M2",{2,-3},.2,.9));m.addLoad(point("M3",.3,{4,-7}));m.addLoad(couple("M2",.6,6));
        for(const auto&bar:m.members){const auto r=solve(m,bar.id);equilibrium(m,r);close(r.valueAt(0),0);close(r.valueAt(r.shear.length),0);}
        for(const auto&body:FreeBodySolver::calculate(m))require(body.solved&&body.equilibrium);
        for(const auto&joint:JointFreeBodySolver::calculate(m))require(joint.solved&&joint.equilibrium);
    });
    test("inclined branch participates when a horizontal member is queried",[]{
        auto m=cantilever();m.addMember({3,4},{7,4});m.addLoad(nodal("N3",{2,-10}));const auto r=solve(m,"M2");equilibrium(m,r);
        require(r.shear.componentMembers==2);close(r.shear.axialAt(2),2);close(r.shear.valueAt(2),10);close(r.valueAt(2),-20);close(r.shear.reactions[0].moment,78);
        const auto slope=solve(m);equilibrium(m,slope);close(slope.shear.axialAt(2),-6.8);close(slope.shear.valueAt(2),7.6);
    });
    test("two non-collinear inclined members form a stable three-hinged arch",[]{
        Model m;m.addMember({0,0},{3,4});m.addMember({3,4},{8,0});m.toggleHinge("N2");m.setSupport("N1","pin");m.setSupport("N3","pin");m.addLoad(nodal("N2",{0,-10}));
        const auto r=solve(m);equilibrium(m,r);close(r.shear.reactions[0].force.x(),4.6875);close(r.shear.reactions[0].force.y(),6.25);close(r.shear.reactions[1].force.y(),3.75);
        for(const auto&bar:m.members){const auto part=solve(m,bar.id);equilibrium(m,part);close(part.maxAbs,0);close(part.shear.maxAbs,0);}
    });
    test("three inclined branches can share an ideal hinge",[]{
        auto m=Model::example("multi_hinge");const double c=.6,s=.8;
        for(auto&n:m.nodes)n.p={c*n.p.x()-s*n.p.y(),s*n.p.x()+c*n.p.y()};
        // Two pin supports and one global-Y roller remain a determinate system.
        for(const auto&bar:m.members){const auto r=solve(m,bar.id);equilibrium(m,r);require(r.shear.componentMembers==3);}
        for(const auto&body:FreeBodySolver::calculate(m))require(body.solved&&body.equilibrium);
        for(const auto&joint:JointFreeBodySolver::calculate(m))require(joint.solved&&joint.equilibrium);
    });
    test("inclined hinge chain exposes true cumulative distances and zero hinge moments",[]{
        const auto m=Model::example("inclined_chain");const auto chains=Dimensions::diagramChains(m);require(chains.size()==1&&chains[0].memberIds==QStringList({"M1","M2"}));close(chains[0].length,10);
        const auto r=MomentSolver::calculate(m,chains[0].start,chains[0].end);equilibrium(m,r);
        require(r.shear.spans.size()==2&&r.shear.boundaries.size()==1&&r.shear.boundaries[0].hinge);close(r.shear.boundaries[0].s,5);
        close(r.valueAt(0),-15);close(r.valueAt(5,false),0);close(r.valueAt(5,true),0);close(r.valueAt(7.5),7.5);
        close(r.shear.axialAt(2),-4);close(r.shear.valueAt(2),3);
    });
    test("oppositely stored diagonal members give ordered whole-chain spans",[]{
        auto m=Model::example("inclined_chain");auto&bar=m.members[0];std::swap(bar.a,bar.b);
        const auto r=MomentSolver::calculate(m,{0,0},{6,8});equilibrium(m,r);require(r.shear.spans[0].memberId=="M1");close(r.valueAt(0),-15);close(r.valueAt(5),0);
        const auto reverse=MomentSolver::calculate(m,{6,8},{0,0});equilibrium(m,reverse);require(reverse.shear.spans[0].memberId=="M2");close(reverse.valueAt(10),15);
    });
    test("symbolic length mixed forces and couple match several substitutions",[]{
        const auto m=Model::example("inclined_symbolic");const auto before=m.toJson();const auto r=SymbolicSolver::calculate(m,{0,0},{3,4});require(r.distanceText(5)=="5*a");
        for(const auto&values:{QMap<QString,double>{{"a",2},{"F",10},{"q",3},{"C",8}},QMap<QString,double>{{"a",.25},{"F",-4},{"q",1.3},{"C",-7}},QMap<QString,double>{{"a",1.7},{"F",0},{"q",-2},{"C",0}}})compareSymbolic(r,values);
        require(m.toJson()==before);
    });
    test("symbolic formulas use physical slope distance rather than horizontal projection",[]{
        auto m=cantilever();m.setLengthParameter("a");auto p=nodal("N2",{});p.setComponent("fy",QString("-F"));m.addLoad(p);
        const auto r=SymbolicSolver::calculate(m,{0,0},{3,4});const QMap<QString,double> values{{"a",2},{"F",10},{"s",4}};
        close(r.pieces[0].momentFormula().evaluate(values),-36);close(r.pieces[0].shearFormula().evaluate(values),6);close(r.pieces[0].axialFormula().evaluate(values),-8);
        const auto reverse=SymbolicSolver::calculate(m,{3,4},{0,0});compareSymbolic(reverse,{{"a",2},{"F",10}});
    });
    test("symbolic irrational slope coefficients and opposite-sign loads remain usable",[]{
        auto m=cantilever({2,3});m.setLengthParameter("L");auto p=point("M1",.37,{});p.setComponent("fx",QString("H"));p.setComponent("fy",QString("-P"));m.addLoad(p);
        auto q=uniform("M1",{});q.setComponent("qx",QString("w"));q.setComponent("qy",QString("-q"));m.addLoad(q);
        const auto r=SymbolicSolver::calculate(m,{0,0},{2,3});compareSymbolic(r,{{"L",3},{"H",2},{"P",11},{"w",-.5},{"q",2}});
        for(const auto&body:FreeBodySolver::calculate(m))require(body.solved&&body.equilibrium);
    });
    test("numeric coordinate mode substitutes length before inclined analysis",[]{
        auto m=Model::example("inclined_symbolic");m.setCoordinateOptions(true,"a",2.5);const auto numeric=m.analysisModel();
        const auto r=SymbolicSolver::calculate(numeric,{0,0},{7.5,10});close(r.length,12.5);require(!r.variables.contains("a"));compareSymbolic(r,{{"F",7},{"q",2},{"C",3}});
        for(const auto&body:FreeBodySolver::calculate(m))require(body.solved&&body.equilibrium);
    });
    test("symbolic inclined hinge chain agrees with scaled equilibrium",[]{
        auto m=Model::example("inclined_chain");m.setLengthParameter("a");m.loads[0].setComponent("fy",QString("-F"));m.addLoad(uniform("M1",{0,-2}));
        const auto r=SymbolicSolver::calculate(m,{0,0},{6,8});require(r.spans.size()==2&&r.boundaries[0].hinge&&r.distanceText(10)=="10*a");
        compareSymbolic(r,{{"a",2},{"F",10}});compareSymbolic(r,{{"a",.3},{"F",-6}});
    });
    test("rotation of a rigid cantilever preserves all local responses",[]{
        auto m=Model::example("cantilever_h");m.loads.clear();m.addLoad(point("M1",.27,{3,-5}));m.addLoad(uniform("M1",{2,-3},.1,.8));m.addLoad(couple("M1",.6,7));m.addLoad(nodal("N2",{4,-8}));
        const auto original=solve(m);const double angle=2.17,c=std::cos(angle),s=std::sin(angle);auto rotate=[&](QPointF p){return QPointF(c*p.x()-s*p.y(),s*p.x()+c*p.y());};
        for(auto&n:m.nodes)n.p=rotate(n.p)+QPointF(-12,19);
        for(auto&l:m.loads){const auto f=rotate({l.fx,l.fy}),q=rotate({l.qx,l.qy});l.fx=f.x();l.fy=f.y();l.qx=q.x();l.qy=q.y();}
        const auto r=solve(m);equilibrium(m,r);
        for(int i=0;i<=101;++i){const double at=6.*i/101;close(r.shear.axialAt(at),original.shear.axialAt(at));close(r.shear.valueAt(at),original.shear.valueAt(at));close(r.valueAt(at),original.valueAt(at));}
        const auto reaction=rotate(original.shear.reactions[0].force);close(r.shear.reactions[0].force.x(),reaction.x());close(r.shear.reactions[0].force.y(),reaction.y());close(r.shear.reactions[0].moment,original.shear.reactions[0].moment);
    });
    test("very shallow and steep rods retain their actual tangent",[]{
        for(const auto&end:{QPointF(.001,1e-7),QPointF(1e-7,.001),QPointF(9999,1),QPointF(1,9999)}){
            auto m=cantilever(end);m.addLoad(nodal("N2",{2,-3}));const auto r=solve(m);equilibrium(m,r);require(r.shear.tangent.x()!=0&&r.shear.tangent.y()!=0);close(r.shear.tangent.y()/r.shear.tangent.x(),end.y()/end.x());
        }
    });
    test("inclined mechanisms and redundant supports still fail explicitly",[]{
        Model m;m.addMember({0,0},{3,4});m.setSupport("N1","pin");rejects([&]{solve(m);},"约束不足");
        m.setSupport("N1","fixed");m.setSupport("N2","fixed");rejects([&]{solve(m);},"超静定");
        Model square;square.addStructure("square",{0,0},4,4,true,true);rejects([&]{solve(square);},"约束不足");
    });
    test("gapped diagonal paths and shortcuts around corners are rejected",[]{
        auto m=cantilever();m.addMember({3,4},{7,4});rejects([&]{MomentSolver::calculate(m,{0,0},{7,4});},"连续");
        Model gap;gap.addMember({0,0},{3,4});gap.addMember({3.6,4.8},{6,8});gap.setSupport("N1","fixed");gap.setSupport("N3","fixed");rejects([&]{MomentSolver::calculate(gap,{0,0},{6,8});},"连续");
        rejects([&]{MomentSolver::calculate(m,{0,.01},{3,4.01});},"连续");
    });
    test("true small transverse loading survives cancellation cleanup beside large axial force",[]{
        auto m=cantilever();const double small=1e-10;m.addLoad(nodal("N2",QPointF(6,8)+QPointF(.8,-.6)*small));const auto r=solve(m);equilibrium(m,r);
        require(r.shear.valueAt(2)>0&&std::abs(r.shear.valueAt(2)-small)<2e-15);require(r.maxAbs>0);
    });
    test("a wholly tiny inclined force is not removed by an absolute zero threshold",[]{
        auto m=cantilever();const double small=1e-18;m.addLoad(nodal("N2",QPointF(.8,-.6)*small));const auto r=solve(m);
        require(r.shear.maxAbs>0&&r.maxAbs>0);require(std::abs(r.shear.valueAt(2)/small-1)<1e-12);require(std::abs(r.valueAt(2)/(-3*small)-1)<1e-12);
    });
    test("saved legacy diagonal models solve without a schema migration",[]{
        auto m=Model::example("inclined_triangle");const auto saved=m.toJson();require(saved["version"].toInt()==3);const auto restored=Model::fromJson(saved);
        equilibrium(restored,solve(restored,"M2"));require(restored.toJson()==saved);
    });
    int failures=0;for(const auto&t:tests){try{t.second();std::cout<<"PASS "<<t.first.toStdString()<<'\n';}catch(const std::exception&e){++failures;std::cerr<<"FAIL "<<t.first.toStdString()<<": "<<e.what()<<'\n';}}
    std::cout<<tests.size()<<" inclined tests, "<<failures<<" failures\n";return failures?1:0;
}
