#include "dimensions.h"
#include <QMap>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
double project(QPointF p,QPointF origin,QPointF unit){return QPointF::dotProduct(p-origin,unit);}
bool near(double a,double b){return std::abs(a-b)<=1e-9+32*std::numeric_limits<double>::epsilon()*std::max(std::abs(a),std::abs(b));}
QString nodeName(const Node&n){
    return (n.hinge?"内铰 ":n.support=="pin"?"铰支座 ":n.support=="roller"?"活动铰支座 ":n.support=="fixed"?"固定端 ":"端节点 ")+n.id;
}
}
QVector<DimensionChain> Dimensions::chains(const Model&model){
    QVector<DimensionChain> out;QMap<QString,QVector<int>> adjacent;
    for(int i=0;i<model.members.size();++i){adjacent[model.members[i].a]<<i;adjacent[model.members[i].b]<<i;}
    QSet<int> visited;QMap<QString,int> memberChain;QMap<QString,QVector<int>> nodeChains;
    for(int seed=0;seed<model.members.size();++seed){
        if(visited.contains(seed))continue;
        const auto&initial=model.members[seed];const auto origin=model.node(initial.a).p;
        auto unit=model.node(initial.b).p-origin;const double initialLength=std::hypot(unit.x(),unit.y());if(initialLength==0)continue;
        unit/=initialLength;if(unit.x()<-1e-9||(std::abs(unit.x())<=1e-9&&unit.y()<0))unit=-unit;
        QVector<int> queue{seed};QSet<QString> nodes;DimensionChain chain;chain.tangent=unit;
        for(int at=0;at<queue.size();++at){const int index=queue[at];if(visited.contains(index))continue;
            visited.insert(index);const auto&bar=model.members[index];chain.memberIds<<bar.id;nodes<<bar.a<<bar.b;
            for(const auto&id:{bar.a,bar.b})for(int next:adjacent.value(id)){
                if(visited.contains(next))continue;
                const auto&other=model.members[next];auto d=model.node(other.b).p-model.node(other.a).p;const double len=std::hypot(d.x(),d.y());
                if(len>0&&std::abs(d.x()*unit.y()-d.y()*unit.x())<=1e-8*len)queue<<next;
            }
        }
        double low=std::numeric_limits<double>::infinity(),high=-low;
        for(const auto&id:nodes){const double s=project(model.node(id).p,origin,unit);low=std::min(low,s);high=std::max(high,s);}
        chain.start=origin+unit*low;chain.end=origin+unit*high;chain.length=high-low;
        chain.nodeIds=nodes.values();chain.nodeIds.sort();
        for(const auto&id:chain.nodeIds){chain.cuts<<std::clamp(project(model.node(id).p,chain.start,unit),0.,chain.length);nodeChains[id]<<out.size();}
        for(const auto&id:chain.memberIds)memberChain[id]=out.size();
        out.push_back(std::move(chain));
    }
    for(const auto&load:model.loads){
        QVector<int> targets;if(!load.memberId.isEmpty()){if(memberChain.contains(load.memberId))targets<<memberChain[load.memberId];}else targets=nodeChains.value(load.nodeId);
        for(int index:targets){auto&chain=out[index];
            auto add=[&](QPointF p){chain.cuts<<std::clamp(project(p,chain.start,chain.tangent),0.,chain.length);};
            if(load.type=="uniform"){add(model.pointAt(load.memberId,load.start));add(model.pointAt(load.memberId,load.end));}
            else add(model.position(load));
        }
    }
    for(auto&chain:out){chain.cuts<<0<<chain.length;std::sort(chain.cuts.begin(),chain.cuts.end());chain.cuts.erase(std::unique(chain.cuts.begin(),chain.cuts.end(),near),chain.cuts.end());}
    return out;
}
QVector<DimensionChain> Dimensions::diagramChains(const Model&model){
    QVector<DimensionChain> result;
    for(auto chain:chains(model)){
        if(chain.memberIds.size()<2)continue;
        std::sort(chain.memberIds.begin(),chain.memberIds.end(),[&](const QString&a,const QString&b){
            const auto&ma=model.member(a);const auto&mb=model.member(b);
            const double sa=std::min(project(model.node(ma.a).p,chain.start,chain.tangent),project(model.node(ma.b).p,chain.start,chain.tangent));
            const double sb=std::min(project(model.node(mb.a).p,chain.start,chain.tangent),project(model.node(mb.b).p,chain.start,chain.tangent));
            return sa<sb;
        });
        result.push_back(std::move(chain));
    }
    return result;
}
QVector<LoadDistance> Dimensions::loadDistances(const Model&model,const Load&load){
    QVector<LoadDistance> out;
    for(const auto&chain:chains(model)){
        if(load.memberId.isEmpty()?!chain.nodeIds.contains(load.nodeId):!chain.memberIds.contains(load.memberId))continue;
        QVector<QPair<double,QString>> anchors;
        for(const auto&id:chain.nodeIds){const auto&node=model.node(id);const double s=project(node.p,chain.start,chain.tangent);
            if(node.hinge||!node.support.isEmpty()||near(s,0)||near(s,chain.length))anchors.push_back({s,id});
        }
        std::sort(anchors.begin(),anchors.end(),[](const auto&a,const auto&b){return a.first<b.first;});if(anchors.size()<2)continue;
        const bool horizontal=std::abs(chain.tangent.y())<1e-8,vertical=std::abs(chain.tangent.x())<1e-8;
        auto add=[&](QPointF p,QString position){const double s=std::clamp(project(p,chain.start,chain.tangent),0.,chain.length);int left=0,right=anchors.size()-1;
            // At an interior hinge, show its neighbouring reference points.
            for(int i=0;i<anchors.size();++i){if(anchors[i].first<s&&!near(anchors[i].first,s))left=i;if(anchors[i].first>s&&!near(anchors[i].first,s)){right=i;break;}}
            if(near(s,0))left=0;
            if(near(s,chain.length))right=anchors.size()-1;
            out.push_back({position,(horizontal?"左侧":vertical?"下侧":"起侧")+nodeName(model.node(anchors[left].second)),(horizontal?"右侧":vertical?"上侧":"终侧")+nodeName(model.node(anchors[right].second)),std::max(0.,s-anchors[left].first),std::max(0.,anchors[right].first-s)});
        };
        if(load.type=="uniform"){add(model.pointAt(load.memberId,load.start),"区段起点");add(model.pointAt(load.memberId,load.end),"区段终点");}
        else add(model.position(load),horizontal?"水平杆":vertical?"竖直杆":"杆段");
    }
    return out;
}
