#include "moment.h"
#include "staticsnumeric.h"
#include <QMap>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace {
constexpr double stationTol=1e-9,geometryTol=1e-6;
using Real=long double;
void check(bool yes,const QString& message){if(!yes)throw ModelError(message);}
struct MemberData {
    Member bar;
    QPointF unit;
    double length=0;
    MemberEndAction ends;
    QVector<const Load*> loads;
    bool forward=true;
};
Real momentAt(const MemberData&member,double x,bool after){
    // Positive M is the counterclockwise moment on the start-side cut face.
    // Native member distances avoid subtracting large global coordinates.
    const auto&ends=member.ends;
    const auto force=member.forward?ends.forceA:ends.forceB;
    const Real endpoint=member.forward?0:member.length;
    Real sum=member.forward?ends.momentA:ends.momentB;
    auto forceMoment=[&](Real nativeDistance,Real fx,Real fy){
        return (nativeDistance-x)*StaticsNumeric::sumProducts(Real(member.unit.x())*fy,-Real(member.unit.y())*fx);
    };
    sum+=forceMoment(endpoint,force.x(),force.y());
    for(const auto*load:member.loads){
        if(load->type=="uniform"){
            const double start=load->start*member.length,end=load->end*member.length;
            const double a=member.forward?start:std::max(x,start);
            const double b=member.forward?std::min(x,end):end;
            if(b>a)sum+=forceMoment((Real(a)+b)/2,Real(load->qx)*(b-a),Real(load->qy)*(b-a));
        }else{
            const double position=load->t*member.length;
            const bool included=member.forward?position<x-stationTol:position>x+stationTol;
            if(!included&&!(after&&std::abs(position-x)<=stationTol))continue;
            if(load->type=="moment")sum+=load->mz;
            else sum+=forceMoment(position,load->fx,load->fy);
        }
    }
    return -sum;
}
MomentPiece slice(const MomentPiece&piece,double a,double b){
    return {a,b,piece.valueAt(a),piece.valueAt(b),piece.slopeAt(a),piece.slopeAt(b),piece.memberId};
}
void appendSignPieces(QVector<MomentPiece>&out,const MomentPiece&piece){
    if(!((piece.m0<0&&piece.m1>0)||(piece.m0>0&&piece.m1<0))){out.push_back(piece);return;}
    double left=piece.s0,right=piece.s1;
    for(int i=0;i<64;++i){
        const double middle=left+(right-left)/2;
        if(middle==left||middle==right)break;
        const auto value=piece.valueAt(middle);
        if(value==0){left=right=middle;break;}
        if((value>0)==(piece.m0>0))left=middle;else right=middle;
    }
    const double zero=left+(right-left)/2;
    if(zero<=piece.s0+stationTol||zero>=piece.s1-stationTol){out.push_back(piece);return;}
    auto a=slice(piece,piece.s0,zero),b=slice(piece,zero,piece.s1);
    a.m1=0;b.m0=0;out.push_back(a);out.push_back(b);
}
}

double MomentPiece::valueAt(double s)const{
    if(s==s0)return m0;
    if(s==s1)return m1;
    const Real u=Real(s)-s0,length=Real(s1)-s0;
    return double(Real(m0)+u*(Real(slope0)+(Real(slope1)-slope0)*u/(2*length)));
}
double MomentPiece::slopeAt(double s)const{return slope0+(slope1-slope0)*(s-s0)/(s1-s0);}
double MomentResult::valueAt(double s,bool after)const{
    check(std::isfinite(s)&&s>=-stationTol&&s<=shear.length+stationTol,"弯矩查询位置超出起终点范围。");
    for(const auto&station:stations)if(std::abs(station.s-s)<=stationTol)return after?station.after:station.before;
    for(const auto&piece:pieces)if(s>=piece.s0&&s<=piece.s1)return piece.valueAt(s);
    throw ModelError("这个位置没有弯矩结果。");
}
MomentResult MomentSolver::calculate(const Model&model,QPointF start,QPointF end){return fromShear(model,ShearSolver::calculate(model,start,end));}
MomentResult MomentSolver::fromShear(const Model&model,ShearResult shear){
    check(!shear.pieces.isEmpty()&&shear.length>0,"没有有效的剪力与杆端力结果，不能计算弯矩。");
    MomentResult result;result.shear=std::move(shear);
    QMap<QString,MemberData> members;
    for(const auto&ends:result.shear.endActions){
        MemberData data;data.bar=model.member(ends.memberId);data.ends=ends;
        data.length=model.length(ends.memberId);data.unit=(model.node(data.bar.b).p-model.node(data.bar.a).p)/data.length;
        data.forward=QPointF::dotProduct(data.unit,result.shear.tangent)>0;
        for(const auto&load:model.loads)if(load.memberId==ends.memberId)data.loads.push_back(&load);
        members[ends.memberId]=data;
    }
    for(const auto&q:result.shear.pieces){
        check(members.contains(q.memberId),"弯矩计算缺少杆件端力。");
        const auto&member=members[q.memberId];
        const auto a=model.node(member.bar.a).p,b=model.node(member.bar.b).p;
        const double x0=Model::project(result.shear.start+result.shear.tangent*q.s0,a,b).t*member.length;
        const double x1=Model::project(result.shear.start+result.shear.tangent*q.s1,a,b).t*member.length;
        const double rate=std::abs((x1-x0)/(q.s1-q.s0));
        const double m0=double(momentAt(member,x0,true));
        const double slope0=q.q0*rate,slope1=q.q1*rate;
        const double m1=double(Real(m0)+(Real(slope0)+slope1)*(q.s1-q.s0)/2);
        MomentPiece piece{q.s0,q.s1,m0,m1,slope0,slope1,q.memberId};
        check(std::isfinite(m0)&&std::isfinite(m1),"弯矩结果包含非有限数值，未生成图形。");
        // Include stationary points even when they are extremely near a cut.
        if((slope0<0&&slope1>0)||(slope0>0&&slope1<0)){
            const double stationary=q.s0-(q.s1-q.s0)*slope0/(slope1-slope0);
            if(stationary>q.s0&&stationary<q.s1){appendSignPieces(result.pieces,slice(piece,q.s0,stationary));appendSignPieces(result.pieces,slice(piece,stationary,q.s1));continue;}
        }
        appendSignPieces(result.pieces,piece);
    }
    for(int i=0;i<=result.pieces.size();++i){
        const bool first=i==0,last=i==result.pieces.size();
        const double s=first?0:result.pieces[i-1].s1;
        const double before=first?result.pieces.first().m0:result.pieces[i-1].m1;
        const double after=last?before:result.pieces[i].m0;
        QStringList events;
        for(const auto&at:result.shear.stations)if(std::abs(at.s-s)<=stationTol&&!at.event.isEmpty())events<<at.event;
        if(before==0&&after==0)events<<"M=0";
        if(!first&&!last){
            const auto&prior=result.pieces[i-1];const auto&next=result.pieces[i];
            const double left=prior.slope1==0?prior.slope0:prior.slope1;
            const double right=next.slope0==0?next.slope1:next.slope0;
            if((left>=0&&right<=0)||(left<=0&&right>=0))if(left!=0||right!=0)events<<"弯矩极值候选";
        }
        const auto p=result.shear.start+result.shear.tangent*s;
        for(const auto&node:model.nodes)if(node.hinge&&std::abs(QPointF::dotProduct(node.p-p,result.shear.tangent))<=stationTol&&std::abs(QPointF::dotProduct(node.p-p,result.shear.normal))<=geometryTol)events<<"内铰";
        events.removeDuplicates();result.stations.push_back({s,before,after,events.join("；")});
        for(const auto value:{before,after})if(std::abs(value)>result.maxAbs){result.maxAbs=std::abs(value);result.peakS=s;result.peakValue=value;}
    }
    return result;
}
