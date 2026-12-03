#include "imageimportmodel.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace {
void need(bool ok,const QString &text){if(!ok)throw ModelError(text);}
QString requiredText(const QJsonObject &o,const char *key){const auto v=o[key];need(v.isString()&&!v.toString().isEmpty(),QString("草案缺少 %1").arg(key));return v.toString();}
double requiredNumber(const QJsonObject &o,const char *key){const auto v=o[key];need(v.isDouble()&&std::isfinite(v.toDouble()),QString("草案缺少有效坐标 %1").arg(key));return v.toDouble();}
QString decimal(double n){return QString::number(n,'g',12);}
QString supportType(const QString &s){
    if(s=="pinned_support_candidate")return "pin";
    if(s=="roller_support_candidate")return "roller";
    if(s=="fixed_end_candidate")return "fixed";
    return "unknown";
}
QString loadValue(QString text){
    text=text.trimmed();if(text.count('=')==1)text=text.section('=',1).trimmed();
    text.replace(QChar(0x00b2),"^2");text.replace(QChar(0x2212),"-");
    return text;
}
double fraction(const QString &s,const QString &name){bool ok=false;const double v=s.toDouble(&ok);need(ok&&std::isfinite(v)&&v>=0&&v<=1,name+" 须在 0 到 1 之间。");return v;}
}

ImageReview makeImageReview(const QJsonObject &root){
    need(root["format"]=="rodstudio-image-detection"&&root["model_draft"].isObject(),"请选择结构识别草案 JSON。");
    const auto d=root["model_draft"].toObject();need(d["beam_found"].toBool(),"没有找到主梁，请在编辑器中手动建模。");
    need(d["nodes"].isArray()&&d["members"].isArray()&&d["supports"].isArray()&&d["loads"].isArray(),"草案的节点、杆件、支座或荷载数组不完整。");
    const auto ns=d["nodes"].toArray(),ms=d["members"].toArray();
    need(ns.size()>=2&&ns.size()<=1000&&ms.size()==ns.size()-1,"首版导入仅支持单根水平梁的连续分段草案。");
    ImageReview r;r.name=QFileInfo(root["source_image"].toString()).completeBaseName().left(70)+" · 图片模型";r.evidence=root;
    QMap<QString,QPointF> pixels;QMap<QString,QJsonObject> memberObjects;QSet<QString> ids;
    double minY=1e30,maxY=-1e30;
    for(const auto &v:ns){need(v.isObject(),"节点草案无效。");const auto n=v.toObject();const auto id=requiredText(n,"id");
        need(!ids.contains(id),"草案节点编号重复。");ids.insert(id);const double x=requiredNumber(n,"x_px"),y=requiredNumber(n,"y_px");
        if(!r.nodes.isEmpty())need(x>pixels[r.nodes.last().id].x(),"草案节点须按从左到右的顺序连接。");
        pixels[id]={x,y};minY=std::min(minY,y);maxY=std::max(maxY,y);
        r.nodes.push_back({id,n["label"].toString(),"","",false});
    }
    const double span=pixels[r.nodes.last().id].x()-pixels[r.nodes.first().id].x();
    need(maxY-minY<=std::max(3.0,span*.03),"草案不是近似水平单梁，请手动建模。");
    ids.clear();
    for(int i=0;i<ms.size();++i){const auto m=ms[i].toObject();const auto id=requiredText(m,"id");
        const auto a=requiredText(m,"start_node_id"),b=requiredText(m,"end_node_id");
        need(!ids.contains(id)&&a==r.nodes[i].id&&b==r.nodes[i+1].id,"杆件编号或连续拓扑无效。");ids.insert(id);memberObjects[id]=m;
        r.members.push_back({id,a,b,m["symbolic_length"].toString(),m["dimension_source"].toString()});
    }
    QSet<QString> supported;
    for(const auto &v:d["supports"].toArray()){const auto s=v.toObject();const auto id=requiredText(s,"node_id");
        need(pixels.contains(id)&&!supported.contains(id),"支座引用缺失或同一节点存在多个支座候选，请先核对草案。");supported.insert(id);
        for(int i=0;i<r.nodes.size();++i)if(r.nodes[i].id==id){r.nodes[i].support=supportType(s["type"].toString());
            if(r.nodes[i].support=="fixed")r.nodes[i].wall=i==0?"left":i==r.nodes.size()-1?"right":"";}
    }
    for(const auto &v:d["loads"].toArray()){
        const auto l=v.toObject();ImageReviewLoad base;base.sourceId=requiredText(l,"id");
        const auto kind=l["kind"].toString();base.type=kind=="distributed_load_candidate"?"uniform":(kind=="point_force_candidate"||kind=="vertical_point_force_candidate")?"point":kind=="couple_candidate"?"moment":"unknown";
        base.magnitude=loadValue(l["normalized_expression"].toString());
        base.direction=base.type=="moment"?l["moment_sense"].toString():l["direction"].toString();
        base.direction.remove("_candidate");
        const auto referenced=l["member_ids"].toArray();
        if(base.type=="uniform"){
            need(!referenced.isEmpty(),"均布荷载没有关联杆段。");
            const double x0=requiredNumber(l,"start_x_px"),x1=requiredNumber(l,"end_x_px");
            need(x0!=x1,"均布荷载区间为零。");QSet<QString> used;
            for(const auto &member:referenced){const auto id=member.toString();need(memberObjects.contains(id)&&!used.contains(id),"均布荷载引用了不存在或重复的杆段。");used.insert(id);
                const auto m=memberObjects[id];const double a=pixels[m["start_node_id"].toString()].x(),b=pixels[m["end_node_id"].toString()].x();
                const double from=std::max(a,std::min(x0,x1)),to=std::min(b,std::max(x0,x1));
                need(to>from,"均布荷载与关联杆段没有正长度交集。");auto row=base;row.target=id;row.start=decimal((from-a)/(b-a));row.end=decimal((to-a)/(b-a));r.loads.push_back(row);
            }
        }else{
            const auto node=l["application_node_id"].toString();
            if(!node.isEmpty()){need(pixels.contains(node),"集中荷载引用节点不存在。");base.target=node;}
            else if(referenced.size()==1){base.target=referenced[0].toString();need(memberObjects.contains(base.target),"集中荷载引用杆段不存在。");
                const auto m=memberObjects[base.target];const double a=pixels[m["start_node_id"].toString()].x(),b=pixels[m["end_node_id"].toString()].x();
                base.start=decimal((requiredNumber(l,"application_x_px")-a)/(b-a));}
            r.loads.push_back(base);
        }
    }
    for(const auto &v:d["warnings"].toArray())r.warnings.push_back(v.toString());
    return r;
}

Model confirmedImageModel(const ImageReview &r){
    need(r.confirmed,"请先核对尺寸、支座、方向、荷载和单位，再勾选确认。");
    need(r.nodes.size()>=2&&r.members.size()==r.nodes.size()-1,"首版导入要求一条连续梁。");
    Model m;m.name=r.name.trimmed();QSet<QString> variables;QVector<Expression> lengths;
    for(const auto &bar:r.members){need(!bar.length.trimmed().isEmpty(),bar.id+" 缺少杆长；像素不能代替实际尺寸。");
        const auto e=Expression::parse(bar.length);lengths.push_back(e);for(const auto &v:e.variables())variables.insert(v);}
    need(variables.size()<=1,"所有杆长须为数值，或同一个长度参数的倍数（例如 a、2a）。");
    if(!variables.isEmpty())m.setLengthParameter(*variables.begin());
    QMap<QString,QString> nodeMap,memberMap;double x=0;
    for(int i=0;i<r.nodes.size();++i){
        const auto &n=r.nodes[i];need(!n.id.isEmpty()&&!nodeMap.contains(n.id),"节点编号无效或重复。");
        need(n.support.isEmpty()||n.support=="pin"||n.support=="roller"||n.support=="fixed",n.id+" 的支座类型待确认。");
        const auto id="N"+QString::number(i+1);nodeMap[n.id]=id;Node result{id,{x,0},n.hinge,n.support};
        if(n.support=="fixed"){need(QStringList{"left","right","up","down"}.contains(n.wall),n.id+" 的固定端方向待确认。");result.supportDirection=n.wall;}
        m.nodes.push_back(result);
        if(i<lengths.size()){
            const auto &e=lengths[i];
            need(m.lengthParameter.isEmpty()||!e.isConstant(),r.members[i].id+" 不能混用数值和符号杆长。");
            const double coefficient=m.lengthParameter.isEmpty()?e.constantValue():m.distanceValue(r.members[i].length);
            need(std::isfinite(coefficient)&&coefficient>=.001,r.members[i].id+" 的长度须大于等于 0.001。");x+=coefficient;
        }
    }
    m.nextNode=m.nodes.size()+1;
    for(int i=0;i<r.members.size();++i){const auto &bar=r.members[i];
        need(!memberMap.contains(bar.id)&&bar.a==r.nodes[i].id&&bar.b==r.nodes[i+1].id,"杆段连接顺序无效。");
        const auto id="M"+QString::number(i+1);memberMap[bar.id]=id;m.members.push_back({id,nodeMap[bar.a],nodeMap[bar.b]});}
    m.nextMember=m.members.size()+1;
    for(const auto &row:r.loads){if(!row.included)continue;
        need(QStringList{"point","uniform","moment"}.contains(row.type),row.sourceId+" 的荷载类型待确认。");
        need(!row.magnitude.trimmed().isEmpty(),row.sourceId+" 缺少荷载大小，请补填或排除此候选。");
        const auto value=Expression::parse(loadValue(row.magnitude));need(!value.isZero(),"零荷载请直接排除。");
        Load l;l.type=row.type;l.fx=l.fy=l.qx=l.qy=l.mz=0;
        if(nodeMap.contains(row.target)){need(row.type!="uniform","均布荷载应关联杆段。");l.nodeId=nodeMap[row.target];}
        else {need(memberMap.contains(row.target),row.sourceId+" 的作用对象待确认。");l.memberId=memberMap[row.target];
            if(l.type=="uniform"){l.start=fraction(row.start,"荷载起点");l.end=fraction(row.end,"荷载终点");}
            else l.t=fraction(row.start,"荷载位置");}
        QString key;int sign=1;
        if(l.type=="moment"){need(row.direction=="clockwise"||row.direction=="counterclockwise",row.sourceId+" 的力偶转向待确认。");key="mz";sign=row.direction=="clockwise"?-1:1;}
        else{need(QStringList{"up","down","left","right"}.contains(row.direction),row.sourceId+" 的荷载方向待确认。");
            const bool horizontal=row.direction=="left"||row.direction=="right";key=l.type=="point"?(horizontal?"fx":"fy"):(horizontal?"qx":"qy");sign=(row.direction=="left"||row.direction=="down")?-1:1;}
        l.setComponent(key,(value*Expression(sign)).inputText());m.addLoad(l);
    }
    m.validate();return m;
}

QJsonObject imageReviewJson(const ImageReview &r){
    QJsonArray nodes,members,loads;
    for(const auto &n:r.nodes)nodes.append(QJsonObject{{"id",n.id},{"label",n.label},{"support",n.support},{"wall",n.wall},{"hinge",n.hinge}});
    for(const auto &b:r.members)members.append(QJsonObject{{"id",b.id},{"a",b.a},{"b",b.b},{"length",b.length},{"source",b.source}});
    for(const auto &l:r.loads)loads.append(QJsonObject{{"source_id",l.sourceId},{"included",l.included},{"type",l.type},{"target",l.target},{"magnitude",l.magnitude},{"direction",l.direction},{"start",l.start},{"end",l.end}});
    return {{"schema","rodstudio-image-review"},{"version",1},{"confirmed",r.confirmed},{"name",r.name},{"length_units","m; symbolic parameter retains its definition"},{"force_units","kN; uniform kN/m; moment kN*m"},{"nodes",nodes},{"members",members},{"loads",loads},{"recognition_evidence",r.evidence}};
}
