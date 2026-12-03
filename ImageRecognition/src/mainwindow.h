#pragma once

#include "vision.h"
#include "model.h"

#include <QImage>
#include <QMainWindow>
#include <QString>

class ImagePane;
class QLabel;
class QPushButton;

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    void openImage();
    void showPreprocessing();
    void detectLines();
    void recognizeStructure();
    void recognizeLoads();
    void recognizeText();
    void generateModelDraft();
    void saveResults();
    void updateInformation(const QString &message);

    QImage matToImage(const cv::Mat &mat) const;
    bool writeImageUnicode(const QString &path, const cv::Mat &image) const;
    bool writeJson(const QString &path) const;

    ImagePane *originalPane_ = nullptr;
    ImagePane *resultPane_ = nullptr;
    QLabel *fileLabel_ = nullptr;
    QLabel *informationLabel_ = nullptr;
    QPushButton *preprocessButton_ = nullptr;
    QPushButton *detectButton_ = nullptr;
    QPushButton *structureButton_ = nullptr;
    QPushButton *loadButton_ = nullptr;
    QPushButton *ocrButton_ = nullptr;
    QPushButton *modelButton_ = nullptr;
    QPushButton *saveButton_ = nullptr;

    cv::Mat originalImage_;
    cv::Mat currentPreview_;
    DetectionResult detection_;
    StructureAnalysis structure_;
    LoadAnalysis loadAnalysis_;
    OcrAnalysis ocrAnalysis_;
    StructuralModelDraft modelDraft_;
    QString currentFilePath_;
    bool hasDetection_ = false;
    bool hasStructureAnalysis_ = false;
    bool hasLoadAnalysis_ = false;
    bool hasOcrAnalysis_ = false;
    bool hasModelDraft_ = false;
};
