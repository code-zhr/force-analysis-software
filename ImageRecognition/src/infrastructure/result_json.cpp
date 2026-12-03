#include "result_json.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSaveFile>
#include <cmath>

namespace {
QString supportTypeJson(SupportType type)
{
    switch (type) {
    case SupportType::Pinned: return QStringLiteral("pinned_support_candidate");
    case SupportType::Roller: return QStringLiteral("roller_support_candidate");
    case SupportType::Fixed: return QStringLiteral("fixed_end_candidate");
    case SupportType::Unknown: return QStringLiteral("unknown_support_candidate");
    }
    return QStringLiteral("unknown_support_candidate");
}

QString supportTypeChinese(SupportType type)
{
    switch (type) {
    case SupportType::Pinned: return QStringLiteral("固定铰支座");
    case SupportType::Roller: return QStringLiteral("滚动支座");
    case SupportType::Fixed: return QStringLiteral("固定端");
    case SupportType::Unknown: return QStringLiteral("待确认");
    }
    return QStringLiteral("待确认");
}
}

QJsonObject makeLegacyResultJson(const ResultExportView &view)
{
    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("rodstudio-image-detection"));
    root.insert(QStringLiteral("version"), (view.draft != nullptr) ? QStringLiteral("0.8.3") :
        ((view.ocr != nullptr) ? QStringLiteral("0.7.5.3") :
         ((view.loads != nullptr) ? QStringLiteral("0.6.0") :
          ((view.structure != nullptr) ? QStringLiteral("0.4.0") : QStringLiteral("0.1.0")))));
    root.insert(QStringLiteral("source_image"), QFileInfo(view.sourcePath).fileName());
    root.insert(QStringLiteral("image_width"), view.imageSize.width);
    root.insert(QStringLiteral("image_height"), view.imageSize.height);
    root.insert(QStringLiteral("raw_hough_segment_count"), view.detection.rawSegmentCount);
    root.insert(QStringLiteral("candidate_line_count"),
                static_cast<int>(view.detection.lines.size()));
    root.insert(QStringLiteral("candidate_intersection_count"),
                static_cast<int>(view.detection.intersections.size()));
    root.insert(QStringLiteral("warning"), (view.draft != nullptr)
        ? QStringLiteral("V0.8.3 模型草案增加力偶附近的公式局部 OCR、节点标签大小写规范和相邻等像素长度尺寸推断；仍不是已确认的力学模型，坐标为像素，尺寸和荷载表达式需要人工核对。")
        : ((view.loads != nullptr)
            ? QStringLiteral("结构和荷载均为图形几何启发式候选；力偶仅根据竖向连接线和相反方向水平箭头推断；水平单独集中力、荷载文字数值和尺寸尚未可靠识别，必须人工核对。")
            : ((view.structure != nullptr)
                ? QStringLiteral("候选线段并不等于结构杆件；结构分析结果仍为启发式候选。")
                : QStringLiteral("候选线段并不等于结构杆件；本版本尚未识别支座、荷载或尺寸含义。"))));

    QJsonArray lines;
    for (std::size_t i = 0; i < view.detection.lines.size(); ++i) {
        const auto &line = view.detection.lines[i];
        QJsonObject item;
        item.insert(QStringLiteral("id"), QStringLiteral("L%1").arg(i + 1));
        item.insert(QStringLiteral("x1"), static_cast<double>(line.start.x));
        item.insert(QStringLiteral("y1"), static_cast<double>(line.start.y));
        item.insert(QStringLiteral("x2"), static_cast<double>(line.end.x));
        item.insert(QStringLiteral("y2"), static_cast<double>(line.end.y));
        item.insert(QStringLiteral("length_px"), line.length);
        item.insert(QStringLiteral("angle_degrees"), line.angleDegrees);
        lines.append(item);
    }
    root.insert(QStringLiteral("candidate_lines"), lines);

    QJsonArray intersections;
    for (std::size_t i = 0; i < view.detection.intersections.size(); ++i) {
        const auto &intersection = view.detection.intersections[i];
        QJsonObject item;
        item.insert(QStringLiteral("id"), QStringLiteral("I%1").arg(i + 1));
        item.insert(QStringLiteral("x"), static_cast<double>(intersection.point.x));
        item.insert(QStringLiteral("y"), static_cast<double>(intersection.point.y));
        QJsonArray lineIds;
        for (const int lineIndex : intersection.lineIndices) {
            lineIds.append(QStringLiteral("L%1").arg(lineIndex + 1));
        }
        item.insert(QStringLiteral("line_ids"), lineIds);
        intersections.append(item);
    }
    root.insert(QStringLiteral("candidate_intersections"), intersections);

    if ((view.structure != nullptr)) {
        QJsonObject structureObject;
        structureObject.insert(QStringLiteral("algorithm"),
            QStringLiteral("horizontal beam morphology + support-pattern geometry + beam-axis topology; V0.6 adds repeated-arrow, vertical point-force, and opposed-horizontal-arrow couple candidates"));
        structureObject.insert(QStringLiteral("beam_found"), view.structure->beamFound);
        structureObject.insert(QStringLiteral("beam_score"), view.structure->beamScore);
        structureObject.insert(QStringLiteral("support_coverage"), view.structure->supportCoverage);
        structureObject.insert(QStringLiteral("fixed_end_candidate"),
                               view.structure->fixedEndCandidate);
        structureObject.insert(QStringLiteral("warning"),
            QStringLiteral("当前仅对一根近似水平主梁建立顺序连接；支座和荷载均为几何启发式候选；力偶根据竖向连接线及相反方向水平箭头推断，转向需人工核对；尚未可靠识别水平单独集中力、OCR 数值和尺寸。"));

        if (view.structure->beamFound) {
            QJsonObject beamObject;
            beamObject.insert(QStringLiteral("x1"), view.structure->beamStart.x);
            beamObject.insert(QStringLiteral("y1"), view.structure->beamStart.y);
            beamObject.insert(QStringLiteral("x2"), view.structure->beamEnd.x);
            beamObject.insert(QStringLiteral("y2"), view.structure->beamEnd.y);
            structureObject.insert(QStringLiteral("main_beam_candidate"), beamObject);
        }

        QJsonArray supportArray;
        for (std::size_t i = 0; i < view.structure->supportCandidates.size(); ++i) {
            const auto &support = view.structure->supportCandidates[i];
            QJsonObject item;
            item.insert(QStringLiteral("id"), QStringLiteral("S%1").arg(i + 1));
            item.insert(QStringLiteral("x"), support.point.x);
            item.insert(QStringLiteral("y"), support.point.y);
            item.insert(QStringLiteral("type"), supportTypeJson(support.type));
            item.insert(QStringLiteral("type_label"), supportTypeChinese(support.type));
            item.insert(QStringLiteral("confidence"), support.confidence);
            QJsonObject evidence;
            evidence.insert(QStringLiteral("triangular_pattern_cue"), support.triangularCue);
            evidence.insert(QStringLiteral("fixed_boundary_cue"), support.fixedBoundaryCue);
            evidence.insert(QStringLiteral("horizontal_line_cluster_count"),
                            support.horizontalLineClusterCount);
            item.insert(QStringLiteral("evidence"), evidence);
            supportArray.append(item);
        }
        structureObject.insert(QStringLiteral("support_position_candidates"), supportArray);

        QJsonArray nodeArray;
        for (std::size_t i = 0; i < view.structure->nodes.size(); ++i) {
            const auto &node = view.structure->nodes[i];
            QJsonObject item;
            item.insert(QStringLiteral("id"), QStringLiteral("N%1").arg(i + 1));
            item.insert(QStringLiteral("x"), node.point.x);
            item.insert(QStringLiteral("y"), node.point.y);
            item.insert(QStringLiteral("is_beam_endpoint"), node.isBeamEndpoint);
            item.insert(QStringLiteral("is_support_candidate"), node.isSupportCandidate);
            QString nodeSupportType = QStringLiteral("none");
            double nearestSupportDistance = 1.0e9;
            double nearestSupportConfidence = 0.0;
            for (const auto &support : view.structure->supportCandidates) {
                const double distance = std::hypot(
                    static_cast<double>(node.point.x - support.point.x),
                    static_cast<double>(node.point.y - support.point.y));
                if (distance < nearestSupportDistance) {
                    nearestSupportDistance = distance;
                    nodeSupportType = supportTypeJson(support.type);
                    nearestSupportConfidence = support.confidence;
                }
            }
            if (node.isSupportCandidate && nearestSupportDistance <= 8.0) {
                item.insert(QStringLiteral("support_type"), nodeSupportType);
                item.insert(QStringLiteral("support_confidence"), nearestSupportConfidence);
            } else {
                item.insert(QStringLiteral("support_type"), QStringLiteral("none"));
            }
            nodeArray.append(item);
        }
        structureObject.insert(QStringLiteral("node_candidates"), nodeArray);

        QJsonArray memberArray;
        for (std::size_t i = 0; i < view.structure->members.size(); ++i) {
            const auto &member = view.structure->members[i];
            QJsonObject item;
            item.insert(QStringLiteral("id"), QStringLiteral("M%1").arg(i + 1));
            item.insert(QStringLiteral("start_node"),
                        QStringLiteral("N%1").arg(member.startNodeIndex + 1));
            item.insert(QStringLiteral("end_node"),
                        QStringLiteral("N%1").arg(member.endNodeIndex + 1));
            const auto &startNode = view.structure->nodes[static_cast<std::size_t>(member.startNodeIndex)];
            const auto &endNode = view.structure->nodes[static_cast<std::size_t>(member.endNodeIndex)];
            item.insert(QStringLiteral("x1"), startNode.point.x);
            item.insert(QStringLiteral("y1"), startNode.point.y);
            item.insert(QStringLiteral("x2"), endNode.point.x);
            item.insert(QStringLiteral("y2"), endNode.point.y);
            item.insert(QStringLiteral("length_px"), std::hypot(
                static_cast<double>(endNode.point.x - startNode.point.x),
                static_cast<double>(endNode.point.y - startNode.point.y)));
            item.insert(QStringLiteral("type"), QStringLiteral("horizontal_member_candidate"));
            memberArray.append(item);
        }
        structureObject.insert(QStringLiteral("member_candidates"), memberArray);

        QJsonArray horizontalArray;
        for (std::size_t i = 0; i < view.structure->horizontalCandidates.size(); ++i) {
            const auto &candidate = view.structure->horizontalCandidates[i];
            QJsonObject item;
            item.insert(QStringLiteral("rank"), static_cast<int>(i + 1));
            item.insert(QStringLiteral("x1"), candidate.start.x);
            item.insert(QStringLiteral("y1"), candidate.start.y);
            item.insert(QStringLiteral("x2"), candidate.end.x);
            item.insert(QStringLiteral("y2"), candidate.end.y);
            item.insert(QStringLiteral("score"), candidate.score);
            item.insert(QStringLiteral("support_cluster_count"),
                        candidate.supportClusterCount);
            item.insert(QStringLiteral("support_coverage"), candidate.supportCoverage);
            item.insert(QStringLiteral("fixed_end_cue"), candidate.fixedEndCue);
            horizontalArray.append(item);
        }
        structureObject.insert(QStringLiteral("horizontal_candidates"), horizontalArray);

        if ((view.loads != nullptr)) {
            QJsonArray loadArray;
            for (std::size_t i = 0; i < view.loads->candidates.size(); ++i) {
                const auto &candidate = view.loads->candidates[i];
                QJsonObject item;
                item.insert(QStringLiteral("id"), QStringLiteral("L%1").arg(i + 1));
                QString kind;
                QString kindLabel;
                if (candidate.kind == LoadKind::Distributed) {
                    kind = QStringLiteral("distributed_load_candidate");
                    kindLabel = QStringLiteral("均布载荷候选");
                } else if (candidate.kind == LoadKind::PointForce) {
                    kind = QStringLiteral("vertical_point_force_candidate");
                    kindLabel = QStringLiteral("竖向集中力候选");
                } else {
                    kind = QStringLiteral("couple_candidate");
                    kindLabel = QStringLiteral("力偶候选");
                }
                item.insert(QStringLiteral("kind"), kind);
                item.insert(QStringLiteral("kind_label"), kindLabel);
                QString direction = QStringLiteral("unknown");
                if (candidate.direction == LoadDirection::Down) direction = QStringLiteral("down");
                else if (candidate.direction == LoadDirection::Up) direction = QStringLiteral("up");
                else if (candidate.direction == LoadDirection::Left) direction = QStringLiteral("left");
                else if (candidate.direction == LoadDirection::Right) direction = QStringLiteral("right");
                item.insert(QStringLiteral("direction"), direction);
                QString momentSense = QStringLiteral("unknown");
                if (candidate.momentSense == MomentSense::Clockwise)
                    momentSense = QStringLiteral("clockwise_candidate");
                else if (candidate.momentSense == MomentSense::CounterClockwise)
                    momentSense = QStringLiteral("counterclockwise_candidate");
                item.insert(QStringLiteral("moment_sense"), momentSense);
                item.insert(QStringLiteral("x1"), static_cast<double>(candidate.startPoint.x));
                item.insert(QStringLiteral("y1"), static_cast<double>(candidate.startPoint.y));
                item.insert(QStringLiteral("x2"), static_cast<double>(candidate.endPoint.x));
                item.insert(QStringLiteral("y2"), static_cast<double>(candidate.endPoint.y));
                item.insert(QStringLiteral("application_x"),
                            static_cast<double>(candidate.applicationPoint.x));
                item.insert(QStringLiteral("application_y"),
                            static_cast<double>(candidate.applicationPoint.y));
                item.insert(QStringLiteral("arrow_count"), candidate.arrowCount);
                item.insert(QStringLiteral("confidence"), candidate.confidence);
                item.insert(QStringLiteral("needs_human_review"), candidate.needsReview);
                QJsonArray arrowPositions;
                for (const auto &point : candidate.arrowCenters) {
                    QJsonObject arrow;
                    arrow.insert(QStringLiteral("x"), static_cast<double>(point.x));
                    arrow.insert(QStringLiteral("y"), static_cast<double>(point.y));
                    arrowPositions.append(arrow);
                }
                item.insert(QStringLiteral("arrow_positions"), arrowPositions);
                QJsonArray memberIds;
                for (const int memberIndex : candidate.memberIndices) {
                    memberIds.append(QStringLiteral("M%1").arg(memberIndex + 1));
                }
                item.insert(QStringLiteral("member_ids"), memberIds);
                loadArray.append(item);
            }
            structureObject.insert(QStringLiteral("load_candidates"), loadArray);
            structureObject.insert(QStringLiteral("load_detection_warning"),
                QStringLiteral("均布载荷、竖向集中力和力偶由局部线条几何推断；力偶转向只是候选；confidence 为规则评分而非统计概率；水平单独集中力、荷载文字数值及尺寸尚未可靠识别。"));
        }

        root.insert(QStringLiteral("structure_analysis"), structureObject);
    }

    if ((view.ocr != nullptr)) {
        QJsonObject ocrObject;
        ocrObject.insert(QStringLiteral("engine"), QStringLiteral("Tesseract OCR (offline)"));
        ocrObject.insert(QStringLiteral("engine_available"), view.ocr->engineAvailable);
        ocrObject.insert(QStringLiteral("initialized"), view.ocr->initialized);
        ocrObject.insert(QStringLiteral("message"), QString::fromUtf8(view.ocr->message.c_str()));
        ocrObject.insert(QStringLiteral("warning"),
            QStringLiteral("OCR 文字、类别和最近邻关联均为候选；不得将 OCR 输出直接视为已核实的工程参数。"));
        QJsonArray textArray;
        for (std::size_t i = 0; i < view.ocr->candidates.size(); ++i) {
            const auto &candidate = view.ocr->candidates[i];
            QJsonObject item;
            item.insert(QStringLiteral("id"), QStringLiteral("T%1").arg(i + 1));
            item.insert(QStringLiteral("raw_text"), QString::fromUtf8(candidate.rawText.c_str()));
            item.insert(QStringLiteral("normalized_text"), QString::fromUtf8(candidate.normalizedText.c_str()));
            item.insert(QStringLiteral("display_text"), QString::fromUtf8(candidate.displayText.c_str()));
            QString category = QStringLiteral("load_symbol_candidate");
            if (candidate.category == OcrCategory::Dimension)
                category = QStringLiteral("dimension_candidate");
            else if (candidate.category == OcrCategory::NodeLabel)
                category = QStringLiteral("node_label_candidate");
            item.insert(QStringLiteral("category"), category);
            item.insert(QStringLiteral("confidence"), candidate.confidence);
            // Keep the historical Tesseract JSON byte-for-byte compatible;
            // provenance fields are emitted only for V0.3/fusion candidates.
            if (!candidate.sourceEngine.empty()) {
                item.insert(QStringLiteral("source_engine"), QString::fromUtf8(candidate.sourceEngine.c_str()));
                item.insert(QStringLiteral("fusion_status"), QString::fromUtf8(candidate.fusionStatus.c_str()));
                item.insert(QStringLiteral("paddle_text"), QString::fromUtf8(candidate.paddleText.c_str()));
                item.insert(QStringLiteral("qwen_text"), QString::fromUtf8(candidate.qwenText.c_str()));
                item.insert(QStringLiteral("tesseract_text"), QString::fromUtf8(candidate.tesseractText.c_str()));
                item.insert(QStringLiteral("fusion_reason"), QString::fromUtf8(candidate.fusionReason.c_str()));
                item.insert(QStringLiteral("eligible_for_draft"), candidate.eligibleForDraft);
            }
            item.insert(QStringLiteral("x"), candidate.boundingBox.x);
            item.insert(QStringLiteral("y"), candidate.boundingBox.y);
            item.insert(QStringLiteral("width"), candidate.boundingBox.width);
            item.insert(QStringLiteral("height"), candidate.boundingBox.height);
            QString association = QStringLiteral("none");
            QString associatedId;
            if (candidate.associationType == OcrAssociationType::Node) {
                association = QStringLiteral("nearest_node_candidate");
                associatedId = QStringLiteral("N%1").arg(candidate.associatedIndex + 1);
            } else if (candidate.associationType == OcrAssociationType::Member) {
                association = QStringLiteral("nearest_member_candidate");
                associatedId = QStringLiteral("M%1").arg(candidate.associatedIndex + 1);
            } else if (candidate.associationType == OcrAssociationType::Load) {
                association = QStringLiteral("nearest_load_candidate");
                associatedId = QStringLiteral("L%1").arg(candidate.associatedIndex + 1);
            }
            item.insert(QStringLiteral("association_type"), association);
            if (!associatedId.isEmpty()) item.insert(QStringLiteral("associated_id"), associatedId);
            item.insert(QStringLiteral("association_distance_px"), candidate.associationDistance);
            item.insert(QStringLiteral("needs_human_review"), true);
            textArray.append(item);
        }
        ocrObject.insert(QStringLiteral("text_candidates"), textArray);
        root.insert(QStringLiteral("ocr_analysis"), ocrObject);
    }

    if ((view.draft != nullptr)) {
        QJsonObject modelObject;
        modelObject.insert(QStringLiteral("status"),
                           QStringLiteral("candidate_model_requires_human_review"));
        modelObject.insert(QStringLiteral("coordinate_system"),
                           QStringLiteral("source_image_pixels; x increases right, y increases down"));
        modelObject.insert(QStringLiteral("physical_units_known"), false);
        modelObject.insert(QStringLiteral("beam_found"), view.draft->beamFound);
        if (view.draft->beamFound) {
            QJsonObject beam;
            beam.insert(QStringLiteral("x1_px"), view.draft->beamStart.x);
            beam.insert(QStringLiteral("y1_px"), view.draft->beamStart.y);
            beam.insert(QStringLiteral("x2_px"), view.draft->beamEnd.x);
            beam.insert(QStringLiteral("y2_px"), view.draft->beamEnd.y);
            modelObject.insert(QStringLiteral("main_beam_candidate"), beam);
        }

        QJsonArray modelNodes;
        for (std::size_t i = 0; i < view.draft->nodes.size(); ++i) {
            const auto &node = view.draft->nodes[i];
            QJsonObject item;
            item.insert(QStringLiteral("id"), QStringLiteral("N%1").arg(i + 1));
            if (node.sourceNodeIndex >= 0) {
                item.insert(QStringLiteral("source_node_id"),
                            QStringLiteral("N%1").arg(node.sourceNodeIndex + 1));
            } else {
                item.insert(QStringLiteral("source_node_id"), QJsonValue(QJsonValue::Null));
            }
            item.insert(QStringLiteral("origin"), QString::fromUtf8(node.origin.c_str()));
            item.insert(QStringLiteral("x_px"), static_cast<double>(node.point.x));
            item.insert(QStringLiteral("y_px"), static_cast<double>(node.point.y));
            item.insert(QStringLiteral("label"), QString::fromUtf8(node.label.c_str()));
            item.insert(QStringLiteral("is_beam_endpoint"), node.isBeamEndpoint);
            if (node.supportIndex >= 0 && node.supportIndex < static_cast<int>(view.draft->supports.size())) {
                item.insert(QStringLiteral("support_id"),
                            QStringLiteral("SP%1").arg(node.supportIndex + 1));
            } else {
                item.insert(QStringLiteral("support_id"), QJsonValue(QJsonValue::Null));
            }
            item.insert(QStringLiteral("needs_human_review"), true);
            modelNodes.append(item);
        }
        modelObject.insert(QStringLiteral("nodes"), modelNodes);

        QJsonArray modelMembers;
        for (std::size_t i = 0; i < view.draft->members.size(); ++i) {
            const auto &member = view.draft->members[i];
            QJsonObject item;
            item.insert(QStringLiteral("id"), QStringLiteral("MB%1").arg(i + 1));
            if (member.sourceMemberIndex >= 0) {
                item.insert(QStringLiteral("source_member_id"),
                            QStringLiteral("M%1").arg(member.sourceMemberIndex + 1));
            } else {
                item.insert(QStringLiteral("source_member_id"), QJsonValue(QJsonValue::Null));
            }
            item.insert(QStringLiteral("source_segment_index"), member.segmentIndex + 1);
            if (member.startNodeIndex >= 0)
                item.insert(QStringLiteral("start_node_id"),
                            QStringLiteral("N%1").arg(member.startNodeIndex + 1));
            if (member.endNodeIndex >= 0)
                item.insert(QStringLiteral("end_node_id"),
                            QStringLiteral("N%1").arg(member.endNodeIndex + 1));
            item.insert(QStringLiteral("length_px"), member.lengthPixels);
            item.insert(QStringLiteral("dimension_text"),
                        QString::fromUtf8(member.dimensionText.c_str()));
            item.insert(QStringLiteral("symbolic_length"),
                        QString::fromUtf8(member.symbolicLength.c_str()));
            item.insert(QStringLiteral("dimension_source"),
                        QString::fromUtf8(member.dimensionSource.c_str()));
            item.insert(QStringLiteral("dimension_confidence"), member.dimensionConfidence);
            if (member.dimensionCandidateIndex >= 0)
                item.insert(QStringLiteral("dimension_text_id"),
                            QStringLiteral("T%1").arg(member.dimensionCandidateIndex + 1));
            else
                item.insert(QStringLiteral("dimension_text_id"), QJsonValue(QJsonValue::Null));
            item.insert(QStringLiteral("physical_length"), QJsonValue(QJsonValue::Null));
            item.insert(QStringLiteral("needs_human_review"), true);
            modelMembers.append(item);
        }
        modelObject.insert(QStringLiteral("members"), modelMembers);

        QJsonArray modelSupports;
        for (std::size_t i = 0; i < view.draft->supports.size(); ++i) {
            const auto &support = view.draft->supports[i];
            QJsonObject item;
            item.insert(QStringLiteral("id"), QStringLiteral("SP%1").arg(i + 1));
            item.insert(QStringLiteral("source_support_id"),
                        QStringLiteral("S%1").arg(support.sourceSupportIndex + 1));
            item.insert(QStringLiteral("type"), supportTypeJson(support.type));
            item.insert(QStringLiteral("type_label"), supportTypeChinese(support.type));
            if (support.nodeIndex >= 0)
                item.insert(QStringLiteral("node_id"),
                            QStringLiteral("N%1").arg(support.nodeIndex + 1));
            else
                item.insert(QStringLiteral("node_id"), QJsonValue(QJsonValue::Null));
            item.insert(QStringLiteral("confidence"), support.confidence);
            item.insert(QStringLiteral("needs_human_review"), true);
            modelSupports.append(item);
        }
        modelObject.insert(QStringLiteral("supports"), modelSupports);

        QJsonArray modelLoads;
        for (std::size_t i = 0; i < view.draft->loads.size(); ++i) {
            const auto &load = view.draft->loads[i];
            QJsonObject item;
            item.insert(QStringLiteral("id"), QStringLiteral("LD%1").arg(i + 1));
            item.insert(QStringLiteral("source_load_id"),
                        QStringLiteral("L%1").arg(load.sourceLoadIndex + 1));
            QString kind = QStringLiteral("distributed_load_candidate");
            QString kindLabel = QStringLiteral("均布载荷候选");
            if (load.kind == LoadKind::PointForce) {
                kind = QStringLiteral("point_force_candidate");
                kindLabel = QStringLiteral("集中力候选");
            } else if (load.kind == LoadKind::Couple) {
                kind = QStringLiteral("couple_candidate");
                kindLabel = QStringLiteral("力偶候选");
            }
            item.insert(QStringLiteral("kind"), kind);
            item.insert(QStringLiteral("kind_label"), kindLabel);
            QString direction = QStringLiteral("unknown");
            if (load.direction == LoadDirection::Down) direction = QStringLiteral("down");
            else if (load.direction == LoadDirection::Up) direction = QStringLiteral("up");
            else if (load.direction == LoadDirection::Left) direction = QStringLiteral("left");
            else if (load.direction == LoadDirection::Right) direction = QStringLiteral("right");
            item.insert(QStringLiteral("direction"), direction);
            QString momentSense = QStringLiteral("unknown");
            if (load.momentSense == MomentSense::Clockwise)
                momentSense = QStringLiteral("clockwise_candidate");
            else if (load.momentSense == MomentSense::CounterClockwise)
                momentSense = QStringLiteral("counterclockwise_candidate");
            item.insert(QStringLiteral("moment_sense"), momentSense);
            item.insert(QStringLiteral("start_x_px"), static_cast<double>(load.startPoint.x));
            item.insert(QStringLiteral("start_y_px"), static_cast<double>(load.startPoint.y));
            item.insert(QStringLiteral("end_x_px"), static_cast<double>(load.endPoint.x));
            item.insert(QStringLiteral("end_y_px"), static_cast<double>(load.endPoint.y));
            item.insert(QStringLiteral("application_x_px"), static_cast<double>(load.applicationPoint.x));
            item.insert(QStringLiteral("application_y_px"), static_cast<double>(load.applicationPoint.y));
            if (load.applicationNodeIndex >= 0) {
                item.insert(QStringLiteral("application_node_id"),
                            QStringLiteral("N%1").arg(load.applicationNodeIndex + 1));
            } else {
                item.insert(QStringLiteral("application_node_id"), QJsonValue(QJsonValue::Null));
            }
            item.insert(QStringLiteral("association_mode"),
                        QString::fromUtf8(load.associationMode.c_str()));
            QJsonArray memberIds;
            for (const int memberIndex : load.memberIndices) {
                memberIds.append(QStringLiteral("MB%1").arg(memberIndex + 1));
            }
            item.insert(QStringLiteral("member_ids"), memberIds);
            QJsonArray textIds;
            for (const int textIndex : load.textCandidateIndices) {
                textIds.append(QStringLiteral("T%1").arg(textIndex + 1));
            }
            item.insert(QStringLiteral("text_candidate_ids"), textIds);
            item.insert(QStringLiteral("symbol_text"), QString::fromUtf8(load.symbolText.c_str()));
            item.insert(QStringLiteral("normalized_expression"),
                        QString::fromUtf8(load.normalizedExpression.c_str()));
            item.insert(QStringLiteral("confidence"), load.confidence);
            item.insert(QStringLiteral("needs_human_review"), true);
            modelLoads.append(item);
        }
        modelObject.insert(QStringLiteral("loads"), modelLoads);

        QJsonArray warnings;
        for (const auto &warning : view.draft->warnings) {
            warnings.append(QString::fromUtf8(warning.c_str()));
        }
        modelObject.insert(QStringLiteral("warnings"), warnings);
        root.insert(QStringLiteral("model_draft"), modelObject);
    }

    return root;
}

bool writeLegacyResultJson(const QString &path, const ResultExportView &view, QString *error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    const QByteArray bytes = QJsonDocument(makeLegacyResultJson(view)).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}
