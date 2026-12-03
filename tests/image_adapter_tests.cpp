#include "imageimportmodel.h"
#include "symbolic.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <iostream>
#include <functional>
#include <cmath>

namespace {
void require(bool yes){if(!yes)throw std::runtime_error("assertion failed");}
void close(double a,double b){require(std::abs(a-b)<1e-7);}
void rejects(const std::function<void()> &f){bool failed=false;try{f();}catch(const std::exception &){failed=true;}require(failed);}
QJsonObject fixture(){
    QJsonArray ns,ms;
    for(int i=0;i<3;++i)ns.append(QJsonObject{{"id",QString("N%1").arg(i+1)},{"x_px",10+100*i},{"y_px",40}});
    for(int i=0;i<2;++i)ms.append(QJsonObject{{"id",QString("MB%1").arg(i+1)},{"start_node_id",QString("N%1").arg(i+1)},{"end_node_id",QString("N%1").arg(i+2)},{"symbolic_length",i==0?"a":"3*a"},{"dimension_source","ocr"}});
    QJsonArray supports{QJsonObject{{"node_id","N1"},{"type","pinned_support_candidate"}},QJsonObject{{"node_id","N3"},{"type","roller_support_candidate"}}};
    QJsonArray loads{QJsonObject{{"id","LD1"},{"kind","distributed_load_candidate"},{"normalized_expression","q"},{"direction","down"},{"member_ids",QJsonArray{"MB1","MB2"}},{"start_x_px",60},{"end_x_px",160}}};
    return {{"format","rodstudio-image-detection"},{"source_image","a completely arbitrary name.png"},{"model_draft",QJsonObject{{"beam_found",true},{"nodes",ns},{"members",ms},{"supports",supports},{"loads",loads}}}};
}
}
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);int count=0;
    auto test=[&](const char *name,const std::function<void()> &f){try{f();++count;std::cout<<"PASS "<<name<<'\n';}catch(const std::exception &e){std::cerr<<"FAIL "<<name<<": "<<e.what()<<'\n';throw;}};
    try{
    test("unconfirmed candidates cannot become a solver model",[]{auto r=makeImageReview(fixture());rejects([&]{confirmedImageModel(r);});});
    test("partial uniform extents and symbolic scale survive a roundtrip",[]{auto r=makeImageReview(fixture());r.confirmed=true;auto m=confirmedImageModel(r);require(m.nodes.size()==3&&m.loads.size()==2&&m.lengthParameter=="a");close(m.nodes[2].p.x(),4);close(m.loads[0].start,.5);close(m.loads[0].end,1);close(m.loads[1].start,0);close(m.loads[1].end,.5);require(!m.nodes[1].hinge);require(Model::fromJson(m.toJson()).toJson()==m.toJson());
        const auto result=SymbolicSolver::calculate(m,m.nodes[0].p,m.nodes[2].p);require(result.reactions.size()==2);for(const auto &rx:result.reactions)close(rx.fy.evaluate({{"a",2},{"q",3}}),rx.nodeId=="N1"?7.5:4.5);
    });
    test("missing lengths loads directions and unknown supports stay unknown",[]{auto base=makeImageReview(fixture());base.confirmed=true;auto r=base;r.members[0].length.clear();rejects([&]{confirmedImageModel(r);});r=base;r.loads[0].magnitude.clear();rejects([&]{confirmedImageModel(r);});r=base;r.loads[0].direction="unknown";rejects([&]{confirmedImageModel(r);});r=base;r.nodes[0].support="unknown";rejects([&]{confirmedImageModel(r);});});
    test("units cannot silently mix numeric and symbolic geometry",[]{auto r=makeImageReview(fixture());r.confirmed=true;for(const auto &s:QStringList{"2","a^2","b","-a","0"}){auto bad=r;bad.members[0].length=s;rejects([&]{confirmedImageModel(bad);});}r.members[0].length="a/2";close(confirmedImageModel(r).nodes[1].p.x(),.5);});
    test("numeric geometry and excluded candidate handling",[]{auto r=makeImageReview(fixture());r.confirmed=true;r.members[0].length="2";r.members[1].length="6";r.loads[0].included=false;r.loads[0].magnitude.clear();auto m=confirmedImageModel(r);require(m.lengthParameter.isEmpty()&&m.loads.size()==1);close(m.nodes[2].p.x(),8);require(imageReviewJson(r)["loads"].toArray()[0].toObject()["included"]==false);});
    test("point sign and couple side are preserved",[]{auto r=makeImageReview(fixture());r.loads.clear();r.confirmed=true;r.loads.push_back({"manual","point","N2","F","left","","",true});r.loads.push_back({"manual2","moment","MB2","M_c=q*a^2","clockwise","0","",true});auto m=confirmedImageModel(r);require(m.loads[0].componentText("fx")=="-F");close(m.loads[0].fy,0);close(m.loads[1].expression("mz").evaluate({{"q",2},{"a",3}}),-18);r.nodes[1].hinge=true;r.loads[1].target="N2";rejects([&]{confirmedImageModel(r);});});
    test("invalid topology and partial evidence are refused",[]{auto root=fixture();auto d=root["model_draft"].toObject();d.remove("loads");root["model_draft"]=d;rejects([&]{makeImageReview(root);});root=fixture();d=root["model_draft"].toObject();auto ns=d["nodes"].toArray();auto n=ns[1].toObject();n["y_px"]=90;ns[1]=n;d["nodes"]=ns;root["model_draft"]=d;rejects([&]{makeImageReview(root);});});
    if(argc>1)test("four historical drafts can be reviewed without changing sources",[&]{for(const auto &name:QStringList{"sample_01_simply_supported","sample_02_overhanging_beam","sample_03_point_and_uniform","sample_04_cantilever"}){
        QFile f(QString::fromLocal8Bit(argv[1])+"/ImageRecognition/baseline/v0.8.3/"+name+"_model_draft.json");require(f.open(QIODevice::ReadOnly));auto r=makeImageReview(QJsonDocument::fromJson(f.readAll()).object());r.confirmed=true;
        // This is a review exercise, not an automatic-recognition accuracy claim.
        for(auto &b:r.members)if(b.length.isEmpty())b.length="a";
        for(auto &l:r.loads){if(l.magnitude.isEmpty())l.magnitude="M";if(l.direction=="unknown")l.direction=l.type=="moment"?"counterclockwise":"down";}
        auto m=confirmedImageModel(r);require(Model::fromJson(m.toJson()).toJson()==m.toJson());SymbolicSolver::calculate(m,m.nodes.first().p,m.nodes.last().p);
    }});
    std::cout<<count<<" adapter scenarios passed\n";return 0;
    }catch(...){return 1;}
}
