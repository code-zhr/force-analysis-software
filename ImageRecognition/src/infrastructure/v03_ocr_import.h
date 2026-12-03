#pragma once
#include "vision.h"
#include <QJsonObject>

// Converts accepted V0.3 text only. The complete OCR record remains evidence.
// Review-needed text is displayed to the user, never silently promoted here.
OcrAnalysis importV03Ocr(const QJsonObject &record, cv::Size imageSize,
                         const StructureAnalysis &structure, const LoadAnalysis &loads);
