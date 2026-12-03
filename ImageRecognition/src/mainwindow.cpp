#include "mainwindow.h"
#include "application/recognition_workflow.h"
#include "infrastructure/result_json.h"

#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSplitter>
#include <QStatusBar>
#include <QStringList>
#include <QVBoxLayout>
#include <QWidget>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <vector>
#include <utility>

class ImagePane : public QWidget {
public:
    explicit ImagePane(const QString &title, QWidget *parent = nullptr)
        : QWidget(parent)
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(6, 6, 6, 6);
        layout->setSpacing(6);

        auto *heading = new QLabel(title, this);
        heading->setStyleSheet(QStringLiteral("font-weight:600; padding:4px;"));
        layout->addWidget(heading);

        scrollArea_ = new QScrollArea(this);
        scrollArea_->setWidgetResizable(true);
        scrollArea_->setAlignment(Qt::AlignCenter);
        scrollArea_->setFrameShape(QFrame::StyledPanel);

        imageLabel_ = new QLabel(scrollArea_);
        imageLabel_->setAlignment(Qt::AlignCenter);
        imageLabel_->setMinimumSize(320, 240);
        imageLabel_->setStyleSheet(QStringLiteral("background:#20242a; color:#cbd5e1;"));
        imageLabel_->setText(QStringLiteral("请先打开一张结构力学图片"));
        scrollArea_->setWidget(imageLabel_);
        layout->addWidget(scrollArea_, 1);
    }

    void setImage(const QImage &image)
    {
        image_ = image;
        if (image_.isNull()) {
            imageLabel_->clear();
            imageLabel_->setText(QStringLiteral("没有可显示的图片"));
            return;
        }
        updatePixmap();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        updatePixmap();
    }

private:
    void updatePixmap()
    {
        if (image_.isNull() || !scrollArea_ || !imageLabel_) {
            return;
        }
        const QSize available = scrollArea_->viewport()->size();
        if (available.width() < 10 || available.height() < 10) {
            return;
        }
        const QPixmap pixmap = QPixmap::fromImage(image_).scaled(
            available, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        imageLabel_->setFixedSize(available);
        imageLabel_->setPixmap(pixmap);
    }

    QScrollArea *scrollArea_ = nullptr;
    QLabel *imageLabel_ = nullptr;
    QImage image_;
};

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("结构力学图片识别 V0.8.4"));
    resize(1180, 760);
    setMinimumSize(900, 600);

    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(10, 10, 10, 10);
    rootLayout->setSpacing(8);

    auto *toolbar = new QHBoxLayout();
    auto *openButton = new QPushButton(QStringLiteral("打开图片"), central);
    preprocessButton_ = new QPushButton(QStringLiteral("图像预处理"), central);
    detectButton_ = new QPushButton(QStringLiteral("检测线段与交点"), central);
    structureButton_ = new QPushButton(QStringLiteral("识别结构与支座"), central);
    loadButton_ = new QPushButton(QStringLiteral("识别荷载"), central);
    ocrButton_ = new QPushButton(QStringLiteral("识别文字（OCR）"), central);
    modelButton_ = new QPushButton(QStringLiteral("一键生成模型草案"), central);
    saveButton_ = new QPushButton(QStringLiteral("保存结果"), central);
    preprocessButton_->setEnabled(false);
    detectButton_->setEnabled(false);
    structureButton_->setEnabled(false);
    loadButton_->setEnabled(false);
    ocrButton_->setEnabled(false);
    modelButton_->setEnabled(false);
    saveButton_->setEnabled(false);

    openButton->setMinimumHeight(34);
    preprocessButton_->setMinimumHeight(34);
    detectButton_->setMinimumHeight(34);
    structureButton_->setMinimumHeight(34);
    loadButton_->setMinimumHeight(34);
    ocrButton_->setMinimumHeight(34);
    modelButton_->setMinimumHeight(34);
    saveButton_->setMinimumHeight(34);

    toolbar->addWidget(openButton);
    toolbar->addWidget(preprocessButton_);
    toolbar->addWidget(detectButton_);
    toolbar->addWidget(structureButton_);
    toolbar->addWidget(loadButton_);
    toolbar->addWidget(ocrButton_);
    toolbar->addWidget(modelButton_);
    toolbar->addWidget(saveButton_);
    toolbar->addStretch(1);
    rootLayout->addLayout(toolbar);

    fileLabel_ = new QLabel(QStringLiteral("尚未打开图片"), central);
    fileLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    fileLabel_->setStyleSheet(QStringLiteral("color:#475569; padding:2px;"));
    rootLayout->addWidget(fileLabel_);

    auto *splitter = new QSplitter(Qt::Horizontal, central);
    originalPane_ = new ImagePane(QStringLiteral("原始图片"), splitter);
    resultPane_ = new ImagePane(QStringLiteral("处理结果 / 检测叠加图"), splitter);
    splitter->addWidget(originalPane_);
    splitter->addWidget(resultPane_);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    rootLayout->addWidget(splitter, 1);

    informationLabel_ = new QLabel(
        QStringLiteral("操作顺序：打开图片 → 图像预处理 → 检测线段与交点"), central);
    informationLabel_->setWordWrap(true);
    informationLabel_->setStyleSheet(
        QStringLiteral("background:#f1f5f9; color:#334155; padding:8px; border-radius:4px;"));
    rootLayout->addWidget(informationLabel_);

    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("就绪。所有识别结果仍需人工核对。"));

    connect(openButton, &QPushButton::clicked, this, [this]() { openImage(); });
    connect(preprocessButton_, &QPushButton::clicked, this,
            [this]() { showPreprocessing(); });
    connect(detectButton_, &QPushButton::clicked, this,
            [this]() { detectLines(); });
    connect(structureButton_, &QPushButton::clicked, this,
            [this]() { recognizeStructure(); });
    connect(loadButton_, &QPushButton::clicked, this,
            [this]() { recognizeLoads(); });
    connect(ocrButton_, &QPushButton::clicked, this,
            [this]() { recognizeText(); });
    connect(modelButton_, &QPushButton::clicked, this,
            [this]() { generateModelDraft(); });
    connect(saveButton_, &QPushButton::clicked, this,
            [this]() { saveResults(); });
}

void MainWindow::openImage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择结构力学图片"), QString(),
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.bmp *.tif *.tiff);;所有文件 (*.*)"));
    if (path.isEmpty()) {
        return;
    }

    // Read through QFile + imdecode so Chinese/non-ASCII Windows paths work.
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("打开失败"),
                             QStringLiteral("无法读取文件：\n") + path);
        return;
    }
    const QByteArray bytes = file.readAll();
    std::vector<uchar> buffer(bytes.begin(), bytes.end());
    cv::Mat decoded = cv::imdecode(buffer, cv::IMREAD_COLOR);
    if (decoded.empty()) {
        QMessageBox::warning(this, QStringLiteral("打开失败"),
                             QStringLiteral("OpenCV 无法解码这张图片。"));
        return;
    }

    originalImage_ = decoded;
    currentFilePath_ = path;
    currentPreview_.release();
    detection_ = DetectionResult{};
    structure_ = StructureAnalysis{};
    loadAnalysis_ = LoadAnalysis{};
    ocrAnalysis_ = OcrAnalysis{};
    modelDraft_ = StructuralModelDraft{};
    hasDetection_ = false;
    hasStructureAnalysis_ = false;
    hasLoadAnalysis_ = false;
    hasOcrAnalysis_ = false;
    hasModelDraft_ = false;

    originalPane_->setImage(matToImage(originalImage_));
    resultPane_->setImage(QImage{});
    preprocessButton_->setEnabled(true);
    detectButton_->setEnabled(true);
    structureButton_->setEnabled(false);
    loadButton_->setEnabled(false);
    ocrButton_->setEnabled(true);
    modelButton_->setEnabled(true);
    saveButton_->setEnabled(false);

    const QFileInfo info(path);
    fileLabel_->setText(QStringLiteral("文件：%1    尺寸：%2 × %3 px")
                            .arg(info.fileName())
                            .arg(originalImage_.cols)
                            .arg(originalImage_.rows));
    updateInformation(QStringLiteral("图片已加载。下一步可以执行预处理或线段检测。"));
    statusBar()->showMessage(QStringLiteral("已打开：") + path);
}

void MainWindow::showPreprocessing()
{
    if (originalImage_.empty()) {
        return;
    }
    hasModelDraft_ = false;
    modelDraft_ = StructuralModelDraft{};
    currentPreview_ = makeBinaryPreview(originalImage_);
    resultPane_->setImage(matToImage(currentPreview_));
    updateInformation(QStringLiteral(
        "预处理完成：已灰度化、轻度平滑并进行自适应二值化。白色区域表示较深的图像笔画。"));
    statusBar()->showMessage(QStringLiteral("图像预处理完成。"));
}

void MainWindow::detectLines()
{
    if (originalImage_.empty()) {
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    detection_ = detectStructureLines(originalImage_);
    QApplication::restoreOverrideCursor();

    if (detection_.annotated.empty()) {
        QMessageBox::warning(this, QStringLiteral("检测失败"),
                             QStringLiteral("没有生成检测结果，请尝试其他图片。"));
        return;
    }

    hasDetection_ = true;
    currentPreview_ = detection_.annotated;
    resultPane_->setImage(matToImage(detection_.annotated));
    structureButton_->setEnabled(true);
    hasStructureAnalysis_ = false;
    hasLoadAnalysis_ = false;
    hasOcrAnalysis_ = false;
    hasModelDraft_ = false;
    modelDraft_ = StructuralModelDraft{};
    loadButton_->setEnabled(false);
    saveButton_->setEnabled(true);

    updateInformation(QStringLiteral(
        "检测完成：Hough 原始线段 %1 条，合并后的候选线段 %2 条，候选交点 %3 个。\n"
        "绿色：候选线段；黄色：候选端点；红色：候选交点。注意：尺寸线、荷载箭头、支座边线和文字笔画也可能被检测为线段。")
        .arg(detection_.rawSegmentCount)
        .arg(static_cast<int>(detection_.lines.size()))
        .arg(static_cast<int>(detection_.intersections.size())));
    statusBar()->showMessage(QStringLiteral("线段与交点检测完成。"));
}

void MainWindow::recognizeStructure()
{
    if (originalImage_.empty() || !hasDetection_) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先打开图片并执行线段检测。"));
        return;
    }

    hasLoadAnalysis_ = false;
    hasOcrAnalysis_ = false;
    hasModelDraft_ = false;
    modelDraft_ = StructuralModelDraft{};
    ocrAnalysis_ = OcrAnalysis{};
    loadAnalysis_ = LoadAnalysis{};
    loadButton_->setEnabled(false);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    structure_ = analyzeMainBeam(originalImage_);
    QApplication::restoreOverrideCursor();

    if (structure_.annotated.empty()) {
        QMessageBox::warning(this, QStringLiteral("识别失败"),
                             QStringLiteral("没有生成结构识别结果。"));
        return;
    }

    hasStructureAnalysis_ = true;
    currentPreview_ = structure_.annotated;
    resultPane_->setImage(matToImage(structure_.annotated));
    saveButton_->setEnabled(true);

    if (!structure_.beamFound) {
        updateInformation(QStringLiteral(
            "结构识别完成，但没有找到评分足够高的主梁候选。请尝试更清晰的图片，或保留线段检测结果供后续人工判断。"));
        loadButton_->setEnabled(false);
        statusBar()->showMessage(QStringLiteral("未找到可靠的主梁候选。"));
        return;
    }

    loadButton_->setEnabled(true);
    hasLoadAnalysis_ = false;
    int pinnedCount = 0;
    int rollerCount = 0;
    int fixedCount = 0;
    int unknownCount = 0;
    for (const auto &support : structure_.supportCandidates) {
        switch (support.type) {
        case SupportType::Pinned: ++pinnedCount; break;
        case SupportType::Roller: ++rollerCount; break;
        case SupportType::Fixed: ++fixedCount; break;
        case SupportType::Unknown: ++unknownCount; break;
        }
    }
    const int supportCount = static_cast<int>(structure_.supportCandidates.size());
    updateInformation(QStringLiteral(
        "结构识别完成：主梁候选 1 条，匹配评分 %1；节点候选 %2 个；杆件连接候选 %3 段。\n"
        "支座候选 %4 个：固定铰支座 %5，滚动支座 %6，固定端 %7，待确认 %8。\n"
        "颜色：紫色=主梁；绿色=P 固定铰；蓝色=R 滚动；橙色=F 固定端；黄色=? 待确认。类型为局部几何启发式判断，请人工核对；点击“识别荷载”继续。")
        .arg(structure_.beamScore, 0, 'f', 2)
        .arg(static_cast<int>(structure_.nodes.size()))
        .arg(static_cast<int>(structure_.members.size()))
        .arg(supportCount)
        .arg(pinnedCount)
        .arg(rollerCount)
        .arg(fixedCount)
        .arg(unknownCount));
    statusBar()->showMessage(QStringLiteral("主梁、节点、杆件连接及支座类型候选识别完成。"));
}

void MainWindow::recognizeLoads()
{
    if (originalImage_.empty() || !hasStructureAnalysis_ || !structure_.beamFound) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先完成主梁、节点和支座识别。"));
        return;
    }

    hasOcrAnalysis_ = false;
    hasModelDraft_ = false;
    modelDraft_ = StructuralModelDraft{};
    ocrAnalysis_ = OcrAnalysis{};
    QApplication::setOverrideCursor(Qt::WaitCursor);
    loadAnalysis_ = analyzeLoads(originalImage_, structure_);
    QApplication::restoreOverrideCursor();

    if (loadAnalysis_.annotated.empty()) {
        QMessageBox::warning(this, QStringLiteral("识别失败"),
                             QStringLiteral("没有生成荷载识别结果。"));
        return;
    }

    hasLoadAnalysis_ = true;
    currentPreview_ = loadAnalysis_.annotated;
    resultPane_->setImage(matToImage(loadAnalysis_.annotated));
    saveButton_->setEnabled(true);

    int distributedCount = 0;
    int pointCount = 0;
    int coupleCount = 0;
    for (const auto &candidate : loadAnalysis_.candidates) {
        if (candidate.kind == LoadKind::Distributed) {
            ++distributedCount;
        } else if (candidate.kind == LoadKind::PointForce) {
            ++pointCount;
        } else if (candidate.kind == LoadKind::Couple) {
            ++coupleCount;
        }
    }

    updateInformation(QStringLiteral(
        "荷载识别完成：均布载荷候选 %1 个，竖向集中力候选 %2 个，力偶候选 %3 个。\n"
        "橙色：均布载荷；红色：竖向集中力；紫色：力偶及初步转向。水平单独集中力、荷载数值和尺寸尚未可靠识别；所有候选均需人工核对。")
        .arg(distributedCount)
        .arg(pointCount)
        .arg(coupleCount));
    statusBar()->showMessage(QStringLiteral("荷载候选识别完成。"));
}


void MainWindow::recognizeText()
{
    if (originalImage_.empty()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先打开一张结构力学图片。"));
        return;
    }

    hasModelDraft_ = false;
    modelDraft_ = StructuralModelDraft{};
    const cv::Mat &baseImage = hasLoadAnalysis_ ? loadAnalysis_.annotated
        : (hasStructureAnalysis_ ? structure_.annotated
           : (hasDetection_ ? detection_.annotated : originalImage_));

    QApplication::setOverrideCursor(Qt::WaitCursor);
    ocrAnalysis_ = analyzeStructuralText(originalImage_, baseImage,
        structure_, loadAnalysis_);
    QApplication::restoreOverrideCursor();

    if (ocrAnalysis_.annotated.empty()) {
        QMessageBox::warning(this, QStringLiteral("OCR 失败"),
                             QString::fromUtf8(ocrAnalysis_.message.c_str()));
        return;
    }

    currentPreview_ = ocrAnalysis_.annotated;
    resultPane_->setImage(matToImage(ocrAnalysis_.annotated));
    hasOcrAnalysis_ = ocrAnalysis_.engineAvailable && ocrAnalysis_.initialized;
    saveButton_->setEnabled(hasDetection_ || hasStructureAnalysis_ || hasLoadAnalysis_ || hasOcrAnalysis_);

    if (!ocrAnalysis_.engineAvailable || !ocrAnalysis_.initialized) {
        updateInformation(QString::fromUtf8(ocrAnalysis_.message.c_str()) +
            QStringLiteral("\n安装命令：pacman -S mingw-w64-ucrt-x86_64-tesseract-ocr mingw-w64-ucrt-x86_64-tesseract-data-eng"));
        statusBar()->showMessage(QStringLiteral("OCR 尚未就绪。"));
        return;
    }

    int loadSymbolCount = 0;
    int dimensionCount = 0;
    int nodeLabelCount = 0;
    QStringList preview;
    for (const auto &candidate : ocrAnalysis_.candidates) {
        if (candidate.category == OcrCategory::LoadSymbol) ++loadSymbolCount;
        else if (candidate.category == OcrCategory::Dimension) ++dimensionCount;
        else if (candidate.category == OcrCategory::NodeLabel) ++nodeLabelCount;
        if (preview.size() < 8) {
            preview.append(QString::fromUtf8(candidate.displayText.c_str()) +
                QStringLiteral("（%1%）").arg(candidate.confidence, 0, 'f', 0));
        }
    }

    QString message = QStringLiteral(
        "文字识别完成：共找到 %1 个文字候选；荷载符号 %2 个，尺寸 %3 个，节点标签 %4 个。\n"
        "橙色框：荷载符号；绿色框：尺寸；蓝色框：节点标签。\n"
        "识别预览：%5\n"
        "OCR 置信度不是工程参数准确率；文字与节点、杆件、荷载的关联均为最近邻候选，请人工核对。")
        .arg(static_cast<int>(ocrAnalysis_.candidates.size()))
        .arg(loadSymbolCount)
        .arg(dimensionCount)
        .arg(nodeLabelCount)
        .arg(preview.join(QStringLiteral("、")));
    if (ocrAnalysis_.candidates.empty()) {
        message = QString::fromUtf8(ocrAnalysis_.message.c_str());
    }
    updateInformation(message);
    statusBar()->showMessage(QStringLiteral("本地 OCR 文字候选识别完成。"));
}


void MainWindow::generateModelDraft()
{
    if (originalImage_.empty()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先打开一张结构力学图片。"));
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    auto result = RecognitionWorkflow{}.run(originalImage_);
    detection_ = std::move(result.detection);
    structure_ = std::move(result.structure);
    loadAnalysis_ = std::move(result.loads);
    ocrAnalysis_ = std::move(result.ocr);
    modelDraft_ = std::move(result.draft);
    hasDetection_ = !detection_.annotated.empty();
    hasStructureAnalysis_ = !structure_.annotated.empty();
    hasLoadAnalysis_ = !loadAnalysis_.annotated.empty();
    hasOcrAnalysis_ = ocrAnalysis_.engineAvailable && ocrAnalysis_.initialized;
    hasModelDraft_ = modelDraft_.generated;
    QApplication::restoreOverrideCursor();

    structureButton_->setEnabled(hasDetection_);
    loadButton_->setEnabled(hasStructureAnalysis_ && structure_.beamFound);
    ocrButton_->setEnabled(true);
    modelButton_->setEnabled(true);
    saveButton_->setEnabled(hasModelDraft_ || hasDetection_ || hasStructureAnalysis_ ||
                            hasLoadAnalysis_ || hasOcrAnalysis_);

    currentPreview_ = std::move(result.preview);
    resultPane_->setImage(matToImage(currentPreview_));

    const int labelledNodes = static_cast<int>(std::count_if(
        modelDraft_.nodes.begin(), modelDraft_.nodes.end(),
        [](const ModelDraftNode &node) { return !node.label.empty(); }));
    const int dimensionLinks = static_cast<int>(std::count_if(
        modelDraft_.members.begin(), modelDraft_.members.end(),
        [](const ModelDraftMember &member) { return !member.symbolicLength.empty(); }));
    const int inferredDimensionLinks = static_cast<int>(std::count_if(
        modelDraft_.members.begin(), modelDraft_.members.end(),
        [](const ModelDraftMember &member) {
            return member.dimensionSource == "equal_pixel_length_inference_candidate";
        }));
    const int ocrDimensionLinks = dimensionLinks - inferredDimensionLinks;
    const int loadExpressionLinks = static_cast<int>(std::count_if(
        modelDraft_.loads.begin(), modelDraft_.loads.end(),
        [](const ModelDraftLoad &load) { return !load.normalizedExpression.empty(); }));

    const QString beamText = modelDraft_.beamFound
        ? QStringLiteral("已找到 1 条主梁候选")
        : QStringLiteral("未找到可靠主梁候选");
    const QString ocrText = hasOcrAnalysis_
        ? QStringLiteral("OCR 已启用")
        : QStringLiteral("OCR 未就绪，模型仍可导出几何候选");
    QString message = QStringLiteral(
        "模型草案生成完成（不是最终计算模型）。%1；节点 %2 个（已关联标签 %3 个）；杆件 %4 段；支座候选 %5 个；荷载候选 %6 个。\n"
        "尺寸关联：OCR 识别 %7 段，等像素长度推断 %8 段；已关联荷载表达式 %9 个；%10。\n"
        "坐标仍为原图像素坐标，a、2a、3a 仅作为符号长度保存；几何推断尺寸不是 OCR 结果，所有识别关系都需要人工核对。点击“保存结果”可导出叠加图和结构模型 JSON。")
        .arg(beamText)
        .arg(static_cast<int>(modelDraft_.nodes.size()))
        .arg(labelledNodes)
        .arg(static_cast<int>(modelDraft_.members.size()))
        .arg(static_cast<int>(modelDraft_.supports.size()))
        .arg(static_cast<int>(modelDraft_.loads.size()))
        .arg(ocrDimensionLinks)
        .arg(inferredDimensionLinks)
        .arg(loadExpressionLinks)
        .arg(ocrText);
    updateInformation(message);
    statusBar()->showMessage(QStringLiteral("结构模型草案生成完成；请检查并保存 JSON。"));
}

void MainWindow::saveResults()
{
    if (originalImage_.empty()) {
        return;
    }

    const QString defaultName = QFileInfo(currentFilePath_).completeBaseName() +
        (hasModelDraft_ ? QStringLiteral("_model_draft.png") :
         (hasOcrAnalysis_ ? QStringLiteral("_ocr.png") :
         (hasLoadAnalysis_ ? QStringLiteral("_loads.png") :
          (hasStructureAnalysis_ ? QStringLiteral("_structure.png")
                                 : QStringLiteral("_detection.png")))));
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("保存检测叠加图"), defaultName,
        QStringLiteral("PNG 图片 (*.png)"));
    if (path.isEmpty()) {
        return;
    }

    QString imagePath = path;
    if (!imagePath.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) {
        imagePath += QStringLiteral(".png");
    }
    const cv::Mat &imageToSave = hasModelDraft_ ? ocrAnalysis_.annotated
        : (hasOcrAnalysis_ ? ocrAnalysis_.annotated
        : (hasLoadAnalysis_ ? loadAnalysis_.annotated
           : (hasStructureAnalysis_ ? structure_.annotated
              : (hasDetection_ ? detection_.annotated : originalImage_))));
    if (!writeImageUnicode(imagePath, imageToSave)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"),
                             QStringLiteral("无法保存检测图片。"));
        return;
    }

    const QFileInfo imageInfo(imagePath);
    const QString jsonPath = imageInfo.path() + QLatin1Char('/') +
                             imageInfo.completeBaseName() + QStringLiteral(".json");
    if (!writeJson(jsonPath)) {
        QMessageBox::warning(this, QStringLiteral("部分保存成功"),
                             QStringLiteral("检测图片已保存，但 JSON 数据保存失败。"));
        return;
    }

    QMessageBox::information(this, QStringLiteral("保存完成"),
        QStringLiteral("已保存检测图片和数据文件：\n%1\n%2")
            .arg(imagePath, jsonPath));
    statusBar()->showMessage(QStringLiteral("检测图片与 JSON 数据均已保存。"));
}

void MainWindow::updateInformation(const QString &message)
{
    informationLabel_->setText(message);
}

QImage MainWindow::matToImage(const cv::Mat &mat) const
{
    if (mat.empty()) {
        return {};
    }
    if (mat.channels() == 1) {
        return QImage(mat.data, mat.cols, mat.rows,
                      static_cast<qsizetype>(mat.step),
                      QImage::Format_Grayscale8).copy();
    }
    if (mat.channels() == 4) {
        cv::Mat rgba;
        cv::cvtColor(mat, rgba, cv::COLOR_BGRA2RGBA);
        return QImage(rgba.data, rgba.cols, rgba.rows,
                      static_cast<qsizetype>(rgba.step),
                      QImage::Format_RGBA8888).copy();
    }
    return QImage(mat.data, mat.cols, mat.rows,
                  static_cast<qsizetype>(mat.step),
                  QImage::Format_BGR888).copy();
}

bool MainWindow::writeImageUnicode(const QString &path, const cv::Mat &image) const
{
    std::vector<uchar> encoded;
    if (!cv::imencode(".png", image, encoded)) {
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    const auto written = file.write(
        reinterpret_cast<const char *>(encoded.data()),
        static_cast<qint64>(encoded.size()));
    return written == static_cast<qint64>(encoded.size());
}

bool MainWindow::writeJson(const QString &path) const
{
    return writeLegacyResultJson(path, {
        currentFilePath_, originalImage_.size(), detection_,
        hasStructureAnalysis_ ? &structure_ : nullptr,
        hasLoadAnalysis_ ? &loadAnalysis_ : nullptr,
        hasOcrAnalysis_ ? &ocrAnalysis_ : nullptr,
        hasModelDraft_ ? &modelDraft_ : nullptr
    });
}
