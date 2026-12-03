#include "freebody.h"
#include <QSet>
#include <algorithm>
#include <cmath>

namespace {
bool balance(const QVector<Expression>&terms,Expression&sum){
    std::map<Expression::Monomial,long double> scales;
    for(const auto&e:terms){sum=sum+e;for(const auto&t:e.terms())scales[t.first]+=std::abs(t.second);}
    for(const auto&t:sum.terms())if(std::abs(t.second)>1e-8L*scales[t.first])return false;
    return true;
}
Expression value(const Model&m,const Load&l,const QString&key){
    return !m.lengthParameter.isEmpty()&&m.numericCoordinates?l.expression(key).substituted(m.lengthParameter,m.lengthReference):l.expression(key);
}
FreeBodyLoad loadData(const Model&m,const Load&l){
    FreeBodyLoad result;result.id=l.id;result.type=l.type;result.nodeId=l.nodeId;result.t=l.t;result.start=l.start;result.end=l.end;
    if(l.type=="moment")result.mz=value(m,l,"mz");
    else{result.fx=value(m,l,l.type=="uniform"?"qx":"fx");result.fy=value(m,l,l.type=="uniform"?"qy":"fy");}
    return result;
}
void unknownEnd(const Model&m,const Member&bar,const Node&node,bool atA,SymbolicEndAction&ends){
    Expression fx,fy,mz;
    const auto name=[&](const QString&axis){return Expression::variable(axis+"_"+bar.id+(atA?"_A":"_B"));};
    if(m.degree(node.id)>1){fx=name("X");fy=name("Y");if(!node.hinge)mz=name("M");}
    else{
        for(const auto&l:m.loads)if(l.nodeId==node.id){const auto load=loadData(m,l);fx=fx+load.fx;fy=fy+load.fy;mz=mz+load.mz;}
        if(node.support=="pin"||node.support=="fixed")fx=fx+name("Rx");
        if(!node.support.isEmpty())fy=fy+name("Ry");
        if(node.support=="fixed")mz=mz+name("Rz");
        if(node.hinge)mz=Expression(0);
    }
    if(atA){ends.ax=fx;ends.ay=fy;ends.ma=mz;}else{ends.bx=fx;ends.by=fy;ends.mb=mz;}
}
FreeBodyDiagram makeBody(const Model&m,const Member&bar,const QString&caption,const SymbolicEndAction*solved,const QString&error){
    FreeBodyDiagram body;body.memberId=bar.id;body.a=m.node(bar.a);body.b=m.node(bar.b);body.length=m.length(bar.id);body.coordinateCaption=caption;
    body.degreeA=m.degree(bar.a);body.degreeB=m.degree(bar.b);
    body.distanceScale=!m.lengthParameter.isEmpty()&&m.numericCoordinates?Expression(m.lengthReference):m.lengthScale();body.error=error;
    if(solved){body.ends=*solved;body.solved=true;}else{body.ends.memberId=bar.id;unknownEnd(m,bar,body.a,true,body.ends);unknownEnd(m,bar,body.b,false,body.ends);}
    if(solved)for(bool atA:{true,false}){
        const auto&node=atA?body.a:body.b;if(m.degree(node.id)!=1||node.support=="fixed")continue;
        Expression fx,fy,mz;for(const auto&l:m.loads)if(l.nodeId==node.id){const auto load=loadData(m,l);fx=fx+load.fx;fy=fy+load.fy;mz=mz+load.mz;}
        // A one-member free/pin/roller joint has no support couple. Enforce
        // these exact boundary actions instead of retaining round-off moments.
        if(atA){body.ends.ma=mz;if(node.support.isEmpty()){body.ends.ax=fx;body.ends.ay=fy;}else if(node.support=="roller")body.ends.ax=fx;}
        else{body.ends.mb=mz;if(node.support.isEmpty()){body.ends.bx=fx;body.ends.by=fy;}else if(node.support=="roller")body.ends.bx=fx;}
    }
    if(body.a.hinge)body.ends.ma=Expression(0);
    if(body.b.hinge)body.ends.mb=Expression(0);
    QVector<Expression> fx{body.ends.ax,body.ends.bx},fy{body.ends.ay,body.ends.by};
    const auto delta=body.b.p-body.a.p;const auto dx=body.distanceScale*Expression(delta.x()),dy=body.distanceScale*Expression(delta.y());
    QVector<Expression> moments{body.ends.ma,body.ends.mb,dx*body.ends.by-dy*body.ends.bx};
    for(const auto&l:m.loads){
        if(l.memberId==bar.id){const auto load=loadData(m,l);body.loads<<load;
            if(l.type=="moment")moments<<load.mz;
            else{const auto span=l.type=="uniform"?body.distanceScale*Expression(body.length*(l.end-l.start)):Expression(1);
                const auto x=load.fx*span,y=load.fy*span;fx<<x;fy<<y;
                const auto fraction=Expression(l.type=="uniform"?(l.start+l.end)/2:l.t);moments<<(dx*y-dy*x)*fraction;
            }
        }else if(l.nodeId==bar.a||l.nodeId==bar.b)body.nodeLoads<<loadData(m,l);
    }
    const bool bx=balance(fx,body.sumFx),by=balance(fy,body.sumFy),bm=balance(moments,body.sumMoment);
    body.equilibrium=body.solved&&bx&&by&&bm;return body;
}
}
QString FreeBodyDiagram::distanceText(double coefficient)const{return distanceScale.isConstant()?DisplayFormat::number(distanceScale.constantValue()*coefficient):(distanceScale*Expression(coefficient)).text();}
QString FreeBodyDiagram::loadDescription(const FreeBodyLoad&l)const{
    if(l.type=="moment")return "C="+l.mz.text()+" kN·m";
    return (l.type=="uniform"?"qx=":"Fx=")+l.fx.text()+(l.type=="uniform"?"，qy=":"，Fy=")+l.fy.text()+(l.type=="uniform"?" kN/m":" kN");
}
QString FreeBodyDiagram::endKind(bool atA)const{
    const auto&node=atA?a:b;
    return node.hinge?"内铰":node.support=="fixed"?"固定端":node.support=="pin"?"铰支座":node.support=="roller"?"活动铰支座":(atA?degreeA:degreeB)>1?"刚接节点":"自由端";
}
QVector<FreeBodyDiagram> FreeBodySolver::calculate(const Model&source){
    source.validate();Model model=source;QString conversionError;
    try{model=source.analysisModel();}catch(const std::exception&e){conversionError=QString::fromUtf8(e.what());}
    const QString caption=source.symbolicCoordinates()?"符号坐标 · "+source.lengthParameter+">0":source.lengthParameter.isEmpty()?QString("数值坐标 · m"):"数值坐标 · "+source.lengthParameter+"="+DisplayFormat::number(source.lengthReference)+" m";
    QVector<FreeBodyDiagram> result(model.members.size());QMap<QString,QVector<int>> adjacent;
    for(int i=0;i<model.members.size();++i){adjacent[model.members[i].a]<<i;adjacent[model.members[i].b]<<i;}
    QSet<int> visited;
    for(int seed=0;seed<model.members.size();++seed){
        if(visited.contains(seed))continue;
        QVector<int> members{seed};visited.insert(seed);
        for(int at=0;at<members.size();++at){const auto&bar=model.members[members[at]];for(const auto&id:{bar.a,bar.b})for(int index:adjacent.value(id))if(!visited.contains(index)){visited.insert(index);members<<index;}}
        QMap<QString,SymbolicEndAction> ends;QString error=conversionError;
        if(error.isEmpty())try{const auto&first=model.members[seed];const auto solved=SymbolicSolver::calculate(model,model.node(first.a).p,model.node(first.b).p);for(const auto&item:solved.endActions)ends[item.memberId]=item;}
            catch(const std::exception&e){error=QString::fromUtf8(e.what());}
        for(int index:members){const auto&bar=model.members[index];const auto found=ends.constFind(bar.id);result[index]=makeBody(model,bar,caption,found==ends.cend()?nullptr:&found.value(),error);}
    }
    return result;
}

QString JointFreeBodyDiagram::coordinateText(double value)const{return distanceScale.isConstant()?DisplayFormat::number(distanceScale.constantValue()*value):(distanceScale*Expression(value)).text();}
QString JointFreeBodyDiagram::kind()const{return node.hinge?"内铰":node.support=="pin"?"铰支座节点":node.support=="roller"?"活动铰节点":node.support=="fixed"?"固定端节点":members.size()>1?"刚接节点":"端节点";}
QVector<JointFreeBodyDiagram> JointFreeBodySolver::calculate(const Model&model){
    const auto bodies=FreeBodySolver::calculate(model);QVector<JointFreeBodyDiagram> result;
    for(const auto&node:model.nodes){
        JointFreeBodyDiagram joint;joint.node=node;joint.solved=true;QVector<Expression> memberX,memberY,memberM;
        for(const auto&body:bodies){const bool atA=body.a.id==node.id;if(!atA&&body.b.id!=node.id)continue;
            joint.node=atA?body.a:body.b;joint.coordinateCaption=body.coordinateCaption;joint.distanceScale=body.distanceScale;
            const auto&other=atA?body.b:body.a;const auto&e=body.ends;
            const auto fx=atA?e.ax:e.bx,fy=atA?e.ay:e.by,mz=atA?e.ma:e.mb;
            joint.members<<JointMemberAction{body.memberId,other.id,other.p-joint.node.p,Expression(0)-fx,Expression(0)-fy,Expression(0)-mz};
            memberX<<fx;memberY<<fy;memberM<<mz;joint.solved=joint.solved&&body.solved;
            if(!body.error.isEmpty())joint.error=body.error;
        }
        if(joint.members.isEmpty())continue;
        Expression nodalX,nodalY,nodalM,sumMemberX,sumMemberY,sumMemberM;
        for(const auto&l:model.loads)if(l.nodeId==node.id){const auto load=loadData(model,l);joint.nodeLoads<<load;nodalX=nodalX+load.fx;nodalY=nodalY+load.fy;nodalM=nodalM+load.mz;}
        for(const auto&x:memberX)sumMemberX=sumMemberX+x;
        for(const auto&y:memberY)sumMemberY=sumMemberY+y;
        for(const auto&m:memberM)sumMemberM=sumMemberM+m;
        const auto reaction=[&](const QString&name,const Expression&value){return joint.solved||joint.members.size()==1?value:Expression::variable(name+"_"+node.id);};
        if(node.support=="pin"||node.support=="fixed")joint.rx=reaction("Rx",sumMemberX-nodalX);
        if(!node.support.isEmpty())joint.ry=reaction("Ry",sumMemberY-nodalY);
        if(node.support=="fixed")joint.rm=reaction("Rm",sumMemberM-nodalM);
        QVector<Expression> fx{nodalX,joint.rx},fy{nodalY,joint.ry},moments{nodalM,joint.rm};
        for(const auto&action:joint.members){fx<<action.fx;fy<<action.fy;moments<<action.mz;}
        const bool x=balance(fx,joint.sumFx),y=balance(fy,joint.sumFy),m=balance(moments,joint.sumMoment);
        joint.equilibrium=joint.solved&&x&&y&&m;result<<joint;
    }
    return result;
}
