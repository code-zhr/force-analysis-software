#pragma once
#include "model.h"
#include <QJsonObject>
#include <QString>

// Optional pointers preserve exports from the GUI's individual processing steps.
// The referenced objects must outlive the call; the serializer retains no state.
struct ResultExportView {
    QString sourcePath;
    cv::Size imageSize;
    const DetectionResult &detection;
    const StructureAnalysis *structure = nullptr;
    const LoadAnalysis *loads = nullptr;
    const OcrAnalysis *ocr = nullptr;
    const StructuralModelDraft *draft = nullptr;
};

// The legacy JSON contract remains version 0.8.3; application version is separate.
QJsonObject makeLegacyResultJson(const ResultExportView &view);
bool writeLegacyResultJson(const QString &path, const ResultExportView &view,
                           QString *error = nullptr);
