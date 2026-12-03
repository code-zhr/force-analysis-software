#include "recognition_workflow.h"
#include "infrastructure/v03_ocr_import.h"
#include "infrastructure/dual_engine_fusion.h"
#include <stdexcept>
#include <utility>

RecognitionResult RecognitionWorkflow::run(const cv::Mat &image, const QJsonObject &v03Record, bool fuseEngines) const
{
    if (image.empty()) throw std::invalid_argument("Recognition requires a non-empty image");
    RecognitionResult r;
    // Preserve V0.8.3's order and preview fallbacks exactly.
    r.detection = detectStructureLines(image);
    r.structure = analyzeMainBeam(image);
    r.loads = analyzeLoads(image, r.structure);
    const cv::Mat &base = !r.loads.annotated.empty() ? r.loads.annotated
        : (!r.structure.annotated.empty() ? r.structure.annotated
           : (!r.detection.annotated.empty() ? r.detection.annotated : image));
    if (v03Record.isEmpty()) {
        r.ocr = analyzeStructuralText(image, base, r.structure, r.loads);
    } else if (fuseEngines) {
        const auto tesseract = analyzeStructuralText(image, base, r.structure, r.loads);
        auto fused = fuseDualEngineOcr(tesseract, v03Record, image.size(), r.structure, r.loads);
        r.ocr = std::move(fused.analysis);
        r.fusionEvidence = std::move(fused.evidence);
    } else {
        r.ocr = importV03Ocr(v03Record, image.size(), r.structure, r.loads);
    }
    r.draft = buildStructuralModelDraft(r.structure, r.loads, r.ocr);
    const cv::Mat &preview = !r.ocr.annotated.empty() ? r.ocr.annotated : base;
    r.preview = annotateModelDraftOverlay(preview, r.draft);
    return r;
}
