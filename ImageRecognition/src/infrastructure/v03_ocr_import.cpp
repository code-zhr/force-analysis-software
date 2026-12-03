#include "v03_ocr_import.h"
#include <QJsonArray>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
double segmentDistance(cv::Point2f p, cv::Point2f a, cv::Point2f b) {
    const auto d=b-a; const double n=d.dot(d);
    const double t=n>1e-9?std::clamp(double((p-a).dot(d))/n,0.0,1.0):0;
    return cv::norm(p-(a+d*float(t)));
}
void associate(OcrTextCandidate &c, const StructureAnalysis &s, const LoadAnalysis &loads) {
    const cv::Point2f p(c.boundingBox.x+c.boundingBox.width*.5F,c.boundingBox.y+c.boundingBox.height*.5F);
    const double beam=cv::norm(s.beamEnd-s.beamStart);
    double best=std::numeric_limits<double>::infinity(); int index=-1;
    auto offer=[&](int i,double distance){if(distance<best){best=distance;index=i;}};
    if(c.category==OcrCategory::LoadSymbol){
        const auto text=QString::fromStdString(c.normalizedText).toLower();
        int preferred=-1;
        if(text=="q")preferred=int(LoadKind::Distributed);
        else if(text.startsWith("f"))preferred=int(LoadKind::PointForce);
        else if(text.startsWith("m")||text.endsWith("a2"))preferred=int(LoadKind::Couple);
        const bool exists=std::any_of(loads.candidates.begin(),loads.candidates.end(),[&](const auto &l){return int(l.kind)==preferred;});
        for(size_t i=0;i<loads.candidates.size();++i){
            const auto &l=loads.candidates[i]; if(exists&&int(l.kind)!=preferred)continue;
            const auto target=l.kind==LoadKind::Distributed?(l.startPoint+l.endPoint)*.5F:l.applicationPoint;
            offer(int(i),cv::norm(p-target));
        }
        if(index>=0&&best<=std::max(24.0,beam*.55))c.associationType=OcrAssociationType::Load;
    }else if(c.category==OcrCategory::NodeLabel){
        for(size_t i=0;i<s.nodes.size();++i)offer(int(i),cv::norm(p-s.nodes[i].point));
        if(index>=0&&best<=std::max(12.0,beam*.18))c.associationType=OcrAssociationType::Node;
    }else{
        for(size_t i=0;i<s.members.size();++i){const auto &m=s.members[i];
            if(m.startNodeIndex<0||m.endNodeIndex<0||m.startNodeIndex>=int(s.nodes.size())||m.endNodeIndex>=int(s.nodes.size()))continue;
            offer(int(i),segmentDistance(p,s.nodes[m.startNodeIndex].point,s.nodes[m.endNodeIndex].point));
        }
        if(index>=0&&best<=std::max(30.0,beam*.35))c.associationType=OcrAssociationType::Member;
    }
    if(c.associationType!=OcrAssociationType::None){c.associatedIndex=index;c.associationDistance=best;}
}
}

OcrAnalysis importV03Ocr(const QJsonObject &record,cv::Size imageSize,const StructureAnalysis &s,const LoadAnalysis &loads){
    const auto size=record["image_size"].toObject();
    if(size["width"].toInt()!=imageSize.width||size["height"].toInt()!=imageSize.height||!record["items"].isArray())
        throw std::runtime_error("V0.3 OCR image dimensions or items are invalid");
    OcrAnalysis out;out.engineAvailable=true;out.initialized=true;
    out.message="V0.3 accepted text; complete raw evidence retained; requires human review";
    for(const auto &v:record["items"].toArray()){
        if(!v.isObject())throw std::runtime_error("Invalid V0.3 OCR item");
        const auto item=v.toObject(); if(item["status"].toString()!="recognized")continue;
        const auto raw=item["cleaned_text"].toString().trimmed();if(raw.isEmpty())continue;
        QString normalized=raw;normalized.remove(QRegularExpression("\\s+"));
        normalized.replace(QChar(0x00b2),"2");normalized.replace("^2","2");normalized.remove('*');
        OcrTextCandidate c;c.rawText=raw.toStdString();c.displayText=c.rawText;c.normalizedText=normalized.toStdString();
        if(QRegularExpression("^[A-D]$").match(normalized).hasMatch())c.category=OcrCategory::NodeLabel;
        else if(QRegularExpression("^[1-9]*[0-9]*a$").match(normalized).hasMatch())c.category=OcrCategory::Dimension;
        else c.category=OcrCategory::LoadSymbol;
        const auto box=item["bbox_xyxy"].toArray();
        if(box.size()!=4)throw std::runtime_error("V0.3 OCR bbox must have four coordinates");
        double x[4];for(int i=0;i<4;++i){if(!box[i].isDouble()||!std::isfinite(box[i].toDouble()))throw std::runtime_error("Invalid OCR bbox coordinate");x[i]=box[i].toDouble();}
        if(x[0]<0||x[1]<0||x[2]>imageSize.width||x[3]>imageSize.height||x[0]>=x[2]||x[1]>=x[3])throw std::runtime_error("OCR bbox lies outside the source image");
        c.boundingBox={int(std::floor(x[0])),int(std::floor(x[1])),int(std::ceil(x[2])-std::floor(x[0])),int(std::ceil(x[3])-std::floor(x[1]))};
        // Keep the original Paddle score; no synthetic VLM probability.
        const auto score=item["paddle_raw"].toObject()["score"];
        c.confidence=score.isDouble()?std::clamp(score.toDouble(),0.0,1.0)*100:0;
        c.fusionStatus="v03_recognized";
        c.paddleText=item["paddle_raw"].toObject()["text"].toString().toStdString();
        c.qwenText=item["qwen_raw"].toObject()["text"].toString().toStdString();
        QStringList sources;
        if(!QString::fromStdString(c.paddleText).trimmed().isEmpty())sources.append(QStringLiteral("PaddleOCR"));
        if(!QString::fromStdString(c.qwenText).trimmed().isEmpty())sources.append(QStringLiteral("Qwen"));
        c.sourceEngine=sources.isEmpty()?"V0.3 accepted candidate":sources.join(QStringLiteral(" + ")).toStdString();
        c.fusionReason="V0.3 已接受候选；仍需人工核对。";
        associate(c,s,loads);out.candidates.push_back(std::move(c));
    }
    return out;
}
