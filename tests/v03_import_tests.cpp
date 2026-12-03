#include "infrastructure/v03_ocr_import.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <iostream>
#include <functional>
#include <stdexcept>

int main(int argc,char **argv){QCoreApplication app(argc,argv);try{
    QJsonArray items;
    for(const auto &status:QStringList{"recognized","review_needed","non_text","recognition_error"})items.append(QJsonObject{{"status",status},{"cleaned_text","q"},{"bbox_xyxy",QJsonArray{50,10,60,20}},{"paddle_raw",QJsonObject{{"score",.92}}}});
    QJsonObject record{{"image_size",QJsonObject{{"width",200},{"height",100}}},{"items",items}};
    StructureAnalysis s;s.beamFound=true;s.beamStart={0,40};s.beamEnd={199,40};LoadAnalysis loads;LoadCandidate l;l.kind=LoadKind::Distributed;l.startPoint={0,25};l.endPoint={199,25};loads.candidates.push_back(l);
    const auto o=importV03Ocr(record,{200,100},s,loads);
    if(o.candidates.size()!=1||o.candidates[0].rawText!="q"||o.candidates[0].associationType!=OcrAssociationType::Load)throw std::runtime_error("uncertain text leaked into accepted candidates");
    bool failed=false;try{importV03Ocr(record,{199,100},s,loads);}catch(...){failed=true;}if(!failed)throw std::runtime_error("wrong image dimensions accepted");
    auto item=items[0].toObject();item["bbox_xyxy"]=QJsonArray{50,10,201,20};record["items"]=QJsonArray{item};failed=false;try{importV03Ocr(record,{200,100},s,loads);}catch(...){failed=true;}if(!failed)throw std::runtime_error("out-of-bounds text accepted");
    std::cout<<"V0.3 status, bounding boxes and image dimensions checked\n";return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
