#include "infrastructure/dual_engine_fusion.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
QJsonObject makeRecord(const QString &status, const QString &paddle, const QString &qwen,
                       const QString &cleaned = QStringLiteral("q"),
                       const QJsonArray &box = QJsonArray{50, 10, 65, 25}) {
    QJsonObject paddleRaw{{"text", paddle}, {"score", 0.91}};
    QJsonObject qwenRaw;
    if (!qwen.isNull() && !qwen.isEmpty()) qwenRaw.insert("text", qwen);
    return QJsonObject{
        {"image_size", QJsonObject{{"width", 200}, {"height", 100}}},
        {"items", QJsonArray{QJsonObject{{"region_id", 1}, {"status", status},
            {"cleaned_text", cleaned}, {"bbox_xyxy", box},
            {"paddle_raw", paddleRaw}, {"qwen_raw", qwenRaw}}}}
    };
}
OcrAnalysis tessResult(const QString &text, cv::Rect box = cv::Rect(51, 11, 13, 12)) {
    OcrAnalysis result; result.engineAvailable = true; result.initialized = true;
    if (!text.isNull() && !text.isEmpty()) {
        OcrTextCandidate candidate;
        candidate.rawText = text.toStdString();
        candidate.normalizedText = text.toStdString();
        candidate.displayText = text.toStdString();
        candidate.boundingBox = box;
        candidate.confidence = 88.0;
        candidate.category = OcrCategory::LoadSymbol;
        result.candidates.push_back(candidate);
    }
    return result;
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        StructureAnalysis structure; structure.beamFound = true;
        structure.beamStart = {0, 50}; structure.beamEnd = {199, 50};
        LoadAnalysis loads;

        // All three independent readings agree on the same region.
        auto exact = fuseDualEngineOcr(tessResult("q"), makeRecord("recognized", "q", "q"),
                                       {200, 100}, structure, loads);
        require(exact.analysis.candidates.size() == 1, "exact agreement did not produce one candidate");
        require(exact.evidence["regions"].toArray()[0].toObject()["status"].toString() == "agreement",
                "three-source exact agreement was not marked agreement");
        require(exact.analysis.candidates[0].sourceEngine == "PaddleOCR + Qwen + Tesseract",
                "three-source provenance is incorrect");

        // A 2:1 vote resolves a V0.3 review-needed item, without discarding the dissent.
        auto majority = fuseDualEngineOcr(tessResult("q"), makeRecord("review_needed", "9", "q"),
                                          {200, 100}, structure, loads);
        require(majority.analysis.candidates.size() == 1, "majority vote did not produce one model candidate");
        require(majority.evidence["regions"].toArray()[0].toObject()["status"].toString() == "majority_agreement",
                "2:1 vote was not marked majority agreement");
        require(majority.evidence["regions"].toArray()[0].toObject()["paddle_text"].toString() == "9",
                "dissenting Paddle reading was lost");
        require(majority.analysis.candidates[0].sourceEngine == "Qwen + Tesseract",
                "supporting engine provenance is incorrect");
        require(majority.analysis.candidates[0].eligibleForDraft,
                "majority candidate was not marked eligible for draft");

        // Conflicts are evidence only and must not enter the model builder.
        auto conflict = fuseDualEngineOcr(tessResult("im"), makeRecord("recognized", "D", ""),
                                          {200, 100}, structure, loads);
        require(conflict.analysis.candidates.empty(), "conflicting readings leaked into model candidates");
        require(conflict.evidence["regions"].toArray()[0].toObject()["status"].toString() == "conflict_review",
                "conflict status missing");

        // A formula prefix match (qa vs qa²) is not equality.
        auto partial = fuseDualEngineOcr(tessResult("qa"), makeRecord("recognized", "$$q^{}$", "qa²", "qa²"),
                                         {200, 100}, structure, loads);
        require(partial.analysis.candidates.empty(), "partial formula was auto-accepted");
        require(partial.evidence["regions"].toArray()[0].toObject()["status"].toString() == "partial_support_review",
                "partial formula status missing");

        // Existing V0.3 recognized candidates remain available when Tesseract has no spatial match.
        auto legacySingle = fuseDualEngineOcr(tessResult(""), makeRecord("recognized", "3a", "", "3a"),
                                              {200, 100}, structure, loads);
        require(legacySingle.analysis.candidates.size() == 1, "recognized V0.3 single-source candidate was dropped");
        require(legacySingle.analysis.candidates[0].fusionStatus == "single_engine_review",
                "single-source provenance missing");
        require(legacySingle.analysis.candidates[0].category == OcrCategory::Dimension,
                "dimension label 3a was misclassified");

        // V0.3 review-needed single-source text is preserved in evidence but not promoted.
        auto uncertainSingle = fuseDualEngineOcr(tessResult(""), makeRecord("review_needed", "3a", "", "3a"),
                                                 {200, 100}, structure, loads);
        require(uncertainSingle.analysis.candidates.empty(), "review-needed single source was promoted");

        // Tesseract can contribute a text region not detected by PaddleOCR.
        auto extra = fuseDualEngineOcr(tessResult("q", cv::Rect(150, 70, 15, 12)),
                                       makeRecord("recognized", "a", "", "a"),
                                       {200, 100}, structure, loads);
        require(extra.analysis.candidates.size() == 2, "Tesseract-only extra candidate was not added");
        require(extra.evidence["unmatched_tesseract"].toArray().size() == 1,
                "Tesseract-only omission evidence missing");

        auto nonText = fuseDualEngineOcr(tessResult(""), makeRecord("non_text", "→", "", ""),
                                         {200, 100}, structure, loads);
        require(nonText.analysis.candidates.empty(), "known graphic-only region became OCR text");
        require(nonText.evidence["regions"].toArray()[0].toObject()["status"].toString() == "non_text",
                "graphic-only region was incorrectly reported as an OCR conflict");

        bool badSize = false;
        try { (void)fuseDualEngineOcr(tessResult("q"), makeRecord("recognized", "q", "q"),
                                     {199, 100}, structure, loads); }
        catch (...) { badSize = true; }
        require(badSize, "mismatched source image dimensions were accepted");

        bool missingTess = false;
        try { OcrAnalysis unavailable; (void)fuseDualEngineOcr(unavailable, makeRecord("recognized", "q", "q"),
                                                               {200, 100}, structure, loads); }
        catch (...) { missingTess = true; }
        require(missingTess, "fusion accepted an unavailable Tesseract engine");

        std::cout << "dual engine fusion tests: 10 scenarios passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
