#include "symbolic.h"
#include <QSet>
#include <algorithm>
#include <cmath>

namespace {
constexpr double tol=1e-9;
void check(bool value,const QString& message){if(!value)throw ModelError(message);}
struct WeightedResult {Expression weight;MomentResult result;};
QVector<double> signature(const MomentResult&r,const QVector<double>&cuts){
    QVector<double> values;
    for(int i=0;i<cuts.size();++i){const double s=cuts[i];
        values<<r.shear.valueAt(s,false)<<r.shear.valueAt(s,true)<<r.valueAt(s,false)<<r.valueAt(s,true);
        values<<r.shear.axialAt(s,false)<<r.shear.axialAt(s,true);
        if(i+1<cuts.size()){const double middle=s+(cuts[i+1]-s)/2;values<<r.shear.valueAt(middle)<<r.valueAt(middle)<<r.shear.axialAt(middle);}
    }return values;
}
bool proportional(const QVector<double>&a,const QVector<double>&b,double&ratio){
    int pivot=0;for(int i=1;i<a.size();++i)if(std::abs(a[i])>std::abs(a[pivot]))pivot=i;
    if(a[pivot]==0){ratio=1;return std::all_of(b.cbegin(),b.cend(),[](double value){return value==0;});}
    ratio=b[pivot]/a[pivot];if(!std::isfinite(ratio))return false;
    for(int i=0;i<a.size();++i){const double expected=ratio*a[i];
        if(std::abs(b[i]-expected)>1e-11*(std::abs(b[i])+std::abs(expected)))return false;
    }return true;
}
QString eventAt(const SymbolicResult&r,double s){
    QStringList events;if(s==0)events<<"起点";if(s==r.length)events<<"终点";
    for(const auto&boundary:r.boundaries)if(std::abs(boundary.s-s)<=tol)events<<boundary.label();
    const auto normal=QPointF(-r.tangent.y(),r.tangent.x());const auto p=r.start+r.tangent*s;
    auto near=[&](QPointF x){return std::abs(QPointF::dotProduct(x-p,r.tangent))<=tol&&std::abs(QPointF::dotProduct(x-p,normal))<=1e-6;};
    for(const auto&node:r.activeModel.nodes)if(node.hinge&&near(node.p))events<<"内铰";
    for(const auto&load:r.activeModel.loads){
        if(load.type=="uniform"){
            if(near(r.activeModel.pointAt(load.memberId,load.start)))events<<"均布起点 "+load.id;
            if(near(r.activeModel.pointAt(load.memberId,load.end)))events<<"均布终点 "+load.id;
        }else if(near(r.activeModel.position(load)))events<<(load.type=="moment"?"力偶 ":"集中力 ")+load.id;
    }
    events.removeDuplicates();return events.isEmpty()?QStringLiteral("分段参考点"):events.join("；");
}
}
Expression SymbolicPiece::shearAt(double s)const{return q0+qSlope*Expression(s-s0);}
Expression SymbolicPiece::axialAt(double s)const{return n0+nSlope*Expression(s-s0);}
Expression SymbolicPiece::axialFormula()const{return n0+nSlope*(Expression::variable("s")/distanceScale-Expression(s0));}
Expression SymbolicPiece::momentAt(double s)const{auto u=Expression(s-s0);return m0+mSlope*u+mCurve*u*u;}
Expression SymbolicPiece::shearFormula()const{return q0+qSlope*(Expression::variable("s")/distanceScale-Expression(s0));}
Expression SymbolicPiece::momentFormula()const{auto u=Expression::variable("s")/distanceScale-Expression(s0);return m0+mSlope*u+mCurve*u*u;}
Expression SymbolicResult::shearAt(double s,bool after)const{
    check(std::isfinite(s)&&s>=-tol&&s<=length+tol,"截面距离超出查询范围。");
    for(const auto&at:stations)if(std::abs(s-at.s)<=tol)return after?at.qAfter:at.qBefore;
    for(const auto&part:pieces)if(s>=part.s0&&s<=part.s1)return part.shearAt(s);
    throw ModelError("这个位置没有剪力结果。");
}
Expression SymbolicResult::momentAt(double s,bool after)const{
    check(std::isfinite(s)&&s>=-tol&&s<=length+tol,"截面距离超出查询范围。");
    for(const auto&at:stations)if(std::abs(s-at.s)<=tol)return after?at.mAfter:at.mBefore;
    for(const auto&part:pieces)if(s>=part.s0&&s<=part.s1)return part.momentAt(s);
    throw ModelError("这个位置没有弯矩结果。");
}
Expression SymbolicResult::axialAt(double s,bool after)const{
    check(std::isfinite(s)&&s>=-tol&&s<=length+tol,"截面距离超出查询范围。");
    for(const auto&at:stations)if(std::abs(s-at.s)<=tol)return after?at.nAfter:at.nBefore;
    for(const auto&part:pieces)if(s>=part.s0&&s<=part.s1)return part.axialAt(s);
    throw ModelError("这个位置没有轴力结果。");
}
MomentResult SymbolicResult::combinedDiagram(const QMap<QString,double>&values)const{
    check(length>0&&!pieces.isEmpty(),"没有可叠加的符号内力结果。");
    activeModel.evaluatedLengthScale(values);
    // Validate all load domains, including cancelled denominators and axial loads
    // which may disappear from the shear/moment expressions.
    for(const auto&load:activeModel.loads)for(const auto&key:load.componentKeys()){
        const double value=load.expression(key).evaluate(values);
        check(std::abs(value)<=1e9,"参考值对应的荷载分量绝对值不能超过 10⁹。");
    }
    MomentResult result;auto&shear=result.shear;
    shear.start=start;shear.end=end;shear.tangent=tangent;
    shear.normal=QPointF(-tangent.y(),tangent.x());shear.length=length;shear.componentMembers=componentMembers;
    shear.spans=spans;shear.boundaries=boundaries;
    auto slice=[](const MomentPiece&p,double a,double b){return MomentPiece{a,b,p.valueAt(a),p.valueAt(b),p.slopeAt(a),p.slopeAt(b),p.memberId};};
    auto appendMoment=[&](const MomentPiece&p){
        if((p.m0<0&&p.m1>0)||(p.m0>0&&p.m1<0)){
            double a=p.s0,b=p.s1;
            for(int i=0;i<64;++i){const double middle=a+(b-a)/2;if(middle==a||middle==b)break;
                const double v=p.valueAt(middle);if(v==0){a=b=middle;break;}
                if((v>0)==(p.m0>0))a=middle;else b=middle;}
            const double zero=a+(b-a)/2;
            if(zero>p.s0&&zero<p.s1){auto left=slice(p,p.s0,zero),right=slice(p,zero,p.s1);left.m1=right.m0=0;result.pieces<<left<<right;return;}
        }
        result.pieces.push_back(p);
    };
    for(const auto&p:pieces){
        const double n0=p.axialAt(p.s0).evaluate(values),n1=p.axialAt(p.s1).evaluate(values);
        if((n0<0&&n1>0)||(n0>0&&n1<0)){
            const double zero=p.s0+(p.s1-p.s0)*(n0/(n0-n1));
            if(zero>p.s0&&zero<p.s1){shear.axialPieces.push_back({p.s0,zero,n0,0,p.memberId});shear.axialPieces.push_back({zero,p.s1,0,n1,p.memberId});}
            else shear.axialPieces.push_back({p.s0,p.s1,n0,n1,p.memberId});
        }else shear.axialPieces.push_back({p.s0,p.s1,n0,n1,p.memberId});
        const double q0=p.shearAt(p.s0).evaluate(values),q1=p.shearAt(p.s1).evaluate(values);
        if((q0<0&&q1>0)||(q0>0&&q1<0)){
            const double zero=p.s0+(p.s1-p.s0)*(q0/(q0-q1));
            if(zero>p.s0&&zero<p.s1){shear.pieces.push_back({p.s0,zero,q0,0,p.memberId});shear.pieces.push_back({zero,p.s1,0,q1,p.memberId});}
            else shear.pieces.push_back({p.s0,p.s1,q0,q1,p.memberId});
        }else shear.pieces.push_back({p.s0,p.s1,q0,q1,p.memberId});
        const double m0=p.momentAt(p.s0).evaluate(values),m1=p.momentAt(p.s1).evaluate(values);
        const double d0=p.mSlope.evaluate(values),d1=(p.mSlope+p.mCurve*Expression(2*(p.s1-p.s0))).evaluate(values);
        const MomentPiece numeric{p.s0,p.s1,m0,m1,d0,d1,p.memberId};
        if((d0<0&&d1>0)||(d0>0&&d1<0)){
            const double peak=p.s0+(p.s1-p.s0)*(d0/(d0-d1));
            if(peak>p.s0&&peak<p.s1){appendMoment(slice(numeric,p.s0,peak));appendMoment(slice(numeric,peak,p.s1));continue;}
        }
        appendMoment(numeric);
    }
    auto event=[&](double s){for(const auto&at:stations)if(std::abs(s-at.s)<=tol)return at.event;return QStringLiteral("参考值下的零点或极值");};
    for(int i=0;i<=shear.axialPieces.size();++i){
        const bool first=i==0,last=i==shear.axialPieces.size();const double s=first?0:shear.axialPieces[i-1].s1;
        const double before=first?shear.axialPieces.first().q0:shear.axialPieces[i-1].q1,after=last?before:shear.axialPieces[i].q0;
        shear.axialStations.push_back({s,before,after,event(s)});shear.maxAbsAxial=std::max({shear.maxAbsAxial,std::abs(before),std::abs(after)});
    }
    for(int i=0;i<=shear.pieces.size();++i){
        const bool first=i==0,last=i==shear.pieces.size();const double s=first?0:shear.pieces[i-1].s1;
        const double before=first?shear.pieces.first().q0:shear.pieces[i-1].q1,after=last?before:shear.pieces[i].q0;
        shear.stations.push_back({s,before,after,event(s)});shear.maxAbs=std::max({shear.maxAbs,std::abs(before),std::abs(after)});
    }
    for(int i=0;i<=result.pieces.size();++i){
        const bool first=i==0,last=i==result.pieces.size();const double s=first?0:result.pieces[i-1].s1;
        const double before=first?result.pieces.first().m0:result.pieces[i-1].m1,after=last?before:result.pieces[i].m0;
        result.stations.push_back({s,before,after,event(s)});
        for(double v:{before,after})if(std::abs(v)>result.maxAbs){result.maxAbs=std::abs(v);result.peakS=s;result.peakValue=v;}
    }
    for(const auto&r:reactions)shear.reactions.push_back({r.nodeId,r.position,{r.fx.evaluate(values),r.fy.evaluate(values)},r.mz.evaluate(values)});
    for(const auto&e:endActions)shear.endActions.push_back({e.memberId,{e.ax.evaluate(values),e.ay.evaluate(values)},{e.bx.evaluate(values),e.by.evaluate(values)},e.ma.evaluate(values),e.mb.evaluate(values)});
    return result;
}
Model SymbolicSolver::substitute(const Model&model,const QMap<QString,double>&values){
    Model result=model;result.loads.clear();
    const double geometryScale=model.evaluatedLengthScale(values);result.lengthParameter.clear();
    for(auto&node:result.nodes)node.p*=geometryScale;
    for(const auto&load:model.loads){Load numeric=load;numeric.expressions.clear();bool nonzero=false;
        for(const auto&key:load.componentKeys()){const auto value=load.expression(key).evaluate(values);check(std::abs(value)<=1e9,"代入后的荷载分量绝对值不能超过 10⁹。");numeric.setComponent(key,value);nonzero|=value!=0;}
        if(nonzero)result.loads.push_back(numeric);
    }result.validate();return result;
}
SymbolicResult SymbolicSolver::calculate(const Model&model,QPointF start,QPointF end){
    if(!model.lengthParameter.isEmpty()){
        model.validate();Model normalized=model;normalized.lengthParameter.clear();
        const auto scale=model.lengthScale();
        // Uniform intensity integrates over a times the reference length;
        // a free couple becomes C/a in the reference equilibrium equations.
        for(auto&load:normalized.loads)if(load.type!="point")for(const auto&key:load.componentKeys()){
            const auto source=load.componentText(key);
            load.setComponent(key,QString("(%1)%2%3").arg(source,load.type=="uniform"?"*":"/",model.lengthParameter));
        }
        auto result=calculate(normalized,start,end);QSet<QString> active;
        for(const auto&load:result.activeModel.loads)active.insert(load.id);
        result.activeModel=model;result.activeModel.loads.clear();
        for(const auto&load:model.loads)if(active.contains(load.id))result.activeModel.loads.push_back(load);
        result.distanceScale=scale;
        if(!result.variables.contains(model.lengthParameter))result.variables<<model.lengthParameter;
        result.variables.sort();check(result.variables.size()<=24,"一次符号计算最多支持 24 个参数。");
        for(auto&piece:result.pieces){piece.distanceScale=scale;piece.m0=piece.m0*scale;piece.mSlope=piece.mSlope*scale;piece.mCurve=piece.mCurve*scale;}
        for(auto&at:result.stations){at.mBefore=at.mBefore*scale;at.mAfter=at.mAfter*scale;}
        for(auto&reaction:result.reactions)reaction.mz=reaction.mz*scale;
        for(auto&ends:result.endActions){ends.ma=ends.ma*scale;ends.mb=ends.mb*scale;}
        for(auto&component:result.components)component.momentScale=component.momentScale*scale;
        return result;
    }
    model.validate();Model zero=model;zero.loads.clear();const auto base=ShearSolver::calculate(zero,start,end);
    SymbolicResult result;result.start=base.start;result.end=base.end;result.tangent=base.tangent;result.length=base.length;result.componentMembers=base.componentMembers;
    result.spans=base.spans;result.boundaries=base.boundaries;
    QSet<QString> memberIds,nodeIds;
    for(const auto&ends:base.endActions){memberIds.insert(ends.memberId);const auto&bar=model.member(ends.memberId);nodeIds.insert(bar.a);nodeIds.insert(bar.b);}
    result.activeModel=zero;
    std::map<Expression::Monomial,bool> monomials;QSet<QString> variables;
    for(const auto&load:model.loads)if(memberIds.contains(load.memberId)||nodeIds.contains(load.nodeId)){
        result.activeModel.loads.push_back(load);
        for(const auto&key:load.componentKeys()){const auto expression=load.expression(key);for(const auto&name:expression.variables())variables.insert(name);for(const auto&term:expression.terms())monomials[term.first]=true;}
    }
    result.variables=variables.values();result.variables.sort();
    check(result.variables.size()<=24&&monomials.size()<=32,"一次符号计算最多支持 24 个参数、32 个独立参数项，请简化荷载表达式。");
    QVector<WeightedResult> cases;
    for(const auto&monomial:monomials){
        long double scale=0;
        for(const auto&load:result.activeModel.loads)for(const auto&key:load.componentKeys()){const auto expr=load.expression(key);const auto it=expr.terms().find(monomial.first);if(it!=expr.terms().end())scale=std::max(scale,std::abs(it->second));}
        check(scale>0,"符号荷载分解失败。");Model unit=zero;
        for(const auto&load:result.activeModel.loads){Load numeric=load;numeric.expressions.clear();bool nonzero=false;
            for(const auto&key:load.componentKeys()){const auto expr=load.expression(key);const auto it=expr.terms().find(monomial.first);const double value=it==expr.terms().end()?0:double(it->second/scale);numeric.setComponent(key,value);nonzero|=value!=0;}
            if(nonzero)unit.loads.push_back(numeric);
        }
        cases.push_back({Expression::term(monomial.first,scale),MomentSolver::calculate(unit,start,end)});
    }
    if(cases.isEmpty())cases.push_back({Expression(0),MomentSolver::fromShear(zero,base)});
    QVector<double> cuts{0,result.length};
    for(const auto&item:cases)for(const auto&piece:item.result.pieces){cuts<<piece.s0<<piece.s1;}
    for(const auto&item:cases)for(const auto&piece:item.result.shear.axialPieces){cuts<<piece.s0<<piece.s1;}
    std::sort(cuts.begin(),cuts.end());cuts.erase(std::unique(cuts.begin(),cuts.end(),[](double a,double b){return std::abs(a-b)<=tol;}),cuts.end());
    QVector<QVector<double>> signatures;
    for(const auto&item:cases){const auto values=signature(item.result,cuts);bool merged=false;
        for(int i=0;i<result.components.size();++i){double ratio=0;if(!proportional(signatures[i],values,ratio))continue;
            result.components[i].factor=result.components[i].factor+item.weight*Expression(ratio);merged=true;break;}
        if(!merged){signatures.push_back(values);result.components.push_back({item.weight,item.result});}
    }
    for(int i=0;i+1<cuts.size();++i){
        const double a=cuts[i],b=cuts[i+1],middle=a+(b-a)/2;SymbolicPiece part;part.s0=a;part.s1=b;
        for(const auto&item:cases){
            const MomentPiece* source=nullptr;for(const auto&p:item.result.pieces)if(middle>=p.s0&&middle<=p.s1){source=&p;break;}
            check(source,"符号结果的杆段划分不完整。");part.memberId=source->memberId;
            const auto&shear=item.result.shear;
            const double q0=shear.valueAt(a,true),q1=shear.valueAt(b,false);
            part.q0=part.q0+item.weight*Expression(q0);part.qSlope=part.qSlope+item.weight*Expression((q1-q0)/(b-a));
            const double n0=shear.axialAt(a,true),n1=shear.axialAt(b,false);
            part.n0=part.n0+item.weight*Expression(n0);part.nSlope=part.nSlope+item.weight*Expression((n1-n0)/(b-a));
            part.m0=part.m0+item.weight*Expression(source->valueAt(a));part.mSlope=part.mSlope+item.weight*Expression(source->slopeAt(a));
            part.mCurve=part.mCurve+item.weight*Expression((source->slope1-source->slope0)/(source->s1-source->s0)/2);
        }result.pieces.push_back(std::move(part));
    }
    for(int i=0;i<=result.pieces.size();++i){const bool first=i==0,last=i==result.pieces.size();
        const auto&left=first?result.pieces.first():result.pieces[i-1];const auto&right=last?result.pieces.last():result.pieces[i];
        const double s=first?0:left.s1;
        result.stations.push_back({s,left.shearAt(s),right.shearAt(s),left.momentAt(s),right.momentAt(s),eventAt(result,s),left.axialAt(s),right.axialAt(s)});
    }
    for(int i=0;i<base.endActions.size();++i){SymbolicEndAction ends;ends.memberId=base.endActions[i].memberId;
        for(const auto&item:cases){const auto&e=item.result.shear.endActions[i];check(e.memberId==ends.memberId,"杆端作用顺序不一致。");
            ends.ax=ends.ax+item.weight*Expression(e.forceA.x());ends.ay=ends.ay+item.weight*Expression(e.forceA.y());ends.ma=ends.ma+item.weight*Expression(e.momentA);
            ends.bx=ends.bx+item.weight*Expression(e.forceB.x());ends.by=ends.by+item.weight*Expression(e.forceB.y());ends.mb=ends.mb+item.weight*Expression(e.momentB);
        }result.endActions.push_back(std::move(ends));
    }
    for(int i=0;i<base.reactions.size();++i){SymbolicReaction reaction;reaction.nodeId=base.reactions[i].nodeId;reaction.position=base.reactions[i].position;
        for(const auto&item:cases){const auto&r=item.result.shear.reactions[i];check(r.nodeId==reaction.nodeId,"支座反力顺序不一致。");reaction.fx=reaction.fx+item.weight*Expression(r.force.x());reaction.fy=reaction.fy+item.weight*Expression(r.force.y());reaction.mz=reaction.mz+item.weight*Expression(r.moment);}
        result.reactions.push_back(std::move(reaction));
    }return result;
}
