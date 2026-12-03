#include "dual_engine_fusion.h"

#include <opencv2/imgproc.hpp>

#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
struct Reading {
    QString engine;
    QString text;
    double confidence = 0.0;
};

struct Region {
    int id = -1;
    cv::Rect box;
    QString pipelineStatus;
    QString cleanedText;
    QString paddleRaw;
    QString qwenRaw;
    double paddleConfidence = 0.0;
};

QString cleanReading(QString text)
{
    text = text.normalized(QString::NormalizationForm_KC).trimmed();
    if (text.isEmpty() || text.contains(QStringLiteral("无可辨认文字")) ||
        text.contains(QStringLiteral("[无可辨认文字]"))) return {};
    // Paddle's LaTeX fragments are not reliable character readings. Keep the
    // original strings in evidence, but do not let these fragments vote.
    if (text.contains(QLatin1Char('$')) || text.contains(QLatin1Char('\\')) || text.contains(QLatin1Char('{')) || text.contains(QLatin1Char('}'))) return {};
    text.remove(QRegularExpression(QStringLiteral("^```[^\\n]*\\n?|\\n?```$")));
    text = text.trimmed();
    while (!text.isEmpty() && QStringLiteral(" \t\r\n'\"`[]()|→←↑↓").contains(text.front())) text.remove(0, 1);
    while (!text.isEmpty() && QStringLiteral(" \t\r\n'\"`[]()|→←↑↓").contains(text.back())) text.chop(1);
    if (text.isEmpty()) return {};
    if (QRegularExpression(QStringLiteral("^[=+*.,;:!?-]+$")).match(text).hasMatch()) return {};
    bool graphicOnly = true;
    for (const QChar ch : text) {
        if (!QStringLiteral("|—–‐―│┃\\/·▪◦●▲△■□○◇◆★☆-–‐‑").contains(ch)) {
            graphicOnly = false;
            break;
        }
    }
    return graphicOnly ? QString() : text;
}

QString canonical(QString text)
{
    text = cleanReading(std::move(text)).toLower();
    text.remove(QRegularExpression(QStringLiteral("\\s+")));
    text.replace(QChar(0x00b2), QStringLiteral("2"));
    text.replace(QChar(0x00b3), QStringLiteral("3"));
    text.remove(QLatin1Char('_'));
    text.remove(QLatin1Char('^'));
    text.remove('{');
    text.remove('}');
    while (!text.isEmpty() && QStringLiteral("_.,;:!?'\"`[]()").contains(text.front())) text.remove(0, 1);
    while (!text.isEmpty() && QStringLiteral("_.,;:!?'\"`[]()").contains(text.back())) text.chop(1);
    return text;
}

QString formulaCore(const QString &value)
{
    const QString c = canonical(value);
    const int equals = c.indexOf(QLatin1Char('='));
    return equals >= 0 ? c.mid(equals + 1) : c;
}

bool partialRelation(const QString &left, const QString &right)
{
    QString a = formulaCore(left);
    QString b = formulaCore(right);
    if (a.endsWith(QLatin1Char('*'))) a.chop(1);
    if (b.endsWith(QLatin1Char('*'))) b.chop(1);
    return !a.isEmpty() && !b.isEmpty() && a != b &&
           (a.startsWith(b) || b.startsWith(a));
}

QString classify(const QString &normalized)
{
    // Match the existing structural OCR classifier: lowercase 'a' is a
    // dimension label, while lowercase b/c/d may be node labels.
    if (normalized.size() == 1) {
        const QChar ch = normalized.front();
        if ((ch >= QLatin1Char('A') && ch <= QLatin1Char('D')) ||
            (ch >= QLatin1Char('b') && ch <= QLatin1Char('d'))) return QStringLiteral("node");
    }
    if (QRegularExpression(QStringLiteral("^[0-9]*a$")).match(normalized).hasMatch()) return QStringLiteral("dimension");
    return QStringLiteral("load");
}

QString modelNormalized(QString text)
{
    text = text.normalized(QString::NormalizationForm_KC).trimmed();
    text.remove(QRegularExpression(QStringLiteral("\\s+")));
    text.replace(QChar(0x00b2), QStringLiteral("2"));
    text.replace(QStringLiteral("^2"), QStringLiteral("2"));
    text.replace(QChar(0x00b3), QStringLiteral("3"));
    text.remove(QLatin1Char('$'));
    return text;
}

bool validBox(const QJsonArray &box, cv::Size size, cv::Rect &out)
{
    if (box.size() != 4) return false;
    double v[4];
    for (int i = 0; i < 4; ++i) {
        if (!box[i].isDouble() || !std::isfinite(box[i].toDouble())) return false;
        v[i] = box[i].toDouble();
    }
    if (v[0] < 0 || v[1] < 0 || v[2] > size.width || v[3] > size.height ||
        v[0] >= v[2] || v[1] >= v[3]) return false;
    const int x = static_cast<int>(std::floor(v[0]));
    const int y = static_cast<int>(std::floor(v[1]));
    const int right = static_cast<int>(std::ceil(v[2]));
    const int bottom = static_cast<int>(std::ceil(v[3]));
    out = cv::Rect(x, y, right - x, bottom - y);
    return true;
}

std::vector<Region> readRegions(const QJsonObject &record, cv::Size imageSize)
{
    const QJsonObject dimensions = record.value(QStringLiteral("image_size")).toObject();
    if (dimensions.value(QStringLiteral("width")).toInt() != imageSize.width ||
        dimensions.value(QStringLiteral("height")).toInt() != imageSize.height ||
        !record.value(QStringLiteral("items")).isArray())
        throw std::runtime_error("V0.3 OCR image dimensions or items are invalid");

    std::vector<Region> regions;
    const QJsonArray items = record.value(QStringLiteral("items")).toArray();
    regions.reserve(static_cast<std::size_t>(items.size()));
    for (const QJsonValue &value : items) {
        if (!value.isObject()) throw std::runtime_error("V0.3 OCR item is not an object");
        const QJsonObject item = value.toObject();
        Region region;
        region.id = item.value(QStringLiteral("region_id")).toInt(-1);
        region.pipelineStatus = item.value(QStringLiteral("status")).toString();
        region.cleanedText = item.value(QStringLiteral("cleaned_text")).toString();
        if (!validBox(item.value(QStringLiteral("bbox_xyxy")).toArray(), imageSize, region.box))
            throw std::runtime_error("V0.3 OCR bounding box is invalid or outside the source image");
        const QJsonObject paddle = item.value(QStringLiteral("paddle_raw")).toObject();
        const QJsonObject qwen = item.value(QStringLiteral("qwen_raw")).toObject();
        region.paddleRaw = paddle.value(QStringLiteral("text")).toString();
        region.qwenRaw = qwen.value(QStringLiteral("error")).toString().isEmpty()
            ? qwen.value(QStringLiteral("text")).toString() : QString();
        const QJsonValue score = paddle.value(QStringLiteral("score"));
        if (score.isDouble()) region.paddleConfidence = std::clamp(score.toDouble() * 100.0, 0.0, 100.0);
        regions.push_back(std::move(region));
    }
    return regions;
}

double iou(const cv::Rect &a, const cv::Rect &b)
{
    const cv::Rect intersection = a & b;
    const double inter = static_cast<double>(std::max(0, intersection.width)) * std::max(0, intersection.height);
    const double unionArea = static_cast<double>(a.area()) + b.area() - inter;
    return unionArea > 0 ? inter / unionArea : 0.0;
}

bool spatiallyMatches(const cv::Rect &a, const cv::Rect &b)
{
    const cv::Point2d ca(a.x + a.width * 0.5, a.y + a.height * 0.5);
    const cv::Point2d cb(b.x + b.width * 0.5, b.y + b.height * 0.5);
    const double distance = cv::norm(ca - cb);
    const double scale = std::max({a.width, a.height, b.width, b.height});
    return iou(a, b) >= 0.025 ||
           (distance <= std::max(8.0, scale * 0.85) &&
            (a & b).area() > 0);
}

void associateCandidate(OcrTextCandidate &candidate,
                        const StructureAnalysis &structure,
                        const LoadAnalysis &loads)
{
    const cv::Point2f center(candidate.boundingBox.x + candidate.boundingBox.width * 0.5F,
                             candidate.boundingBox.y + candidate.boundingBox.height * 0.5F);
    const double beamLength = structure.beamFound ? cv::norm(structure.beamEnd - structure.beamStart) : 0.0;
    double best = std::numeric_limits<double>::infinity();
    int bestIndex = -1;
    if (candidate.category == OcrCategory::NodeLabel) {
        for (std::size_t i = 0; i < structure.nodes.size(); ++i) {
            const double d = cv::norm(center - structure.nodes[i].point);
            if (d < best) { best = d; bestIndex = static_cast<int>(i); }
        }
        if (bestIndex >= 0 && best <= std::max(12.0, beamLength * 0.18)) candidate.associationType = OcrAssociationType::Node;
    } else if (candidate.category == OcrCategory::Dimension) {
        for (std::size_t i = 0; i < structure.members.size(); ++i) {
            const auto &m = structure.members[i];
            if (m.startNodeIndex < 0 || m.endNodeIndex < 0 ||
                m.startNodeIndex >= static_cast<int>(structure.nodes.size()) ||
                m.endNodeIndex >= static_cast<int>(structure.nodes.size())) continue;
            const cv::Point2f a = structure.nodes[static_cast<std::size_t>(m.startNodeIndex)].point;
            const cv::Point2f b = structure.nodes[static_cast<std::size_t>(m.endNodeIndex)].point;
            const cv::Point2f delta = b - a;
            const double norm2 = delta.dot(delta);
            const double t = norm2 > 1e-9 ? std::clamp(double((center-a).dot(delta))/norm2, 0.0, 1.0) : 0.0;
            const double d = cv::norm(center - (a + delta * static_cast<float>(t)));
            if (d < best) { best = d; bestIndex = static_cast<int>(i); }
        }
        if (bestIndex >= 0 && best <= std::max(30.0, beamLength * 0.35)) candidate.associationType = OcrAssociationType::Member;
    } else {
        const QString text = QString::fromUtf8(candidate.normalizedText.c_str()).toLower();
        int preferred = -1;
        if (text == QStringLiteral("q")) preferred = static_cast<int>(LoadKind::Distributed);
        else if (text.startsWith(QLatin1Char('f'))) preferred = static_cast<int>(LoadKind::PointForce);
        else if (text.startsWith(QLatin1Char('m')) || text.endsWith(QStringLiteral("a2"))) preferred = static_cast<int>(LoadKind::Couple);
        const bool hasPreferred = std::any_of(loads.candidates.begin(), loads.candidates.end(), [preferred](const LoadCandidate &load) {
            return static_cast<int>(load.kind) == preferred;
        });
        for (std::size_t i = 0; i < loads.candidates.size(); ++i) {
            const auto &load = loads.candidates[i];
            if (hasPreferred && static_cast<int>(load.kind) != preferred) continue;
            const cv::Point2f target = load.kind == LoadKind::Distributed
                ? (load.startPoint + load.endPoint) * 0.5F : load.applicationPoint;
            const double d = cv::norm(center - target);
            if (d < best) { best = d; bestIndex = static_cast<int>(i); }
        }
        if (bestIndex >= 0 && best <= std::max(24.0, beamLength * 0.55)) candidate.associationType = OcrAssociationType::Load;
    }
    if (candidate.associationType != OcrAssociationType::None) {
        candidate.associatedIndex = bestIndex;
        candidate.associationDistance = best;
    }
}

QString statusLabel(const QString &status)
{
    if (status == QStringLiteral("agreement")) return QStringLiteral("多来源一致");
    if (status == QStringLiteral("majority_agreement")) return QStringLiteral("多数一致");
    if (status == QStringLiteral("partial_support_review")) return QStringLiteral("部分一致，需核对");
    if (status == QStringLiteral("conflict_review")) return QStringLiteral("识别冲突");
    if (status == QStringLiteral("single_engine_review")) return QStringLiteral("单一来源，需核对");
    if (status == QStringLiteral("non_text")) return QStringLiteral("图形区域（非文字）");
    return QStringLiteral("未识别");
}
} // namespace

DualEngineFusionResult fuseDualEngineOcr(const OcrAnalysis &tesseract,
                                         const QJsonObject &v03Record,
                                         cv::Size imageSize,
                                         const StructureAnalysis &structure,
                                         const LoadAnalysis &loads)
{
    if (!tesseract.engineAvailable || !tesseract.initialized)
        throw std::runtime_error("多引擎融合需要可用的 Tesseract；请检查本地 Tesseract/tessdata 安装并重新编译。");

    const std::vector<Region> regions = readRegions(v03Record, imageSize);
    DualEngineFusionResult result;
    result.analysis = tesseract;
    result.analysis.candidates.clear();
    result.analysis.message = "多引擎融合完成；冲突和部分公式保留为证据，未自动写入模型候选。所有建议仍需人工核对。";

    QJsonArray regionEvidence;
    QJsonArray unmatchedTesseract;
    int agreementCount = 0, majorityCount = 0, partialCount = 0, conflictCount = 0;
    int singleCount = 0, nonTextCount = 0, acceptedCount = 0, rejectedCount = 0;
    std::vector<bool> tessUsed(tesseract.candidates.size(), false);

    for (const Region &region : regions) {
        int matchIndex = -1;
        double bestScore = -1.0;
        for (std::size_t i = 0; i < tesseract.candidates.size(); ++i) {
            if (tessUsed[i]) continue;
            const cv::Rect &box = tesseract.candidates[i].boundingBox;
            if (!spatiallyMatches(region.box, box)) continue;
            const double overlap = iou(region.box, box);
            const cv::Point2d rc(region.box.x + region.box.width * 0.5, region.box.y + region.box.height * 0.5);
            const cv::Point2d tc(box.x + box.width * 0.5, box.y + box.height * 0.5);
            const double distance = cv::norm(rc - tc);
            const double score = overlap * 100.0 - distance;
            if (score > bestScore) { bestScore = score; matchIndex = static_cast<int>(i); }
        }
        const OcrTextCandidate *tess = nullptr;
        if (matchIndex >= 0) {
            tessUsed[static_cast<std::size_t>(matchIndex)] = true;
            tess = &tesseract.candidates[static_cast<std::size_t>(matchIndex)];
        }

        std::vector<Reading> readings;
        const QString paddle = cleanReading(region.paddleRaw);
        const QString qwen = cleanReading(region.qwenRaw);
        const QString tessText = tess ? cleanReading(QString::fromUtf8(tess->rawText.c_str())) : QString();
        if (!paddle.isEmpty()) readings.push_back({QStringLiteral("PaddleOCR"), paddle, region.paddleConfidence});
        if (!qwen.isEmpty()) readings.push_back({QStringLiteral("Qwen"), qwen, 0.0});
        if (!tessText.isEmpty()) readings.push_back({QStringLiteral("Tesseract"), tessText, tess ? tess->confidence : 0.0});
        // Keep a legacy V0.3 accepted reading only when both raw engine fields
        // were unavailable. It is one source, never an extra independent vote.
        if (readings.empty() && region.pipelineStatus == QStringLiteral("recognized")) {
            const QString fallback = cleanReading(region.cleanedText);
            if (!fallback.isEmpty()) readings.push_back({QStringLiteral("V0.3 accepted candidate"), fallback, region.paddleConfidence});
        }

        std::map<QString, std::vector<int>> groups;
        for (std::size_t i = 0; i < readings.size(); ++i) groups[canonical(readings[i].text)].push_back(static_cast<int>(i));
        for (auto it = groups.begin(); it != groups.end();) {
            if (it->first.isEmpty()) it = groups.erase(it); else ++it;
        }

        QString status = QStringLiteral("unresolved");
        QString suggested;
        QString reason;
        bool eligible = false;
        std::vector<int> supporters;
        std::vector<QString> dissenters;
        if (groups.empty() && region.pipelineStatus == QStringLiteral("non_text")) {
            status = QStringLiteral("non_text");
            reason = QStringLiteral("V0.3 将该区域标记为图形而非文字；保留证据，不作为 OCR 漏项。");
        } else if (groups.empty()) {
            reason = QStringLiteral("三个来源均没有提供可用的文字候选。");
        } else {
            auto bestGroup = groups.end();
            for (auto it = groups.begin(); it != groups.end(); ++it) {
                if (bestGroup == groups.end() || it->second.size() > bestGroup->second.size() ||
                    (it->second.size() == bestGroup->second.size() && it->first.size() > bestGroup->first.size())) bestGroup = it;
            }
            if (bestGroup != groups.end() && bestGroup->second.size() >= 2) {
                supporters = bestGroup->second;
                for (std::size_t i = 0; i < readings.size(); ++i)
                    if (std::find(supporters.begin(), supporters.end(), static_cast<int>(i)) == supporters.end()) dissenters.push_back(readings[i].engine);
                status = dissenters.empty() ? QStringLiteral("agreement") : QStringLiteral("majority_agreement");
                // Prefer a readable VLM rendering, then Tesseract, then Paddle.
                const QStringList preference{QStringLiteral("Qwen"), QStringLiteral("Tesseract"), QStringLiteral("PaddleOCR"), QStringLiteral("V0.3 accepted candidate")};
                for (const QString &engine : preference) {
                    for (int index : supporters) if (readings[static_cast<std::size_t>(index)].engine == engine) { suggested = readings[static_cast<std::size_t>(index)].text; break; }
                    if (!suggested.isEmpty()) break;
                }
                eligible = true;
                reason = QStringLiteral("至少两个独立识别来源给出相同规范化文字；保留所有原始读数。");
            } else {
                bool partial = false;
                for (std::size_t i = 0; i < readings.size(); ++i) for (std::size_t j = i + 1; j < readings.size(); ++j) {
                    if (partialRelation(readings[i].text, readings[j].text)) partial = true;
                }
                if (partial) {
                    status = QStringLiteral("partial_support_review");
                    suggested = std::max_element(readings.begin(), readings.end(), [](const Reading &a, const Reading &b) { return canonical(a.text).size() < canonical(b.text).size(); })->text;
                    for (const Reading &reading : readings) dissenters.push_back(reading.engine);
                    reason = QStringLiteral("不同来源存在部分字符或公式前缀一致，可能涉及上下标；不自动选定。");
                } else if (readings.size() == 1) {
                    status = QStringLiteral("single_engine_review");
                    suggested = readings.front().text;
                    supporters.push_back(0);
                    // Preserve the previous behavior for V0.3's accepted items
                    // and the standalone Tesseract pipeline. review_needed-only
                    // V0.3 readings remain evidence until a second source agrees.
                    eligible = (region.pipelineStatus == QStringLiteral("recognized")) ||
                               (readings.front().engine == QStringLiteral("Tesseract"));
                    reason = eligible
                        ? QStringLiteral("仅一个来源提供文字；沿用该引擎的候选，但仍需人工核对。")
                        : QStringLiteral("只有待复核的单一来源，暂不加入模型候选。");
                } else {
                    status = QStringLiteral("conflict_review");
                    reason = QStringLiteral("不同来源给出不同文字，禁止自动择一；请查看原图。");
                    for (const Reading &reading : readings) dissenters.push_back(reading.engine);
                }
            }
        }

        if (status == QStringLiteral("agreement")) ++agreementCount;
        else if (status == QStringLiteral("majority_agreement")) ++majorityCount;
        else if (status == QStringLiteral("partial_support_review")) ++partialCount;
        else if (status == QStringLiteral("conflict_review")) ++conflictCount;
        else if (status == QStringLiteral("single_engine_review")) ++singleCount;
        else if (status == QStringLiteral("non_text")) ++nonTextCount;

        QJsonObject evidence;
        evidence.insert(QStringLiteral("region_id"), region.id);
        evidence.insert(QStringLiteral("bbox_xyxy"), QJsonArray{region.box.x, region.box.y, region.box.x + region.box.width, region.box.y + region.box.height});
        evidence.insert(QStringLiteral("pipeline_status"), region.pipelineStatus);
        evidence.insert(QStringLiteral("paddle_text"), region.paddleRaw);
        evidence.insert(QStringLiteral("paddle_confidence"), region.paddleConfidence);
        evidence.insert(QStringLiteral("qwen_text"), region.qwenRaw);
        evidence.insert(QStringLiteral("tesseract_text"), tess ? QString::fromUtf8(tess->rawText.c_str()) : QString());
        evidence.insert(QStringLiteral("tesseract_confidence"), tess ? tess->confidence : -1.0);
        evidence.insert(QStringLiteral("status"), status);
        evidence.insert(QStringLiteral("status_label"), statusLabel(status));
        evidence.insert(QStringLiteral("suggested_text"), suggested);
        evidence.insert(QStringLiteral("eligible_for_draft"), eligible);
        evidence.insert(QStringLiteral("reason"), reason);
        QJsonArray supportArray;
        for (int index : supporters) supportArray.append(readings[static_cast<std::size_t>(index)].engine);
        evidence.insert(QStringLiteral("supporting_engines"), supportArray);
        QJsonArray dissentArray;
        for (const QString &engine : dissenters) dissentArray.append(engine);
        evidence.insert(QStringLiteral("dissenting_engines"), dissentArray);
        regionEvidence.append(evidence);

        if (eligible && !suggested.isEmpty()) {
            OcrTextCandidate candidate;
            candidate.rawText = suggested.toUtf8().toStdString();
            candidate.normalizedText = modelNormalized(suggested).toUtf8().toStdString();
            candidate.displayText = suggested.toUtf8().toStdString();
            if (candidate.displayText.size() >= 3 && candidate.displayText.substr(candidate.displayText.size() - 3) == "qa2") {
                candidate.displayText.replace(candidate.displayText.size() - 1, 1, "²");
            }
            candidate.boundingBox = region.box;
            if (tess) candidate.boundingBox = candidate.boundingBox | tess->boundingBox;
            candidate.confidence = 0.0;
            for (const Reading &reading : readings) {
                if (canonical(reading.text) == canonical(suggested)) candidate.confidence = std::max(candidate.confidence, reading.confidence);
            }
            const QString kind = classify(QString::fromUtf8(candidate.normalizedText.c_str()));
            candidate.category = kind == QStringLiteral("node") ? OcrCategory::NodeLabel :
                                kind == QStringLiteral("dimension") ? OcrCategory::Dimension : OcrCategory::LoadSymbol;
            QStringList contributingEngines;
            for (int index : supporters) contributingEngines.append(readings[static_cast<std::size_t>(index)].engine);
            contributingEngines.removeDuplicates();
            candidate.sourceEngine = contributingEngines.join(QStringLiteral(" + ")).toStdString();
            candidate.fusionStatus = status.toStdString();
            candidate.paddleText = region.paddleRaw.toStdString();
            candidate.qwenText = region.qwenRaw.toStdString();
            candidate.tesseractText = tess ? tess->rawText : std::string();
            candidate.fusionReason = reason.toStdString();
            associateCandidate(candidate, structure, loads);
            result.analysis.candidates.push_back(std::move(candidate));
            ++acceptedCount;
        } else if (status != QStringLiteral("non_text")) {
            ++rejectedCount;
        }
    }

    for (std::size_t i = 0; i < tesseract.candidates.size(); ++i) {
        if (tessUsed[i]) continue;
        OcrTextCandidate candidate = tesseract.candidates[i];
        candidate.sourceEngine = "Tesseract";
        candidate.fusionStatus = "single_engine_review";
        candidate.tesseractText = candidate.rawText;
        candidate.fusionReason = "Tesseract 在 PaddleOCR 检测区域之外发现候选；作为补漏候选保留，需人工核对。";
        result.analysis.candidates.push_back(candidate);
        ++singleCount;
        ++acceptedCount;
        QJsonObject extra;
        extra.insert(QStringLiteral("text"), QString::fromUtf8(candidate.rawText.c_str()));
        extra.insert(QStringLiteral("bbox_xyxy"), QJsonArray{candidate.boundingBox.x, candidate.boundingBox.y,
                                                              candidate.boundingBox.x + candidate.boundingBox.width,
                                                              candidate.boundingBox.y + candidate.boundingBox.height});
        extra.insert(QStringLiteral("status"), QStringLiteral("tesseract_only_candidate"));
        extra.insert(QStringLiteral("confidence"), candidate.confidence);
        extra.insert(QStringLiteral("eligible_for_draft"), true);
        extra.insert(QStringLiteral("reason"), QStringLiteral("Tesseract 在 V0.3 文字检测框之外发现文字候选；请确认是否为漏检。"));
        unmatchedTesseract.append(extra);
    }

    // Draw the fusion decisions over the Tesseract preview. Green means at
    // least two sources agree; amber means a single source; red means conflict
    // or partial formula support. This is a visual review aid, not a confidence map.
    if (!result.analysis.annotated.empty()) {
        for (const QJsonValue &value : regionEvidence) {
            const QJsonObject item = value.toObject();
            const QJsonArray box = item.value(QStringLiteral("bbox_xyxy")).toArray();
            if (box.size() != 4) continue;
            const cv::Rect rect(box[0].toInt(), box[1].toInt(),
                                box[2].toInt() - box[0].toInt(),
                                box[3].toInt() - box[1].toInt());
            const QString status = item.value(QStringLiteral("status")).toString();
            if (status == QStringLiteral("non_text")) continue;
            const cv::Scalar color = (status == QStringLiteral("agreement") || status == QStringLiteral("majority_agreement"))
                ? cv::Scalar(50, 180, 60)
                : (status == QStringLiteral("single_engine_review") ? cv::Scalar(0, 180, 230) : cv::Scalar(40, 40, 230));
            cv::rectangle(result.analysis.annotated, rect, color, 2, cv::LINE_AA);
            const std::string marker = (status == QStringLiteral("agreement") || status == QStringLiteral("majority_agreement")) ? "OK" :
                                       (status == QStringLiteral("single_engine_review") ? "?" : "!");
            cv::putText(result.analysis.annotated, marker,
                        cv::Point(rect.x, std::max(12, rect.y - 3)),
                        cv::FONT_HERSHEY_SIMPLEX, 0.42, color, 1, cv::LINE_AA);
        }
    }

    QJsonObject summary;
    summary.insert(QStringLiteral("v03_regions"), static_cast<int>(regions.size()));
    summary.insert(QStringLiteral("tesseract_candidates"), static_cast<int>(tesseract.candidates.size()));
    summary.insert(QStringLiteral("agreement"), agreementCount);
    summary.insert(QStringLiteral("majority_agreement"), majorityCount);
    summary.insert(QStringLiteral("partial_support_review"), partialCount);
    summary.insert(QStringLiteral("conflict_review"), conflictCount);
    summary.insert(QStringLiteral("single_engine_review"), singleCount);
    summary.insert(QStringLiteral("non_text_regions"), nonTextCount);
    summary.insert(QStringLiteral("accepted_for_draft"), acceptedCount);
    summary.insert(QStringLiteral("not_promoted"), rejectedCount);

    result.evidence.insert(QStringLiteral("enabled"), true);
    result.evidence.insert(QStringLiteral("version"), QStringLiteral("dual-engine-fusion-v1"));
    result.evidence.insert(QStringLiteral("engines"), QJsonArray{QStringLiteral("PaddleOCR"), QStringLiteral("Qwen"), QStringLiteral("Tesseract")});
    result.evidence.insert(QStringLiteral("summary"), summary);
    result.evidence.insert(QStringLiteral("regions"), regionEvidence);
    result.evidence.insert(QStringLiteral("unmatched_tesseract"), unmatchedTesseract);
    result.evidence.insert(QStringLiteral("warning"), QStringLiteral("融合结果是候选而非已核实工程参数。多数一致只提高候选优先级；冲突和部分公式不会自动写入模型草案。"));
    return result;
}
