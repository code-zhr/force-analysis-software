#include "symbolic.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <functional>
#include <iostream>
#include <cmath>

namespace {
void require(bool yes,const char*message="assertion failed"){if(!yes)throw std::runtime_error(message);}
void close(double actual,double expected){require(std::abs(actual-expected)<=1e-8*std::max(1.,std::abs(expected)),"numeric result differs");}
void rejects(const std::function<void()>&fn){bool rejected=false;try{fn();}catch(const std::exception&){rejected=true;}require(rejected,"invalid input accepted");}
Expression expr(const QString&s){return Expression::parse(s);}
SymbolicResult solve(const Model&m,QPointF a={0,0},QPointF b={6,0}){return SymbolicSolver::calculate(m,a,b);}
void compare(const SymbolicResult&r,const QMap<QString,double>&values){
    const double scale=r.activeModel.evaluatedLengthScale(values);
    const auto numeric=MomentSolver::calculate(SymbolicSolver::substitute(r.activeModel,values),r.start*scale,r.end*scale);
    const auto combined=r.combinedDiagram(values);
    close(combined.maxAbs,numeric.maxAbs);close(combined.shear.maxAbs,numeric.shear.maxAbs);
    for(int i=0;i<=120;++i){const double s=r.length*i/120;
        for(bool after:{false,true}){close(combined.valueAt(s,after),numeric.valueAt(s*scale,after));close(combined.shear.valueAt(s,after),numeric.shear.valueAt(s*scale,after));}}
    for(const auto&p:r.pieces)for(double s:{p.s0,(p.s0+p.s1)/2,p.s1}){
        close(p.shearAt(s).evaluate(values),numeric.shear.valueAt(s*scale,s!=p.s1));
        close(p.momentAt(s).evaluate(values),numeric.valueAt(s*scale,s!=p.s1));
    }
    for(const auto&s:r.stations){close(s.qBefore.evaluate(values),numeric.shear.valueAt(s.s*scale,false));close(s.qAfter.evaluate(values),numeric.shear.valueAt(s.s*scale,true));close(s.mBefore.evaluate(values),numeric.valueAt(s.s*scale,false));close(s.mAfter.evaluate(values),numeric.valueAt(s.s*scale,true));}
    require(!r.components.isEmpty(),"symbolic diagram has no coefficient components");
    for(const auto&s:r.stations)for(bool after:{false,true}){Expression q,m;
        for(const auto&component:r.components){q=q+component.factor*Expression(component.coefficient.shear.valueAt(s.s,after));m=m+component.ordinateFactor(true)*Expression(component.coefficient.valueAt(s.s,after));}
        close(q.evaluate(values),r.shearAt(s.s,after).evaluate(values));close(m.evaluate(values),r.momentAt(s.s,after).evaluate(values));
    }
    require(r.reactions.size()==numeric.shear.reactions.size());
    for(int i=0;i<r.reactions.size();++i){close(r.reactions[i].fx.evaluate(values),numeric.shear.reactions[i].force.x());close(r.reactions[i].fy.evaluate(values),numeric.shear.reactions[i].force.y());close(r.reactions[i].mz.evaluate(values),numeric.shear.reactions[i].moment);}
}
}
int main(int argc,char**argv){
    QCoreApplication app(argc,argv);QVector<QPair<QString,std::function<void()>>> tests;
    auto test=[&](QString name,std::function<void()>fn){tests.push_back({name,fn});};
    test("four a length gives F a midspan moment and physical s formulas",[]{
        auto model=Model::example("symbol_point");model.setMemberLength("M1","4*a");auto r=solve(model,{0,0},{4,0});
        require(r.distanceText(4)=="4*a"&&r.distanceText(2)=="2*a");require(r.momentAt(2).text()=="F*a");require(r.shearAt(1).text()=="F/2");
        close(r.pieces.first().momentFormula().evaluate({{"F",10},{"a",3},{"s",3}}),15);
        for(double a:{.5,1.,3.})compare(r,{{"F",10},{"a",a}});
    });
    test("uniform load on four a beam scales reactions with a and moments with a squared",[]{
        auto model=Model::example("symbol_uniform");model.setMemberLength("M1","4*a");auto r=solve(model,{0,0},{4,0});
        close(r.reactions.first().fy.evaluate({{"a",3},{"q",2}}),12);close(r.momentAt(2).evaluate({{"a",3},{"q",2}}),36);
        require(r.momentAt(2).text().contains("a^2"));close(r.pieces.first().momentFormula().evaluate({{"a",3},{"q",2},{"s",3}}),27);
        for(double a:{.5,1.,3.})compare(r,{{"q",2},{"a",a}});
    });
    test("free couple on symbolic beam scales shear inversely with a and preserves its moment jump",[]{
        auto model=Model::example("beam");model.setMemberLength("M1","4*a");Load c;c.type="moment";c.memberId="M1";c.t=.5;c.setComponent("mz",QString("C"));model.addLoad(c);auto r=solve(model,{0,0},{4,0});
        close(r.shearAt(1).evaluate({{"C",12},{"a",3}}),1);close(r.momentAt(2,false).evaluate({{"C",12},{"a",3}}),6);close(r.momentAt(2,true).evaluate({{"C",12},{"a",3}}),-6);
        for(double a:{.5,1.,3.})compare(r,{{"C",12},{"a",a}});
    });
    test("shared geometry and load parameter combine in mixed whole beam results",[]{
        auto model=Model::example("symbol_mixed");model.setMemberLength("M1","4*a");auto r=solve(model,{0,0},{4,0});
        for(double a:{.5,1.,3.})compare(r,{{"F",10},{"q",2},{"a",a}});
        compare(solve(model,{4,0},{0,0}),{{"F",-7},{"q",3},{"a",2}});compare(solve(model,{1,0},{3,0}),{{"F",8},{"q",-2},{"a",2.5}});
    });
    test("numeric point force still creates symbolic geometry results",[]{
        auto model=Model::example("shear_point");model.setMemberLength("M1","4*L");auto r=solve(model,{0,0},{4,0});
        require(r.variables==QStringList{"L"});require(r.momentAt(2).text()=="10*L");compare(r,{{"L",2}});
    });
    test("symbolic vertical cantilever and fixed reaction moment scale consistently",[]{
        auto model=Model::example("cantilever_v");model.setLengthParameter("a");model.loads[0].setComponent("fx",QString("F"));auto r=solve(model,{0,0},{0,4});
        require(r.momentAt(0).text()=="-4*F*a");compare(r,{{"F",10},{"a",2}});compare(solve(model,{0,4},{0,0}),{{"F",-10},{"a",2}});
    });
    test("symbolic common scale applies to hinged portal equilibrium",[]{
        auto model=Model::example("shear_portal");model.setLengthParameter("a");model.loads[0].setComponent("fy",QString("-F"));auto r=solve(model,{0,4},{6,4});
        require(r.momentAt(3,false).isZero()&&r.momentAt(3,true).isZero());compare(r,{{"F",10},{"a",2.5}});
    });
    test("symbolic length requires positive parameter values for all numeric views",[]{
        auto model=Model::example("symbol_mixed");model.setLengthParameter("a");auto r=solve(model);
        for(double a:{0.,-1.}){rejects([&]{r.combinedDiagram({{"F",10},{"q",2},{"a",a}});});rejects([&]{SymbolicSolver::substitute(model,{{"F",10},{"q",2},{"a",a}});});}
    });
    test("symbolic geometry survives save reopen split and member movement",[]{
        auto model=Model::example("symbol_uniform");model.setLengthParameter("a");const auto old=model.toJson();require(old["version"]==5);
        auto copy=Model::fromJson(old);require(copy.toJson()==old);copy.split("M1",{2,0});compare(solve(copy),{{"q",2},{"a",3}});
        copy.moveMember("M2",{0,1});require(copy.lengthParameter=="a");copy.validate();
    });
    test("F diagram retains F and the unassigned coefficient curve",[]{auto r=solve(Model::example("symbol_point"));require(r.components.size()==1);const auto&c=r.components.first();require(c.factor.text()=="F");close(c.coefficient.maxAbs,1.5);require((c.factor*Expression(c.coefficient.valueAt(3))).text()=="3*F/2");});
    test("uniform q diagram retains a quadratic coefficient interval",[]{auto r=solve(Model::example("symbol_uniform"));require(r.components.size()==1);const auto&c=r.components.first();require(c.factor.text()=="q");close(c.coefficient.valueAt(1.5),27./8);close(c.coefficient.maxAbs,4.5);});
    test("q a squared diagram keeps both sides of the moment jump",[]{auto r=solve(Model::example("symbol_couple"));require(r.components.size()==1);const auto&c=r.components.first();require(c.factor.text()=="a^2*q");require((c.factor*Expression(c.coefficient.valueAt(3,false))).text()=="a^2*q/2");require((c.factor*Expression(c.coefficient.valueAt(3,true))).text()=="-a^2*q/2");});
    test("proportional F and P loads share one exact symbolic shape",[]{auto m=Model::example("symbol_point");m.loads[0].setComponent("fy",QString("-(F+P)/2"));auto r=solve(m);require(r.components.size()==1);require(r.components[0].factor.text()=="F/2 + P/2");compare(r,{{"F",4},{"P",6}});compare(r,{{"F",4},{"P",-4}});});
    test("opposite proportional loads combine with the signed factor",[]{auto m=Model::example("symbol_point");auto load=m.loads[0];load.setComponent("fy",QString("P"));m.addLoad(load);auto r=solve(m);require(r.components.size()==1);require(r.components[0].factor.text()=="F - P");compare(r,{{"F",4},{"P",6}});});
    test("independent mixed load shapes remain separate instead of inventing parameter ratios",[]{auto r=solve(Model::example("symbol_mixed"));require(r.components.size()==3);compare(r,{{"F",10},{"q",2},{"a",3}});compare(r,{{"F",-2},{"q",7},{"a",.5}});});
    test("combined mixed diagram uses the complete force uniform load and couple response",[]{
        auto r=solve(Model::example("symbol_mixed"));auto values=QMap<QString,double>{{"F",10},{"q",2},{"a",3}};const auto all=r.combinedDiagram(values);
        close(all.shear.valueAt(2,false),10);close(all.shear.valueAt(2,true),10);close(all.shear.valueAt(3,false),8);close(all.shear.valueAt(3,true),-2);
        close(all.valueAt(2,false),24);close(all.valueAt(2,true),6);close(all.valueAt(3),15);close(all.maxAbs,24);
        require(r.momentAt(3).text().contains("F")&&r.momentAt(3).text().contains("q"));compare(r,values);
    });
    test("combined extrema and sign changes are recomputed after superposition",[]{
        auto m=Model::example("symbol_point");Load q;q.type="uniform";q.memberId="M1";q.setComponent("qy",QString("q"));m.addLoad(q);
        auto r=solve(m);const auto all=r.combinedDiagram({{"F",8},{"q",2}});
        close(all.valueAt(1),-1);close(all.valueAt(2),0);close(all.valueAt(3),3);close(all.valueAt(4),0);close(all.valueAt(5),-1);
        for(double s:{1.,2.,4.,5.}){bool present=false;for(const auto&at:all.stations)if(std::abs(at.s-s)<1e-8)present=true;require(present,"combined extremum or zero missing");}
        compare(r,{{"F",8},{"q",2}});compare(r,{{"F",-8},{"q",-2}});
    });
    test("combined reference changes preserve the original symbolic response and model",[]{
        auto r=solve(Model::example("symbol_mixed"));const auto before=r.activeModel.toJson();const auto formula=r.pieces.first().momentFormula().text();
        auto positive=r.combinedDiagram({{"F",10},{"q",2},{"a",3}});auto negative=r.combinedDiagram({{"F",-10},{"q",-2},{"a",3}});
        close(positive.valueAt(3),-negative.valueAt(3));require(r.activeModel.toJson()==before&&r.pieces.first().momentFormula().text()==formula);
        compare(r,{{"F",0},{"q",0},{"a",0}});
    });
    test("combined reversed and partial mixed queries agree with independent equilibrium solves",[]{
        auto m=Model::example("symbol_mixed");compare(solve(m,{6,0},{0,0}),{{"F",10},{"q",2},{"a",3}});compare(solve(m,{1,0},{5,0}),{{"F",10},{"q",2},{"a",3}});
    });
    test("combined references validate missing parameters and cancelled denominator domains",[]{
        auto m=Model::example("symbol_point");m.loads[0].setComponent("fy",QString("-F*a/a"));auto r=solve(m);
        rejects([&]{r.combinedDiagram({{"F",2},{"a",0}});});rejects([&]{r.combinedDiagram({{"F",2}});});rejects([&]{r.combinedDiagram({{"a",1}});});compare(r,{{"F",2},{"a",1}});
    });
    test("equal shear with different moment jumps does not merge different shapes",[]{auto m=Model::example("beam");for(double t:{1./3,2./3}){Load l;l.type="moment";l.memberId="M1";l.t=t;l.setComponent("mz",t<.5?QString("C"):QString("D"));m.addLoad(l);}auto r=solve(m);require(r.components.size()==2);compare(r,{{"C",3},{"D",7}});});
    test("zero symbolic bending and shear remain drawable",[]{auto m=Model::example("beam");Load l;l.type="point";l.memberId="M1";l.fy=0;l.setComponent("fx",QString("F"));m.addLoad(l);auto r=solve(m);require(r.components.size()==1);close(r.components[0].coefficient.maxAbs,0);close(r.components[0].coefficient.shear.maxAbs,0);compare(r,{{"F",10}});});
    test("component superposition survives reversed vertical queries",[]{auto m=Model::example("cantilever_v");m.loads[0].setComponent("fx",QString("F"));auto r=solve(m,{0,4},{0,0});require(r.components.size()==1);compare(r,{{"F",-2}});require((r.components[0].factor*Expression(r.components[0].coefficient.valueAt(4))).text()=="4*F");});
    test("parameters powers and decimal constants",[]{close(expr("q*a^2").evaluate({{"q",2},{"a",3}}),18);close(expr("0.25*F").evaluate({{"F",8}}),2);require(expr("q*a^2").variables()==QStringList({"a","q"}));});
    test("fractions print in a readable exact simple form",[]{require(expr("F/2").text()=="F/2");require((Expression(1./3)*expr("F")).text()=="F/3");require(expr("3*F/2").text()=="3*F/2");});
    test("unary minus has the conventional precedence relative to powers",[]{close(expr("-F^2").evaluate({{"F",3}}),-9);close(expr("(-F)^2").evaluate({{"F",3}}),9);close(expr("2*-F+4").evaluate({{"F",3}}),-2);});
    test("parentheses and polynomial multiplication combine like terms",[]{auto e=expr("(F+q)^2-F^2-q^2");close(e.evaluate({{"F",2},{"q",3}}),12);require(e.text()=="2*F*q");require(expr("F+2*F-F").text()=="2*F");});
    test("numeric expressions reduce without unknowns",[]{auto e=expr("2*(3+4)/7");require(e.isConstant());close(e.constantValue(),2);});
    test("negative integer powers and monomial denominators",[]{close(expr("F/(2*a^2)").evaluate({{"F",16},{"a",2}}),2);close(expr("a^(-2)").evaluate({{"a",2}}),.25);rejects([]{expr("F/a").evaluate({{"F",1},{"a",0}});});});
    test("cancelled denominators retain their nonzero-domain requirement",[]{auto e=expr("a/a");require(e.variables().contains("a"));close(e.evaluate({{"a",3}}),1);rejects([&]{e.evaluate({{"a",0}});});});
    test("unicode multiplication minus and squared notation",[]{close(expr(QString::fromUtf8("−q×a²÷2")).evaluate({{"q",2},{"a",3}}),-9);close(expr("q*a**2").evaluate({{"q",2},{"a",3}}),18);});
    test("implicit numerical multiplication and distinct parameter names",[]{close(expr("2F").evaluate({{"F",3}}),6);close(expr("2(F+q)").evaluate({{"F",3},{"q",2}}),10);require(expr("qa^2").variables()==QStringList({"qa"}));});
    test("scientific notation and small nonzero coefficients survive",[]{close(expr("1e-7*F").evaluate({{"F",1e7}}),1);auto e=expr("1e-20*F");require(!e.isZero());require(e.evaluate({{"F",2}})>0);require(expr(e.inputText()).evaluate({{"F",2}})>0);});
    test("parameter names are case sensitive and missing values are rejected",[]{close(expr("F-f").evaluate({{"F",4},{"f",1}}),3);rejects([]{expr("F+q").evaluate({{"F",4}});});});
    test("formatted expressions can be parsed and evaluated again",[]{for(const auto&s:QStringList{"F/2-q*a^2/6","(F+q)^3","F/(2*a^2)","0.123456789*F"}){auto e=expr(s);close(expr(e.inputText()).evaluate({{"F",2},{"q",3},{"a",4}}),e.evaluate({{"F",2},{"q",3},{"a",4}}));}});
    test("malformed input unsupported operations and zero division are explicit errors",[]{for(const auto&s:QStringList{"","F+","(F+q","F//2","F^q","F^1.5","F^9","1/0","F/(a+q)","0^0","nan","F;2","sqrt(F)"}){rejects([&]{expr(s);});}});
    test("expression expansion and nesting have bounded complexity",[]{rejects([]{expr(QString(513,'F'));});rejects([]{expr(QString(45,'(')+"F"+QString(45,')'));});rejects([]{expr("(a+b+c+d+e)^8");});});
    test("central F load yields F over two reactions and triangular moment",[]{auto r=solve(Model::example("symbol_point"));require(r.variables==QStringList({"F"}));require(r.reactions[0].fy.text()=="F/2");require(r.shearAt(1).text()=="F/2");require(r.shearAt(4).text()=="-F/2");require(r.momentAt(3).text()=="3*F/2");compare(r,{{"F",10}});compare(r,{{"F",-7}});});
    test("q load yields symbolic linear shear and quadratic moment",[]{auto r=solve(Model::example("symbol_uniform"));require(r.reactions[0].fy.text()=="3*q");close(r.momentAt(3).evaluate({{"q",2}}),9);close(r.momentAt(1.5).evaluate({{"q",2}}),6.75);for(const auto&p:r.pieces){close(p.momentFormula().evaluate({{"q",2},{"s",1.5}}),6.75);}compare(r,{{"q",2}});compare(r,{{"q",-1}});});
    test("q a squared couple preserves its symbolic moment jump",[]{auto r=solve(Model::example("symbol_couple"));auto values=QMap<QString,double>{{"q",3},{"a",2}};close(r.reactions[0].fy.evaluate(values),2);close(r.momentAt(3,false).evaluate(values),6);close(r.momentAt(3,true).evaluate(values),-6);require(r.momentAt(3,false).text().contains("a^2"));compare(r,values);});
    test("mixed symbols agree with independent numeric solves for varied assignments",[]{auto r=solve(Model::example("symbol_mixed"));for(const auto&values:QVector<QMap<QString,double>>{{{"F",10},{"q",2},{"a",3}},{{"F",-4},{"q",-1.5},{"a",2}},{{"F",0},{"q",0},{"a",0}},{{"F",1.2},{"q",.7},{"a",-2.3}}})compare(r,values);});
    test("numeric and symbolic loads superpose",[]{auto m=Model::example("symbol_point");Load load;load.type="moment";load.memberId="M1";load.t=.25;load.mz=12;m.addLoad(load);auto r=solve(m);compare(r,{{"F",10}});compare(r,{{"F",0}});});
    test("same parameter across different loads is collected consistently",[]{auto m=Model::example("beam");for(double t:{.25,.75}){Load l;l.memberId="M1";l.type="point";l.t=t;l.setComponent("fy",t<.5?QString("-F"):QString("F"));m.addLoad(l);}auto r=solve(m);require(r.reactions[0].fy.text()=="F/2");compare(r,{{"F",3}});});
    test("symbolic vertical cantilever and reverse query",[]{auto m=Model::example("cantilever_v");m.loads[0].setComponent("fx",QString("F"));auto r=solve(m,{0,0},{0,4});require(r.momentAt(0).text()=="-4*F");compare(r,{{"F",10}});auto reverse=solve(m,{0,4},{0,0});require(reverse.momentAt(4).text()=="4*F");compare(reverse,{{"F",-2}});});
    test("reversed symbolic couple swaps and negates moment limits",[]{auto m=Model::example("symbol_couple");auto r=solve(m,{6,0},{0,0});close(r.momentAt(3,false).evaluate({{"q",3},{"a",2}}),6);close(r.momentAt(3,true).evaluate({{"q",3},{"a",2}}),-6);compare(r,{{"q",3},{"a",2}});});
    test("subsegment query retains full structure reactions",[]{auto r=solve(Model::example("symbol_point"),{1,0},{5,0});require(r.momentAt(0).text()=="F/2");require(r.momentAt(2).text()=="3*F/2");compare(r,{{"F",10}});});
    test("partial and overlapping symbolic uniform loads",[]{auto m=Model::example("beam");Load a;a.type="uniform";a.memberId="M1";a.start=1./6;a.end=4./6;a.setComponent("qy",QString("-q"));m.addLoad(a);a.start=2./6;a.end=5./6;a.setComponent("qy",QString("-2*q"));m.addLoad(a);auto r=solve(m);compare(r,{{"q",3}});});
    test("symbolic L frame transfers moment around the corner",[]{Model m;m.addMember({0,0},{0,4});m.addMember({0,4},{6,4});m.setSupport("N1","fixed");Load l;l.type="point";l.nodeId="N3";l.setComponent("fy",QString("-F"));m.addLoad(l);auto r=solve(m,{0,0},{0,4});require(r.momentAt(0).text()=="-6*F");compare(r,{{"F",10}});});
    test("symbolic three hinged portal reactions and hinge moments",[]{auto m=Model::example("shear_portal");m.loads[0].setComponent("fy",QString("-F"));auto r=solve(m,{0,4},{6,4});require(r.momentAt(3,false).isZero());require(r.momentAt(3,true).isZero());compare(r,{{"F",10}});});
    test("inner hinge end couple remains an applied symbolic load",[]{auto m=Model::example("cantilever_h");m.loads.clear();auto hinge=m.split("M1",{3,0});m.toggleHinge(hinge);m.setSupport("N2","roller");Load l;l.type="moment";l.memberId="M1";l.t=1;l.setComponent("mz",QString("C"));m.addLoad(l);auto r=solve(m);require(r.momentAt(3,false).text()=="C");require(r.momentAt(3,true).isZero());compare(r,{{"C",12}});});
    test("disconnected unknown loads are excluded from this query",[]{auto m=Model::example("symbol_point");auto id=m.addMember({10,1},{12,2});Load l;l.type="point";l.memberId=id;l.setComponent("fy",QString("-G"));m.addLoad(l);auto r=solve(m);require(r.variables==QStringList({"F"}));compare(r,{{"F",10}});});
    test("zero assignments remove zero loads without invalidating the structure",[]{auto r=solve(Model::example("symbol_point"));auto m=SymbolicSolver::substitute(r.activeModel,{{"F",0}});require(m.loads.isEmpty());close(MomentSolver::calculate(m,{0,0},{6,0}).maxAbs,0);});
    test("division by unknowns is checked before numeric preview",[]{auto m=Model::example("symbol_point");m.loads[0].setComponent("fy",QString("-F/a"));auto r=solve(m);compare(r,{{"F",10},{"a",2}});rejects([&]{SymbolicSolver::substitute(r.activeModel,{{"F",10},{"a",0}});});});
    test("symbolic loads save as version four and retain expressions exactly",[]{auto m=Model::example("symbol_mixed");auto before=m.toJson();require(before["version"]==4);auto copy=Model::fromJson(before);require(copy.toJson()==before);require(copy.loads[2].componentText("mz")=="q*a^2");auto r=solve(copy);compare(r,{{"F",10},{"q",2},{"a",3}});require(m.toJson()==before);});
    test("legacy numeric saves remain version three",[]{require(Model::example("beam").toJson()["version"]==3);auto m=Model::example("beam");Load l;l.type="moment";l.memberId="M1";l.setComponent("mz",QString("2*(3+4)"));m.addLoad(l);require(m.toJson()["version"]==3);close(m.loads[0].mz,14);});
    test("old schema cannot silently read symbolic strings",[]{auto o=Model::example("symbol_point").toJson();o["version"]=3;rejects([&]{Model::fromJson(o);});});
    test("splitting members preserves symbolic load expressions and results",[]{auto m=Model::example("symbol_uniform");m.split("M1",{2,0});require(m.loads.size()==2);require(m.loads[0].componentText("qy")=="-q");require(m.loads[1].componentText("qy")=="-q");compare(solve(m),{{"q",2}});});
    test("numeric solver cannot silently treat unknowns as zero",[]{auto m=Model::example("symbol_point");rejects([&]{ShearSolver::calculate(m,{0,0},{6,0});});rejects([&]{m.resultant(m.loads[0]);});});
    test("geometry remains numeric and reserved coordinate symbol is rejected in loads",[]{auto m=Model::example("beam");Load l;l.type="point";l.memberId="M1";l.setComponent("fy",QString("s"));rejects([&]{m.addLoad(l);});auto o=m.toJson();auto nodes=o["nodes"].toArray();auto n=nodes[0].toObject();n["x"]="a";nodes[0]=n;o["nodes"]=nodes;rejects([&]{Model::fromJson(o);});});
    test("invalid symbolic structures still report mechanisms and indeterminacy",[]{Model m;m.addMember({0,0},{6,0});Load l;l.memberId="M1";l.type="point";l.setComponent("fy",QString("-F"));m.addLoad(l);rejects([&]{solve(m);});m.setSupport("N1","fixed");m.setSupport("N2","fixed");rejects([&]{solve(m);});});
    int failures=0;for(const auto&t:tests){try{t.second();std::cout<<"PASS "<<t.first.toStdString()<<'\n';}catch(const std::exception&e){++failures;std::cerr<<"FAIL "<<t.first.toStdString()<<": "<<e.what()<<'\n';}}
    std::cout<<tests.size()<<" symbolic tests, "<<failures<<" failures\n";return failures?1:0;
}
