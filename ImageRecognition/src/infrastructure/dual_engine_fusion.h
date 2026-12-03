#pragma once

#include "vision.h"
#include <QJsonObject>

struct DualEngineFusionResult {
    OcrAnalysis analysis;
    QJsonObject evidence;
};

// Conservatively combines Tesseract candidates with PaddleOCR/Qwen readings
// from a V0.3 single-image record. Conflicts and partial formula matches are
// retained in evidence but are not promoted into the model-building candidates.
DualEngineFusionResult fuseDualEngineOcr(const OcrAnalysis &tesseract,
                                         const QJsonObject &v03Record,
                                         cv::Size imageSize,
                                         const StructureAnalysis &structure,
                                         const LoadAnalysis &loads);
