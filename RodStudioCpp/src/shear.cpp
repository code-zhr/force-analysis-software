#include "shear.h"
#include "staticsnumeric.h"
#include <QMap>
#include <QSet>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
constexpr double geometryTol=1e-6,stationTol=1e-9;
using Real=long double;
using Matrix=std::vector<std::vector<Real>>;
struct PathPart { QString id; double lo,hi,x0,x1; bool forward; };
struct Body {
    Member bar;
    QPointF d;
    Real fx=0,fy=0,moment=0,k=0;
    QVector<const Load*> loads;
};
struct NodeRows { int x=-1,y=-1,m=-1; };
struct ReactionCols { int x=-1,y=-1,m=-1; };
void check(bool condition,const QString& message){if(!condition)throw ModelError(message);}

std::vector<Real> solve(Matrix a,const std::vector<Real>& rhs){
    const int rows=int(a.size()),cols=int(a.front().size());
    const Matrix original=a;
    std::vector<Real> columnScale(cols,1);
    for(int r=0;r<rows;++r){
        Real scale=0;for(const auto v:a[r])scale=std::max(scale,std::abs(v));
        if(scale==0)scale=1;
        for(auto&v:a[r])v/=scale;
        a[r].push_back(rhs[r]/scale);
    }
    for(int c=0;c<cols;++c){
        Real scale=0;for(int r=0;r<rows;++r)scale=std::max(scale,std::abs(a[r][c]));
        if(scale==0)scale=1;
        columnScale[c]=scale;for(int r=0;r<rows;++r)a[r][c]/=scale;
    }
    std::vector<int> pivots;
    int rank=0;
    for(int c=0;c<cols&&rank<rows;++c){
        int best=rank;
        for(int r=rank+1;r<rows;++r)if(std::abs(a[r][c])>std::abs(a[best][c]))best=r;
        if(std::abs(a[best][c])<1e-12L)continue;
        std::swap(a[rank],a[best]);
        const Real pivot=a[rank][c];
        for(int j=c;j<=cols;++j)a[rank][j]/=pivot;
        for(int r=0;r<rows;++r){
            if(r==rank)continue;
            const Real factor=a[r][c];
            if(factor==0)continue;
            a[r][c]=0;for(int j=c+1;j<=cols;++j)a[r][j]-=factor*a[rank][j];
        }
        pivots.push_back(c);++rank;
    }
    check(rank==rows,"目标杆所在结构约束不足、存在机构或几何退化，不能稳定求出内力。请检查支座、内铰和连接；活动铰支座当前只约束全局 Y 方向。");
    check(rank==cols,"目标杆所在结构属于超静定结构，仅靠静力平衡不能唯一确定内力；本版暂不支持需要 EA、EI 等刚度参数的计算。");
    std::vector<Real> solution(cols);
    for(int r=0;r<rank;++r)solution[pivots[r]]=a[r][cols]/columnScale[pivots[r]];
    for(int r=0;r<rows;++r){
        Real value=-rhs[r],scale=std::abs(rhs[r]);
        for(int c=0;c<cols;++c){value+=original[r][c]*solution[c];scale+=std::abs(original[r][c]*solution[c]);}
        check(std::abs(value)<=1e-8L*(1+scale),"平衡方程数值误差过大，未生成内力图。请检查模型尺寸与约束。");
    }
    for(auto x:solution)check(std::isfinite(double(x)),"计算得到非有限数值，未生成内力图。");
    return solution;
}

QVector<PathPart> queryPath(const Model&m,QPointF a,QPointF t,double length){
    QVector<PathPart> path;
    const QPointF normal(-t.y(),t.x());
    for(const auto&member:m.members){
        const auto p=m.node(member.a).p,q=m.node(member.b).p;
        // Both endpoints must lie on the queried line. This works for every
        // orientation and does not approximate a shallow slope as horizontal.
        if(std::abs(QPointF::dotProduct(p-a,normal))>geometryTol||std::abs(QPointF::dotProduct(q-a,normal))>geometryTol)continue;
        const double sp=QPointF::dotProduct(p-a,t),sq=QPointF::dotProduct(q-a,t);
        double lo=std::max(0.,std::min(sp,sq)),hi=std::min(length,std::max(sp,sq));
        if(hi-lo<=stationTol)continue;
        if(lo<geometryTol)lo=0;
        if(length-hi<geometryTol)hi=length;
        const double len=m.length(member.id);
        const double x0=Model::project(a+t*lo,p,q).t*len,x1=Model::project(a+t*hi,p,q).t*len;
        path.push_back({member.id,lo,hi,x0,x1,x1>x0});
    }
    std::sort(path.begin(),path.end(),[](const PathPart&a,const PathPart&b){return a.lo<b.lo;});
    double cursor=0;
    const QString missing="输入起点和终点之间没有连续的共线杆件。支持水平、竖直和斜杆；请检查坐标与端点连接，转角处请分别查询各杆。";
    QString priorExit;
    for(const auto&part:path){
        check(std::abs(part.lo-cursor)<=geometryTol,missing);
        const auto&bar=m.member(part.id);
        const auto entry=part.forward?bar.a:bar.b,exit=part.forward?bar.b:bar.a;
        check(priorExit.isEmpty()||entry==priorExit,"查询杆段在交界处没有共享节点，不能作为实际连通的整段计算。");
        priorExit=exit;
        cursor=part.hi;
    }
    check(!path.isEmpty()&&std::abs(cursor-length)<=geometryTol,missing);
    return path;
}

double shearAt(const Model&m,const Body&body,const MemberEndAction&ends,const PathPart&part,QPointF normal,double x,bool after){
    Real fx=part.forward?ends.forceA.x():ends.forceB.x();
    Real fy=part.forward?ends.forceA.y():ends.forceB.y();
    const double length=m.length(body.bar.id);
    for(const auto*l:body.loads){
        if(l->type=="moment")continue;
        if(l->type=="point"){
            const double position=l->t*length;
            const bool included=part.forward?position<x-stationTol:position>x+stationTol;
            if(included||(after&&std::abs(position-x)<=stationTol)){fx+=l->fx;fy+=l->fy;}
        }else{
            const double from=l->start*length,to=l->end*length;
            const double loaded=part.forward?std::clamp(x-from,0.,to-from):std::clamp(to-x,0.,to-from);
            fx+=Real(l->qx)*loaded;fy+=Real(l->qy)*loaded;
        }
    }
    return double(StaticsNumeric::sumProducts(fx*normal.x(),fy*normal.y()));
}
}

double ShearResult::valueAt(double s,bool after)const{
    check(std::isfinite(s)&&s>=-stationTol&&s<=length+stationTol,"剪力查询位置超出起终点范围。");
    for(const auto&station:stations)if(std::abs(station.s-s)<=stationTol)return after?station.after:station.before;
    for(const auto&piece:pieces)if(s>=piece.s0&&s<=piece.s1)return piece.q0+(piece.q1-piece.q0)*(s-piece.s0)/(piece.s1-piece.s0);
    throw ModelError("这个位置没有剪力结果。");
}

ShearResult ShearResult::axialDiagram()const{
    auto result=*this;result.pieces=axialPieces;result.stations=axialStations;result.maxAbs=maxAbsAxial;return result;
}
double ShearResult::axialAt(double s,bool after)const{
    check(std::isfinite(s)&&s>=-stationTol&&s<=length+stationTol,"轴力查询位置超出起终点范围。");
    for(const auto&station:axialStations)if(std::abs(station.s-s)<=stationTol)return after?station.after:station.before;
    for(const auto&piece:axialPieces)if(s>=piece.s0&&s<=piece.s1)return piece.q0+(piece.q1-piece.q0)*(s-piece.s0)/(piece.s1-piece.s0);
    throw ModelError("这个位置没有轴力结果。");
}

ShearResult ShearSolver::calculate(const Model&m,QPointF start,QPointF end){
    m.validate();
    check(!m.hasSymbols(),"模型含符号荷载，请先生成符号结果，或给参数赋值后再生成数值图。");
    for(const double x:{start.x(),start.y(),end.x(),end.y()})check(std::isfinite(x)&&std::abs(x)<=10000,"起终点坐标必须为 ±10000 m 范围内的有限数值。");
    const auto delta=end-start;const double length=Model::distance(start,end);
    check(length>=.001,"起点与终点至少相距 0.001 m。");
    // s is true distance along the queried member, not its X/Y projection.
    const QPointF tangent=delta/length;
    const QPointF normal(-tangent.y(),tangent.x());
    const auto path=queryPath(m,start,tangent,length);
    QSet<QString> nodeIds;nodeIds.insert(m.member(path.first().id).a);
    bool changed=true;
    while(changed){changed=false;for(const auto&bar:m.members)if(nodeIds.contains(bar.a)||nodeIds.contains(bar.b)){
        if(!nodeIds.contains(bar.a)){nodeIds.insert(bar.a);changed=true;}
        if(!nodeIds.contains(bar.b)){nodeIds.insert(bar.b);changed=true;}
    }}
    QVector<Body> bodies;QMap<QString,int> bodyIndex;
    for(const auto&bar:m.members)if(nodeIds.contains(bar.a)){
        const QPointF d=m.node(bar.b).p-m.node(bar.a).p;
        Body body;body.bar=bar;body.d=d;
        for(const auto&load:m.loads)if(load.memberId==bar.id){
            body.loads.push_back(&load);
            const auto force=m.resultant(load);
            body.fx+=force.fx;body.fy+=force.fy;
            const Real fraction=load.type=="uniform"?(load.start+load.end)/2:load.t;
            body.moment+=Real(d.x())*fraction*force.fy-Real(d.y())*fraction*force.fx+force.mz;
        }
        body.k=Real(d.x())*body.fy-Real(d.y())*body.fx-body.moment;
        bodyIndex[bar.id]=int(bodies.size());bodies.push_back(body);
    }
    check(bodies.size()<=80,"本版单次最多计算 80 根杆件的连通结构，请缩小模型后再计算。");
    for(const auto&part:path)check(bodyIndex.contains(part.id),"这段几何线条没有实际连通，请检查端点连接。");

    QMap<QString,NodeRows> nodeRows;QMap<QString,int> releaseRows;
    QMap<QString,ReactionCols> reactions;
    int rowCount=0,colCount=int(bodies.size())*3;
    for(const auto&node:m.nodes)if(nodeIds.contains(node.id)){
        NodeRows rows;rows.x=rowCount++;rows.y=rowCount++;if(!node.hinge)rows.m=rowCount++;
        nodeRows[node.id]=rows;
        if(node.hinge)for(const auto&body:bodies)if(body.bar.a==node.id||body.bar.b==node.id)releaseRows[body.bar.id+":"+node.id]=rowCount++;
        ReactionCols cols;
        if(node.support=="pin"||node.support=="fixed")cols.x=colCount++;
        if(!node.support.isEmpty())cols.y=colCount++;
        if(node.support=="fixed")cols.m=colCount++;
        reactions[node.id]=cols;
    }
    Matrix matrix(rowCount,std::vector<Real>(colCount));std::vector<Real> rhs(rowCount);
    for(const auto&load:m.loads)if(!load.nodeId.isEmpty()&&nodeIds.contains(load.nodeId)){
        const auto rows=nodeRows.value(load.nodeId);const auto force=m.resultant(load);
        rhs[rows.x]+=force.fx;rhs[rows.y]+=force.fy;if(rows.m>=0)rhs[rows.m]+=force.mz;
    }
    for(int i=0;i<bodies.size();++i){
        const auto&body=bodies[i];const int c=i*3;
        const auto a=nodeRows.value(body.bar.a),b=nodeRows.value(body.bar.b);
        matrix[a.x][c]+=1;matrix[a.y][c+1]+=1;
        matrix[b.x][c]-=1;matrix[b.y][c+1]-=1;
        rhs[b.x]+=body.fx;rhs[b.y]+=body.fy;
        const int am=a.m>=0?a.m:releaseRows.value(body.bar.id+":"+body.bar.a);
        const int bm=b.m>=0?b.m:releaseRows.value(body.bar.id+":"+body.bar.b);
        matrix[am][c+2]+=1;
        matrix[bm][c]-=body.d.y();matrix[bm][c+1]+=body.d.x();matrix[bm][c+2]-=1;
        rhs[bm]-=body.k;
    }
    for(auto it=reactions.cbegin();it!=reactions.cend();++it){
        const auto rows=nodeRows.value(it.key());const auto cols=it.value();
        if(cols.x>=0)matrix[rows.x][cols.x]-=1;
        if(cols.y>=0)matrix[rows.y][cols.y]-=1;
        if(cols.m>=0)matrix[rows.m][cols.m]-=1;
    }
    const auto solution=solve(matrix,rhs);
    ShearResult result;result.start=start;result.end=end;result.tangent=tangent;result.normal=normal;result.length=length;result.componentMembers=int(bodies.size());
    for(int i=0;i<path.size();++i){
        const auto&part=path[i];result.spans.push_back({part.lo,part.hi,part.id});
        if(i==0)continue;
        const auto&left=m.member(path[i-1].id);const auto&right=m.member(part.id);
        for(const auto&id:{left.a,left.b})if(id==right.a||id==right.b){
            result.boundaries.push_back({part.lo,id,m.node(id).hinge});break;
        }
    }
    for(int i=0;i<bodies.size();++i){
        const auto&body=bodies[i];const Real ax=solution[i*3],ay=solution[i*3+1],ma=solution[i*3+2];
        const Real bx=-ax-body.fx,by=-ay-body.fy,mb=-Real(body.d.y())*ax+Real(body.d.x())*ay-ma+body.k;
        result.endActions.push_back({body.bar.id,{double(ax),double(ay)},{double(bx),double(by)},double(ma),double(mb)});
    }
    for(const auto&node:m.nodes)if(nodeIds.contains(node.id)&&!node.support.isEmpty()){
        const auto cols=reactions.value(node.id);
        result.reactions.push_back({node.id,node.p,{cols.x<0?0:double(solution[cols.x]),cols.y<0?0:double(solution[cols.y])},cols.m<0?0:double(solution[cols.m])});
    }
    for(const auto&part:path){
        const auto&body=bodies[bodyIndex.value(part.id)];const auto&ends=result.endActions[bodyIndex.value(part.id)];
        QVector<double> cuts{part.lo,part.hi};
        const double memberLength=m.length(part.id);
        for(const auto*l:body.loads){
            QVector<double> fractions=l->type=="uniform"?QVector<double>{l->start,l->end}:QVector<double>{l->t};
            for(auto fraction:fractions){
                const double s=QPointF::dotProduct(m.pointAt(part.id,fraction)-start,tangent);
                if(s>part.lo+stationTol&&s<part.hi-stationTol)cuts.push_back(s);
            }
        }
        std::sort(cuts.begin(),cuts.end());cuts.erase(std::unique(cuts.begin(),cuts.end(),[](double a,double b){return std::abs(a-b)<=stationTol;}),cuts.end());
        auto nativeX=[&](double s){return std::clamp(part.x0+(part.x1-part.x0)*(s-part.lo)/(part.hi-part.lo),0.,memberLength);};
        for(int i=1;i<cuts.size();++i){
            const double s0=cuts[i-1],s1=cuts[i];
            auto append=[&](QVector<ShearPiece>&pieces,QPointF projection){
                const double q0=shearAt(m,body,ends,part,projection,nativeX(s0),true),q1=shearAt(m,body,ends,part,projection,nativeX(s1),false);
            if((q0<0&&q1>0)||(q0>0&&q1<0)){
                const double zero=s0+(s1-s0)*q0/(q0-q1);
                if(zero>s0+stationTol&&zero<s1-stationTol){pieces.push_back({s0,zero,q0,0,part.id});pieces.push_back({zero,s1,0,q1,part.id});return;}
            }
            pieces.push_back({s0,s1,q0,q1,part.id});
            };
            append(result.pieces,normal);append(result.axialPieces,-tangent);
        }
    }
    auto buildStations=[&](const QVector<ShearPiece>&pieces,QVector<ShearStation>&stations,double&maximum,const QString&zeroEvent){
    for(int i=0;i<=pieces.size();++i){
        const bool first=i==0,last=i==pieces.size();
        const double s=first?0:pieces[i-1].s1;
        const double before=first?pieces.first().q0:pieces[i-1].q1;
        const double after=last?before:pieces[i].q0;
        QStringList events;
        if(first)events<<"起点";
        if(last)events<<"终点";
        if(!first&&!last&&pieces[i-1].memberId!=pieces[i].memberId)events<<"杆件交界";
        if(!first&&!last&&before==0&&after==0)events<<zeroEvent;
        const auto position=start+tangent*s;
        auto atStation=[&](QPointF p){return std::abs(QPointF::dotProduct(p-position,tangent))<=stationTol&&std::abs(QPointF::dotProduct(p-position,normal))<=geometryTol;};
        for(const auto&boundary:result.boundaries)if(std::abs(boundary.s-s)<=stationTol)events<<boundary.label();
        for(const auto&load:m.loads){
            if(!load.nodeId.isEmpty()){
                if(atStation(m.node(load.nodeId).p))events<<(load.type=="moment"?"力偶 ":"集中力 ")+load.id;
            }else if(bodyIndex.contains(load.memberId)){
                if(load.type=="uniform"){
                    if(atStation(m.pointAt(load.memberId,load.start)))events<<"均布起点 "+load.id;
                    if(atStation(m.pointAt(load.memberId,load.end)))events<<"均布终点 "+load.id;
                }else if(atStation(m.position(load)))events<<(load.type=="moment"?"力偶 ":"集中力 ")+load.id;
            }
        }
        events.removeDuplicates();stations.push_back({s,before,after,events.join("；")});
        maximum=std::max({maximum,std::abs(before),std::abs(after)});
    }
    };
    buildStations(result.pieces,result.stations,result.maxAbs,"Q=0");
    buildStations(result.axialPieces,result.axialStations,result.maxAbsAxial,"N=0");
    return result;
}
