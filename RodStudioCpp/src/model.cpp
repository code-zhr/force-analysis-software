#include "model.h"
#include "displayformat.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace {
constexpr double eps = 1e-7;
bool coordinate(double n) { return std::isfinite(n) && std::abs(n) <= 10000; }
bool unit(double n) { return std::isfinite(n) && n >= 0 && n <= 1; }
bool component(double n) { return std::isfinite(n) && std::abs(n) <= 1e9; }
bool supportDirection(const QString& s) { return s=="down"||s=="up"||s=="left"||s=="right"; }
void check(bool yes, const QString& message) { if (!yes) throw ModelError(message); }
QString prefix(const QString& type) { return type == "uniform" ? "Q" : type == "moment" ? "C" : "P"; }
double number(const QJsonObject& o, const QString& key) {
    check(o.value(key).isDouble(), "缺少有效数值：" + key);
    return o.value(key).toDouble();
}
QString text(const QJsonObject& o, const QString& key) {
    check(o.value(key).isString(), "缺少有效文本：" + key);
    return o.value(key).toString();
}
}
QStringList Load::componentKeys()const{return type=="moment"?QStringList{"mz"}:type=="uniform"?QStringList{"qx","qy"}:QStringList{"fx","fy"};}
double Load::component(const QString&key)const{
    if(key=="fx")return fx;
    if(key=="fy")return fy;
    if(key=="qx")return qx;
    if(key=="qy")return qy;
    if(key=="mz")return mz;
    throw ModelError("未知荷载分量："+key);
}
Expression Load::expression(const QString&key)const{return expressions.contains(key)?Expression::parse(expressions[key]):Expression(component(key));}
QString Load::componentText(const QString&key)const{return expressions.contains(key)?expressions[key]:DisplayFormat::input(component(key));}
QString Load::displayComponent(const QString&key)const{return expressions.contains(key)?expression(key).text():DisplayFormat::number(component(key));}
void Load::setComponent(const QString&key,double value){
    if(key=="fx")fx=value;else if(key=="fy")fy=value;else if(key=="qx")qx=value;else if(key=="qy")qy=value;else if(key=="mz")mz=value;else throw ModelError("未知荷载分量："+key);
    expressions.remove(key);
}
void Load::setComponent(const QString&key,const QString&text){auto value=Expression::parse(text);if(value.isConstant())setComponent(key,value.constantValue());else{setComponent(key,0);expressions[key]=text.trimmed();}}
double Load::referenceComponent(const QString&key)const{auto e=expression(key);return e.isConstant()?e.constantValue():e.referenceSign();}
bool Model::hasSymbols()const{if(!lengthParameter.isEmpty())return true;for(const auto&load:loads)if(!load.expressions.isEmpty())return true;return false;}
Expression Model::lengthScale()const{return lengthParameter.isEmpty()?Expression(1):Expression::variable(lengthParameter);}
QString Model::distanceText(double coefficient)const{return !symbolicCoordinates()?DisplayFormat::number(coefficient*coordinateScale()):(lengthScale()*Expression(coefficient)).text();}
QString Model::distanceInput(double coefficient)const{return !symbolicCoordinates()?DisplayFormat::input(coefficient*coordinateScale()):(lengthScale()*Expression(coefficient)).inputText();}
void Model::setCoordinateOptions(bool numeric,const QString&parameter,double reference){
    check(std::isfinite(reference)&&reference>0&&reference<=1e9,"数值参考长度必须大于 0，且不超过 10⁹ m。");
    Model next=*this;const auto prior=lengthParameter;next.setLengthParameter(parameter);
    if(!prior.isEmpty())check(!next.lengthParameter.isEmpty(),"请选择数值坐标模式并填写参考长度，符号模型会保留供切换使用。");
    if(prior.isEmpty()&&!next.lengthParameter.isEmpty())for(auto&node:next.nodes)node.p/=reference;
    if(!prior.isEmpty()&&prior!=next.lengthParameter){
        for(const auto&load:loads)for(const auto&key:load.componentKeys())check(!load.expression(key).variables().contains(next.lengthParameter),"新名称已用于独立荷载参数，请选择其他长度符号。");
        const QRegularExpression token("(?<![A-Za-z0-9_])"+QRegularExpression::escape(prior)+"(?![A-Za-z0-9_])");
        for(auto&load:next.loads)for(const auto&key:load.componentKeys())if(load.expression(key).variables().contains(prior)){
            auto source=load.componentText(key);source.replace(token,next.lengthParameter);load.setComponent(key,0);load.expressions[key]=source;
        }
    }
    next.numericCoordinates=numeric&&!next.lengthParameter.isEmpty();next.lengthReference=reference;
    next.validate();*this=std::move(next);
}
Model Model::analysisModel()const{
    if(lengthParameter.isEmpty()||!numericCoordinates)return *this;
    Model result=*this;for(auto&node:result.nodes)node.p*=lengthReference;
    const QRegularExpression token("(?<![A-Za-z0-9_])"+QRegularExpression::escape(lengthParameter)+"(?![A-Za-z0-9_])");
    for(auto&load:result.loads)for(const auto&key:load.componentKeys()){
        auto source=load.componentText(key);source.replace(token,"("+DisplayFormat::input(lengthReference)+")");const auto value=Expression::parse(source);
        if(value.variables().isEmpty())load.setComponent(key,value.constantValue());
        else{load.setComponent(key,0);load.expressions[key]=source;}
    }
    result.lengthParameter.clear();result.numericCoordinates=false;result.lengthReference=1;result.validate();return result;
}
QString Model::loadText(const Load&load,const QString&key)const{return !lengthParameter.isEmpty()&&numericCoordinates?load.expression(key).substituted(lengthParameter,lengthReference).text():load.displayComponent(key);}
double Model::loadReference(const Load&load,const QString&key)const{
    const auto value=!lengthParameter.isEmpty()&&numericCoordinates?load.expression(key).substituted(lengthParameter,lengthReference):load.expression(key);
    return value.isConstant()?value.constantValue():value.referenceSign();
}
void Model::setLengthParameter(const QString&name){
    const auto value=name.trimmed();
    if(!value.isEmpty()){
        check(QRegularExpression("^[A-Za-z_][A-Za-z0-9_]{0,23}$").match(value).hasMatch()&&value!="s","长度参数须为一个名称（如 a、L），不能使用保留字 s。");
        check(Expression::parse(value).variables()==QStringList{value},"长度参数名称无效。");
    }
    lengthParameter=value;
    if(value.isEmpty()){numericCoordinates=false;lengthReference=1;}
}
double Model::distanceValue(const QString&text)const{
    const auto value=Expression::parse(text);
    if(value.isConstant())return value.constantValue()/coordinateScale();
    check(!numericCoordinates,"当前使用数值坐标，请直接输入米数；如需未知量，请切换为符号坐标。");
    check(!lengthParameter.isEmpty(),"请先设置长度参数，或在杆长中输入 4*a 这样的表达式。");
    const auto&terms=value.terms();
    check(terms.size()==1&&terms.begin()->first.powers==std::map<QString,int>{{lengthParameter,1}},"本版的坐标和距离须为同一长度参数的倍数，例如 a、2*a、4*a；数字表示该参数的倍数。");
    const double coefficient=double(terms.begin()->second);
    // Evaluate at the positive unit reference to retain denominator-domain checks.
    value.evaluate({{lengthParameter,1}});
    check(std::isfinite(coefficient),"长度系数须为有限数值。");return coefficient;
}
void Model::adoptGeometryExpressions(const QStringList&texts){
    Model next=*this;
    for(const auto&text:texts){const auto expression=Expression::parse(text);if(expression.isConstant())continue;
        const auto names=expression.variables();check(names.size()==1,"同一模型目前使用一个共同长度参数，例如 a、2*a、4*a。");
        if(next.lengthParameter.isEmpty())next.setLengthParameter(names.first());
        next.distanceValue(text);
    }
    *this=std::move(next);
}
void Model::setMemberLength(const QString&id,const QString&text){
    Model next=*this;next.adoptGeometryExpressions({text});const double requested=next.distanceValue(text);
    check(std::isfinite(requested)&&requested>=.001,"杆长系数至少为 0.001。");const auto&bar=next.member(id);
    const auto a=next.node(bar.a).p,b=next.node(bar.b).p;
    next.setMemberEndpoints(id,a,a+(b-a)*(requested/next.length(id)));*this=std::move(next);
}
double Model::evaluatedLengthScale(const QMap<QString,double>&values)const{
    const double scale=lengthScale().evaluate(values);check(scale>0,"长度参数 "+lengthParameter+" 必须大于 0。");return scale;
}
double Model::distance(QPointF a, QPointF b) { return std::hypot(a.x()-b.x(), a.y()-b.y()); }
Projection Model::project(QPointF p, QPointF a, QPointF b) {
    QPointF d = b-a; double dot = QPointF::dotProduct(d,d);
    double t = dot > eps*eps ? std::clamp(QPointF::dotProduct(p-a,d)/dot, 0., 1.) : 0.;
    QPointF q = a+d*t; return {q,t,distance(p,q)};
}
bool Model::overlap(QPointF a, QPointF b, QPointF c, QPointF d) {
    auto delta=b-a; double len=distance(a,b); if (len<eps) return false;
    auto cross=[&](QPointF p){ return std::abs(delta.x()*(p.y()-a.y())-delta.y()*(p.x()-a.x())); };
    if (cross(c)>eps*len || cross(d)>eps*len) return false;
    double tc=QPointF::dotProduct(c-a,delta)/len, td=QPointF::dotProduct(d-a,delta)/len;
    return std::min(len,std::max(tc,td))-std::max(0.,std::min(tc,td))>eps;
}
const Node& Model::node(const QString& id) const { for (const auto& n:nodes) if(n.id==id) return n; throw ModelError("节点不存在："+id); }
Node& Model::node(const QString& id) { for (auto& n:nodes) if(n.id==id) return n; throw ModelError("节点不存在："+id); }
const Member& Model::member(const QString& id) const { for(const auto& m:members) if(m.id==id) return m; throw ModelError("杆件不存在："+id); }
const Load& Model::load(const QString& id) const { for(const auto& l:loads) if(l.id==id) return l; throw ModelError("载荷不存在："+id); }
int Model::degree(const QString& id) const { return int(std::count_if(members.begin(),members.end(),[&](const Member&m){return m.a==id||m.b==id;})); }
double Model::length(const QString& id) const { const auto&m=member(id); return distance(node(m.a).p,node(m.b).p); }
QPointF Model::pointAt(const QString& id,double t) const { const auto&m=member(id); auto a=node(m.a).p; return a+(node(m.b).p-a)*t; }
QPointF Model::position(const Load& l) const { if(!l.nodeId.isEmpty()) return node(l.nodeId).p; return pointAt(l.memberId,l.type=="uniform"?(l.start+l.end)/2:l.t); }
Resultant Model::resultant(const Load& l) const {
    check(lengthParameter.isEmpty()&&l.expressions.isEmpty(),"符号荷载或杆长尚未代入数值，不能读取数值合力。");
    if(l.type=="moment") return {0,0,l.mz};
    if(l.type=="uniform") { double s=length(l.memberId)*(l.end-l.start);return {l.qx*s,l.qy*s,0}; }
    return {l.fx,l.fy,0};
}
QString Model::addNode(QPointF p) {
    check(coordinate(p.x())&&coordinate(p.y()),"坐标须为 ±10000 m 范围内的有限数值。");
    for(const auto&n:nodes) if(distance(n.p,p)<eps) return n.id;
    QString id="N"+QString::number(nextNode++); nodes.push_back({id,p,false,{}});return id;
}
QString Model::ensureNode(QPointF p) {
    for(const auto& n:nodes) if(distance(n.p,p)<eps) return n.id;
    for(const auto& m:members) { auto q=project(p,node(m.a).p,node(m.b).p); if(q.distance<eps&&q.t>eps&&q.t<1-eps) {QString id=m.id;return split(id,q.p);} }
    return addNode(p);
}
QString Model::addMember(QPointF p,QPointF q) {
    check(distance(p,q)>=.001,"杆件长度至少为 0.001 m。");
    QString a=ensureNode(p), b=ensureNode(q);
    check(a!=b,"杆件的两个端点不能相同。");
    for(const auto&m:members) {
        check(!((m.a==a&&m.b==b)||(m.a==b&&m.b==a)),"这两个节点之间已经有杆件。");
        check(!overlap(node(a).p,node(b).p,node(m.a).p,node(m.b).p),"新杆件与已有杆件重叠。");
    }
    QString id="M"+QString::number(nextMember++);members.push_back({id,a,b});return id;
}
QString Model::split(const QString& memberId,QPointF p) {
    Member original=member(memberId); const QPointF a=node(original.a).p,b=node(original.b).p;
    auto q=project(p,a,b);
    if(distance(q.p,a)<.001) return original.a;
    if(distance(q.p,b)<.001) return original.b;
    QString n=addNode(q.p), second="M"+QString::number(nextMember++);
    for(auto& m:members) if(m.id==memberId) m.b=n;
    members.push_back({second,n,original.b});
    QVector<Load> extra;
    for(auto& l:loads) {
        if(l.memberId!=memberId) continue;
        if(l.type!="uniform") {
            if(std::abs(l.t-q.t)<1e-10) {
                if(l.type=="moment") { if(l.splitSide=="end") {l.memberId=second;l.t=0;}else l.t=1; }
                else {l.nodeId=n;l.memberId.clear();}
            }else if(l.t<q.t) l.t/=q.t;
            else {l.memberId=second;l.t=(l.t-q.t)/(1-q.t);}
        }else if(l.end<=q.t){l.start/=q.t;l.end/=q.t;}
        else if(l.start>=q.t){l.memberId=second;l.start=(l.start-q.t)/(1-q.t);l.end=(l.end-q.t)/(1-q.t);}
        else { Load r=l;r.id="Q"+QString::number(nextLoad++);r.memberId=second;r.start=0;r.end=(l.end-q.t)/(1-q.t);l.start/=q.t;l.end=1;extra.push_back(r); }
    }
    loads+=extra;return n;
}
void Model::toggleHinge(const QString& id) {
    auto& n=node(id);
    if(!n.hinge) {
        check(degree(id)>=2,"内铰须连接至少两根杆件。可在杆件中部直接插入。");
        check(n.support!="fixed","固定端不能同时设为内铰。");
        for(const auto&l:loads) check(!(l.type=="moment"&&l.nodeId==id),"请先删除节点力偶，设为内铰后再选择一侧杆端施加力偶。");
    }
    n.hinge=!n.hinge;
}
void Model::setSupport(const QString& id,const QString& type) {
    check(type.isEmpty()||type=="pin"||type=="roller"||type=="fixed","支座类型无效。");
    auto& n=node(id);check(!(n.hinge&&type=="fixed"),"内铰节点不能同时设为固定端。");n.support=type;
}
void Model::moveNode(const QString& id,QPointF p) {
    check(coordinate(p.x())&&coordinate(p.y()),"坐标须为 ±10000 m 范围内的有限数值。");
    for(const auto&n:nodes)check(n.id==id||distance(n.p,p)>=.001,"这里已有节点，移动时不能重合。");
    node(id).p=p;
}
void Model::setSupportDirection(const QString& id,const QString& direction) {
    check(supportDirection(direction),"固定端方向无效。");
    auto& n=node(id);
    check(n.support=="fixed","请先将节点设置为固定端。");
    n.supportDirection=direction;
}
void Model::setMemberEndpoints(const QString& id,QPointF a,QPointF b) {
    // Validate both endpoints together: a translation may move an endpoint
    // through the other's old position, which is valid in the final geometry.
    Member bar=member(id);
    Model next=*this;
    next.node(bar.a).p=a;
    next.node(bar.b).p=b;
    next.validate();
    *this=std::move(next);
}
void Model::moveMember(const QString& id,QPointF delta) {
    Member bar=member(id);
    setMemberEndpoints(id,node(bar.a).p+delta,node(bar.b).p+delta);
}
void Model::validateLoad(const Load& l) const {
    check(l.type=="point"||l.type=="uniform"||l.type=="moment","载荷类型无效。");
    check(QRegularExpression("^"+prefix(l.type)+"[1-9]\\d{0,8}$").match(l.id).hasMatch(),"载荷编号无效。");
    bool nonzero=false;const auto keys=l.componentKeys();
    for(auto it=l.expressions.cbegin();it!=l.expressions.cend();++it)check(keys.contains(it.key()),"荷载含无效的符号分量。");
    for(const auto&key:keys){const auto value=l.expression(key);check(!value.variables().contains("s"),"s 保留为内力图的局部距离，请为荷载参数使用其他名称。");
        if(value.isConstant())check(component(value.constantValue()),"数值荷载分量须为有限数值，绝对值不超过 10⁹。");
        nonzero|=!value.isZero();}
    check(nonzero,l.type=="moment"?"力偶矩不能为零。":"载荷分量不能同时为零。");
    if(!l.nodeId.isEmpty()) {
        const auto& n=node(l.nodeId);check(l.type!="uniform"&&l.memberId.isEmpty(),"载荷作用位置无效。");
        check(!(l.type=="moment"&&n.hinge),"内铰力偶必须明确施加到一侧杆端。");
    }else {
        member(l.memberId);
        if(l.type=="uniform") check(unit(l.start)&&unit(l.end)&&l.start<l.end,"均布载荷须满足 0 ≤ 起点 < 终点 ≤ 杆长。");
        else check(unit(l.t),"集中载荷作用位置超出杆件范围。");
        if(l.type=="moment") check(l.splitSide=="start"||l.splitSide=="end","力偶的拆分归属无效。");
    }
}
QString Model::addLoad(Load l) {
    check(loads.size()<3000,"最多支持 3000 项载荷。");
    l.id=prefix(l.type)+QString::number(nextLoad);validateLoad(l);++nextLoad;loads.push_back(l);return l.id;
}
void Model::updateLoad(const QString& id,Load l) {l.id=id;validateLoad(l);for(auto& old:loads)if(old.id==id){old=l;return;}throw ModelError("载荷不存在："+id);}
void Model::remove(const Selection& s) {
    if(s.type=="hinge"){node(s.id).hinge=false;return;}
    if(s.type=="support"){setSupport(s.id,"");return;}
    if(s.type=="load") {loads.erase(std::remove_if(loads.begin(),loads.end(),[&](const Load&l){return l.id==s.id;}),loads.end());return;}
    members.erase(std::remove_if(members.begin(),members.end(),[&](const Member&m){return s.type=="node"?(m.a==s.id||m.b==s.id):m.id==s.id;}),members.end());
    nodes.erase(std::remove_if(nodes.begin(),nodes.end(),[&](const Node&n){return degree(n.id)==0;}),nodes.end());
    for(auto& n:nodes) if(degree(n.id)<2)n.hinge=false;
    QSet<QString> ns,ms;for(const auto&n:nodes)ns.insert(n.id);for(const auto&m:members)ms.insert(m.id);
    loads.erase(std::remove_if(loads.begin(),loads.end(),[&](const Load&l){return l.nodeId.isEmpty()?!ms.contains(l.memberId):!ns.contains(l.nodeId);}),loads.end());
}
QVector<QPointF> Model::structurePoints(const QString&type,QPointF origin,double width,double height,bool inverted){
    check(type=="triangle"||type=="square"||type=="rectangle","未知结构模板。");
    check(std::isfinite(width)&&std::isfinite(height)&&width>=.001&&height>=.001,"模板尺寸必须是至少 0.001 的有限正数。");
    if(type=="square")height=width;
    return type=="triangle"?QVector<QPointF>{origin+QPointF(0,inverted?height:0),origin+QPointF(width,inverted?height:0),origin+QPointF(width/2,inverted?0:height)}:QVector<QPointF>{origin,origin+QPointF(width,0),origin+QPointF(width,height),origin+QPointF(0,height)};
}
QVector<QString> Model::addStructure(const QString&type,QPointF origin,double width,double height,bool hinged,bool supports,bool inverted,bool mergeExisting){
    const auto points=structurePoints(type,origin,width,height,inverted);QSet<QString> existing;bool attached=false;
    for(const auto&n:nodes)existing<<n.id;
    for(const auto&p:points){
        bool matched=false;
        for(const auto&n:nodes)if(distance(p,n.p)<.001){check(mergeExisting&&distance(p,n.p)<eps,"模板角点与已有节点过近；请吸附到节点或调整位置。");matched=true;attached=true;break;}
        if(!matched)for(const auto&m:members)check(project(p,node(m.a).p,node(m.b).p).distance>=.001,"模板角点落在已有杆件中部，请先插入节点或内铰再连接。");
    }
    Model next=*this;QVector<QString> ids;
    for(int i=0;i<points.size();++i){
        const auto a=next.ensureNode(points[i]),b=next.ensureNode(points[(i+1)%points.size()]);QString shared;
        if(mergeExisting)for(const auto&bar:next.members)if((bar.a==a&&bar.b==b)||(bar.b==a&&bar.a==b)){shared=bar.id;break;}
        ids<<(!shared.isEmpty()?shared:next.addMember(next.node(a).p,next.node(b).p));
    }
    for(const auto&p:points){const auto id=next.ensureNode(p);if(hinged&&!existing.contains(id)&&!next.node(id).hinge)next.toggleHinge(id);}
    // Connected templates inherit the existing structure's restraints and
    // existing joint types. Do not silently add a second pair of supports.
    if(supports&&!attached){next.setSupport(next.ensureNode(points[0]),"pin");next.setSupport(next.ensureNode(points[1]),"roller");}
    next.validate();*this=std::move(next);return ids;
}
void Model::validate() const {
    {Model copy;copy.setLengthParameter(lengthParameter);}
    check(std::isfinite(lengthReference)&&lengthReference>0&&lengthReference<=1e9,"坐标参考长度无效。");
    check(!name.trimmed().isEmpty()&&name.size()<=80,"模型名称应为 1–80 个字符。");
    check(nodes.size()<=1000&&members.size()<=2000&&loads.size()<=3000,"模型超过 1000 节点 / 2000 杆件 / 3000 载荷限制。");
    QSet<QString> ns,ms,ls,pairs;
    for(int i=0;i<nodes.size();++i) {
        const auto&n=nodes[i];check(QRegularExpression("^N[1-9]\\d{0,8}$").match(n.id).hasMatch()&&!ns.contains(n.id),"节点编号无效或重复。");ns.insert(n.id);
        check(coordinate(n.p.x())&&coordinate(n.p.y()),"节点坐标无效。");
        check(n.support.isEmpty()||n.support=="pin"||n.support=="roller"||n.support=="fixed","支座类型无效。");
        check(supportDirection(n.supportDirection),"固定端方向无效。");
        for(int j=0;j<i;++j) check(distance(n.p,nodes[j].p)>=.001,"存在重合节点。");
        check(degree(n.id)>0,"存在未连接杆件的孤立节点。");
        check(!n.hinge||(degree(n.id)>=2&&n.support!="fixed"),"内铰须连接至少两根杆件且不能同时固定。");
    }
    for(int i=0;i<members.size();++i) {
        const auto&m=members[i];check(QRegularExpression("^M[1-9]\\d{0,8}$").match(m.id).hasMatch()&&!ms.contains(m.id),"杆件编号无效或重复。");ms.insert(m.id);
        check(ns.contains(m.a)&&ns.contains(m.b)&&m.a!=m.b,"杆件引用了不存在或相同的端点。");
        QString key=m.a<m.b?m.a+"|"+m.b:m.b+"|"+m.a;check(!pairs.contains(key)&&length(m.id)>=.001,"存在重复或零长度杆件。");pairs.insert(key);
        for(int j=0;j<i;++j){const auto&o=members[j];check(!overlap(node(m.a).p,node(m.b).p,node(o.a).p,node(o.b).p),"存在重叠杆件。");}
    }
    for(const auto&l:loads){validateLoad(l);check(!ls.contains(l.id),"载荷编号重复。");ls.insert(l.id);}
}
QJsonObject Model::toJson() const {
    validate();QJsonArray ns,ms,ls;
    for(const auto&n:nodes){
        QJsonObject o{{"id",n.id},{"x",n.p.x()},{"y",n.p.y()},{"hinge",n.hinge},{"support",n.support.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(n.support)}};
        if(n.support=="fixed")o["supportDirection"]=n.supportDirection;
        ns.append(o);
    }
    for(const auto&m:members)ms.append(QJsonObject{{"id",m.id},{"a",m.a},{"b",m.b}});
    for(const auto&l:loads){QJsonObject o{{"id",l.id},{"type",l.type}};if(!l.nodeId.isEmpty())o["nodeId"]=l.nodeId;else{o["memberId"]=l.memberId;if(l.type=="uniform"){o["start"]=l.start;o["end"]=l.end;}else o["t"]=l.t;}
        for(const auto&key:l.componentKeys())o[key]=l.expressions.contains(key)?QJsonValue(l.expressions[key]):QJsonValue(l.component(key));
        if(l.type=="moment"&&l.nodeId.isEmpty())o["splitSide"]=l.splitSide;
        ls.append(o);}
    const bool multi=std::any_of(nodes.cbegin(),nodes.cend(),[&](const Node&n){return n.hinge&&degree(n.id)>2;});
    QJsonObject result{{"schema","rod-studio"},{"version",multi?7:!lengthParameter.isEmpty()?(numericCoordinates||lengthReference!=1?6:5):hasSymbols()?4:3},{"name",name},{"units","m"},{"forceUnits","kN"},{"nextNode",nextNode},{"nextMember",nextMember},{"nextLoad",nextLoad},{"nodes",ns},{"members",ms},{"loads",ls}};
    if(!lengthParameter.isEmpty())result["lengthParameter"]=lengthParameter;
    if(!lengthParameter.isEmpty()&&(numericCoordinates||lengthReference!=1)){result["coordinateMode"]=numericCoordinates?"numeric":"symbolic";result["lengthReference"]=lengthReference;}
    return result;
}
Model Model::fromJson(const QJsonObject& o) {
    check(o["schema"]=="rod-studio"&&o["version"].isDouble(),"不是杆间模型文件。");double ver=o["version"].toDouble();check(ver==1||ver==2||ver==3||ver==4||ver==5||ver==6||ver==7,"不支持此模型版本。");
    check(o["units"]=="m"&&(ver==1||o["forceUnits"]=="kN"),"模型单位不受支持。");
    check(o["nodes"].isArray()&&o["members"].isArray()&&(ver==1||o["loads"].isArray()),"模型数组缺失或无效。");
    check(o["nodes"].toArray().size()<=1000&&o["members"].toArray().size()<=2000&&o["loads"].toArray().size()<=3000,"模型数据超出大小限制。");
    Model m;m.name=text(o,"name");
    if(ver==5||ver==6||(ver==7&&o.contains("lengthParameter"))){m.setLengthParameter(text(o,"lengthParameter"));check(!m.lengthParameter.isEmpty(),"version 5 文件须指定长度参数。");}
    else check(!o.contains("lengthParameter"),"此版本文件不能包含符号长度，请使用 version 5。");
    if(ver==6||(ver==7&&(o.contains("coordinateMode")||o.contains("lengthReference")))){check(!m.lengthParameter.isEmpty(),"坐标参考值必须同时指定长度参数。");const auto mode=text(o,"coordinateMode");check(mode=="numeric"||mode=="symbolic","坐标模式无效。");m.numericCoordinates=mode=="numeric";m.lengthReference=number(o,"lengthReference");}
    else check(!o.contains("coordinateMode")&&!o.contains("lengthReference"),"坐标模式设置须使用 version 6 保存。");
    for(const auto&v:o["nodes"].toArray()){check(v.isObject(),"节点数据无效。");auto n=v.toObject();check(n["hinge"].isBool()&&(n["support"].isNull()||n["support"].isString()),"节点连接/支座数据无效。");
        Node node{text(n,"id"),{number(n,"x"),number(n,"y")},n["hinge"].toBool(),n["support"].toString()};
        if(n.contains("supportDirection"))node.supportDirection=text(n,"supportDirection");
        m.nodes.push_back(node);m.nextNode=std::max(m.nextNode,node.id.mid(1).toInt()+1);}
    for(const auto&v:o["members"].toArray()){check(v.isObject(),"杆件数据无效。");auto q=v.toObject();Member x{text(q,"id"),text(q,"a"),text(q,"b")};m.members.push_back(x);m.nextMember=std::max(m.nextMember,x.id.mid(1).toInt()+1);}
    if(ver==1){check(o["loads"].isUndefined()||(o["loads"].isArray()&&o["loads"].toArray().isEmpty()),"旧版文件不应包含载荷。");}
    else for(const auto&v:o["loads"].toArray()){
        check(v.isObject(),"载荷数据无效。");auto q=v.toObject();Load l;l.id=text(q,"id");l.type=text(q,"type");check(!(ver==2&&l.type=="moment"),"version 2 文件不支持力偶。");
        if(q.contains("nodeId")){l.nodeId=text(q,"nodeId");check(!q.contains("memberId")&&!q.contains("t"),"载荷不能同时引用节点和杆件。");}else{l.memberId=text(q,"memberId");if(l.type=="uniform"){l.start=number(q,"start");l.end=number(q,"end");}else l.t=number(q,"t");}
        for(const auto&key:l.componentKeys()){if(ver>=4&&q[key].isString())l.setComponent(key,q[key].toString());else l.setComponent(key,number(q,key));}
        if(l.type=="moment"&&q.contains("splitSide"))l.splitSide=text(q,"splitSide");
        m.loads.push_back(l);m.nextLoad=std::max(m.nextLoad,l.id.mid(1).toInt()+1);
    }
    if(ver<7)for(const auto&n:m.nodes)check(!n.hinge||m.degree(n.id)<=2,"多杆内铰须使用 version 7 保存。");
    m.validate();return m;
}
Model Model::example(const QString& type) {
    if(type=="inclined_cantilever"||type=="inclined_uniform"||type=="inclined_symbolic"){
        Model m;m.name=type=="inclined_cantilever"?"斜杆：3-4-5 悬臂受力":type=="inclined_uniform"?"斜杆：沿实际杆长的均布荷载":"斜杆：符号长度与混合荷载";
        m.addMember({0,0},{3,4});m.setSupport("N1","fixed");m.setSupportDirection("N1","left");
        if(type=="inclined_symbolic")m.setLengthParameter("a");
        if(type!="inclined_uniform"){Load p;p.type="point";p.nodeId="N2";p.fy=-10;if(type=="inclined_symbolic")p.setComponent("fy",QString("-F"));m.addLoad(p);}
        if(type!="inclined_cantilever"){Load q;q.type="uniform";q.memberId="M1";q.qy=-2;if(type=="inclined_symbolic")q.setComponent("qy",QString("-q"));m.addLoad(q);}
        if(type=="inclined_symbolic"){Load c;c.type="moment";c.memberId="M1";c.t=.5;c.setComponent("mz",QString("C"));m.addLoad(c);}
        return m;
    }
    if(type=="inclined_triangle"){
        Model m;m.name="三角形铰接结构：顶点受力";m.addStructure("triangle",{0,0},6,4,true,true);
        Load p;p.type="point";p.nodeId="N3";p.fy=-10;m.addLoad(p);return m;
    }
    if(type=="inclined_chain"){
        Model m;m.name="斜向共线组合：内铰两侧整体内力图";m.addMember({0,0},{3,4});m.addMember({3,4},{6,8});
        m.setSupport("N1","fixed");m.setSupportDirection("N1","left");m.setSupport("N3","roller");m.toggleHinge("N2");
        Load p;p.type="point";p.memberId="M2";p.fy=-10;m.addLoad(p);return m;
    }
    if(type=="multi_hinge"||type=="multi_hinge_symbolic"){
        Model m;m.name="三杆共铰 · "+QString(type=="multi_hinge"?"数值":"符号");m.addMember({-4,0},{0,0});m.addMember({0,0},{4,0});m.addMember({0,0},{0,3});m.toggleHinge("N2");m.setSupport("N1","pin");m.setSupport("N3","roller");m.setSupport("N4","pin");
        const bool symbolic=type=="multi_hinge_symbolic";if(symbolic)m.setLengthParameter("a");
        Load l;l.type="point";l.memberId="M1";l.fy=-8;if(symbolic)l.setComponent("fy",QString("-F"));m.addLoad(l);
        l=Load{};l.type="point";l.memberId="M2";l.fy=-6;if(symbolic)l.setComponent("fy",QString("-P"));m.addLoad(l);
        l=Load{};l.type="point";l.memberId="M3";l.fx=3;l.fy=0;if(symbolic)l.setComponent("fx",QString("H"));m.addLoad(l);
        l=Load{};l.type="point";l.nodeId="N2";l.fx=2;l.fy=-5;if(symbolic){l.setComponent("fx",QString("T"));l.setComponent("fy",QString("-V"));}m.addLoad(l);return m;
    }
    if(type=="axial_numeric"||type=="axial_symbolic"){
        const bool symbols=type=="axial_symbolic";auto m=Model::example(symbols?"chain_symbolic":"chain_numeric");m.loads.clear();m.nextLoad=1;
        m.name=symbols?"符号轴力：铰接整段 4*a":"轴力示例：受拉与受压";
        Load q;q.type="uniform";q.memberId="M1";q.qy=0;
        if(symbols)q.setComponent("qx",QString("p"));else q.qx=2;m.addLoad(q);
        Load f;f.type="point";f.memberId="M2";f.fy=0;f.t=.5;
        if(symbols)f.setComponent("fx",QString("F"));else f.fx=6;m.addLoad(f);
        Load end;end.type="point";end.nodeId="N3";end.fy=0;
        if(symbols)end.setComponent("fx",QString("-P"));else end.fx=-2;m.addLoad(end);return m;
    }
    if(type=="chain_numeric"||type=="chain_symbolic"){
        const bool symbols=type=="chain_symbolic";Model m;
        m.name=symbols?"铰接组合梁：2*a + 2*a":"铰接组合梁：两段连续内力图";
        m.addMember({0,0},{2,0});m.addMember({2,0},{4,0});
        m.setSupport("N1","fixed");m.setSupportDirection("N1","left");m.setSupport("N3","roller");m.toggleHinge("N2");
        if(symbols)m.setLengthParameter("a");
        Load p;p.type="point";p.memberId="M2";p.t=.5;
        if(symbols)p.setComponent("fy",QString("-F"));else p.fy=-10;
        m.addLoad(p);Load q;q.type="uniform";q.memberId="M1";
        if(symbols)q.setComponent("qy",QString("-q"));else q.qy=-2;
        m.addLoad(q);return m;
    }
    if(type=="length_point"||type=="length_uniform"||type=="length_mixed"){
        auto m=Model::example(type=="length_point"?"symbol_point":type=="length_uniform"?"symbol_uniform":"symbol_mixed");
        m.setMemberLength("M1","4*a");m.name=type=="length_point"?"符号杆长：4*a 梁受集中力 F":type=="length_uniform"?"符号杆长：4*a 梁受均布荷载 q":"符号杆长：4*a 梁受混合荷载";return m;
    }
    if(type=="symbol_point"||type=="symbol_uniform"||type=="symbol_couple"||type=="symbol_mixed"){
        auto m=Model::example("beam");m.name=type=="symbol_point"?"符号示例：集中力 F":type=="symbol_uniform"?"符号示例：均布荷载 q":type=="symbol_couple"?"符号示例：力偶 q*a^2":"符号示例：混合荷载";
        if(type=="symbol_point"||type=="symbol_mixed"){Load load;load.type="point";load.memberId="M1";load.t=.5;load.setComponent("fy",QString("-F"));m.addLoad(load);}
        if(type=="symbol_uniform"||type=="symbol_mixed"){Load load;load.type="uniform";load.memberId="M1";load.setComponent("qy",QString("-q"));m.addLoad(load);}
        if(type=="symbol_couple"||type=="symbol_mixed"){Load load;load.type="moment";load.memberId="M1";load.t=type=="symbol_mixed"?1./3:.5;load.setComponent("mz",QString("q*a^2"));m.addLoad(load);}
        return m;
    }
    if(type.startsWith("moment_")){
        const QString base=type=="moment_cantilever"?"cantilever_h":type=="moment_couple"?"beam":"shear_"+type.mid(7);
        Model m=Model::example(base);
        if(type=="moment_couple"){Load load;load.type="moment";load.memberId="M1";load.t=.5;load.mz=12;m.addLoad(load);}
        m.name=type=="moment_point"?"弯矩示例：简支梁跨中集中力":type=="moment_uniform"?"弯矩示例：简支梁均布载荷":type=="moment_cantilever"?"弯矩示例：水平悬臂梁":type=="moment_vertical"?"弯矩示例：竖直悬臂杆":type=="moment_portal"?"弯矩示例：三铰刚架":"弯矩示例：跨中集中力偶";
        return m;
    }
    if(type=="shear_point"||type=="shear_uniform"||type=="shear_vertical"||type=="shear_portal"){
        Model m=Model::example(type=="shear_portal"?"portal":type=="shear_vertical"?"cantilever_v":"beam");
        if(type=="shear_vertical"){m.name="剪力示例：竖直悬臂杆";return m;}
        Load load;
        if(type=="shear_uniform"){m.name="剪力示例：简支梁均布载荷";load.type="uniform";load.memberId="M1";load.qy=-2;}
        else if(type=="shear_portal"){m.name="剪力示例：三铰刚架";load.type="point";load.nodeId="N3";load.fy=-10;}
        else{m.name="剪力示例：简支梁跨中集中力";load.type="point";load.memberId="M1";load.t=.5;load.fy=-10;}
        m.addLoad(load);return m;
    }
    Model m;
    if(type=="portal") {m.name="三铰刚架示例";QVector<QPointF> p{{0,0},{0,4},{3,4},{6,4},{6,0}};for(int i=0;i<4;++i)m.addMember(p[i],p[i+1]);m.setSupport("N1","pin");m.setSupport("N5","pin");m.toggleHinge("N3");}
    else if(type=="cantilever_h"||type=="cantilever_v"){
        bool horizontal=type=="cantilever_h";m.name=horizontal?"水平悬臂梁示例":"竖直悬臂杆示例";
        m.addMember({0,0},horizontal?QPointF(6,0):QPointF(0,4));m.setSupport("N1","fixed");m.setSupportDirection("N1",horizontal?"left":"down");
        Load l;l.type="point";l.nodeId="N2";l.fx=horizontal?0:10;l.fy=horizontal?-10:0;m.addLoad(l);
    }
    else {m.name=type=="loaded"?"集中力与均布载荷示例":type=="couples"?"顺逆时针力偶示例":"简支梁示例";m.addMember({0,0},{6,0});m.setSupport("N1","pin");m.setSupport("N2","roller");
        if(type=="loaded"){Load f;f.type="point";f.memberId="M1";f.t=2.35/6;m.addLoad(f);Load q;q.type="uniform";q.memberId="M1";q.start=.5;m.addLoad(q);}
        if(type=="couples"){Load c;c.type="moment";c.memberId="M1";c.t=1./3;m.addLoad(c);c.mz=-8;c.t=2./3;c.splitSide="end";m.addLoad(c);}}
    return m;
}

Load Model::relocatedLoad(const QString&id,const QString&target,double t)const{
    check(std::isfinite(t)&&t>=0&&t<=1,"荷载位置须在杆件范围内。");
    const auto&bar=member(target);Load next=load(id);const double destinationLength=length(target);
    if(next.type=="uniform"){
        const double span=(next.end-next.start)*length(next.memberId);
        check(span<=destinationLength+1e-9,"目标杆件短于均布荷载区段，无法保持原区段长度。");
        const double start=std::clamp(t*destinationLength-span/2,0.,std::max(0.,destinationLength-span));
        next.nodeId.clear();next.memberId=target;next.start=start/destinationLength;next.end=std::min(1.,(start+span)/destinationLength);
    }else{
        const bool wasNodal=!next.nodeId.isEmpty();next.nodeId.clear();next.memberId=target;next.t=t;
        if(wasNodal&&(t<=1e-10||t>=1-1e-10)){
            const auto&joint=node(t<.5?bar.a:bar.b);
            if(next.type!="moment"||!joint.hinge){next.nodeId=joint.id;next.memberId.clear();}
        }
        next.splitSide=t>=.5?"end":"start";
    }
    validateLoad(next);return next;
}
void Model::moveLoad(const QString&id,const QString&memberId,double t){updateLoad(id,relocatedLoad(id,memberId,t));}
