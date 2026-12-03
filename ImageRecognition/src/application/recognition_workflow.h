#pragma once
#include "model.h"
#include <QJsonObject>

// A per-run value. It owns candidate data; OpenCV matrices retain their buffers.
// Successful execution still produces unconfirmed candidates, not a solver model.
struct RecognitionResult {
    DetectionResult detection;
    StructureAnalysis structure;
    LoadAnalysis loads;
    OcrAnalysis ocr;
    StructuralModelDraft draft;
    cv::Mat preview;
    QJsonObject fusionEvidence;
};

class RecognitionWorkflow {
public:
    RecognitionResult run(const cv::Mat &image, const QJsonObject &v03Record = {},
                          bool fuseEngines = false) const;
};
