#include "model.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

namespace {

struct SegmentProjection {
    double t = 0.0;
    cv::Point2f point;
    double distance = std::numeric_limits<double>::infinity();
};

std::string compactLower(std::string text)
{
    std::string result;
    result.reserve(text.size());
    for (const unsigned char ch : text) {
        if (std::isspace(ch)) continue;
        result.push_back(static_cast<char>(std::tolower(ch)));
    }
    return result;
}

double distanceBetween(const cv::Point2f &a, const cv::Point2f &b)
{
    return std::hypot(static_cast<double>(a.x - b.x),
                      static_cast<double>(a.y - b.y));
}

SegmentProjection projectToSegment(const cv::Point2f &point,
                                    const cv::Point2f &start,
                                    const cv::Point2f &end)
{
    const double dx = static_cast<double>(end.x - start.x);
    const double dy = static_cast<double>(end.y - start.y);
    const double lengthSquared = dx * dx + dy * dy;

    SegmentProjection result;
    if (lengthSquared <= 1e-12) {
        result.point = start;
        result.distance = distanceBetween(point, start);
        return result;
    }

    const double px = static_cast<double>(point.x - start.x);
    const double py = static_cast<double>(point.y - start.y);
    result.t = std::clamp((px * dx + py * dy) / lengthSquared, 0.0, 1.0);
    result.point = cv::Point2f(
        static_cast<float>(start.x + result.t * dx),
        static_cast<float>(start.y + result.t * dy));
    result.distance = distanceBetween(point, result.point);
    return result;
}

double beamParameter(const cv::Point2f &point,
                     const cv::Point2f &beamStart,
                     const cv::Point2f &beamEnd)
{
    const double dx = static_cast<double>(beamEnd.x - beamStart.x);
    const double dy = static_cast<double>(beamEnd.y - beamStart.y);
    const double lengthSquared = dx * dx + dy * dy;
    if (lengthSquared <= 1e-12) return 0.0;

    const double px = static_cast<double>(point.x - beamStart.x);
    const double py = static_cast<double>(point.y - beamStart.y);
    return std::clamp((px * dx + py * dy) / lengthSquared, 0.0, 1.0);
}

int findNearestNode(const std::vector<ModelDraftNode> &nodes,
                    const cv::Point2f &point,
                    double *distanceOut = nullptr)
{
    int bestIndex = -1;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const double distance = distanceBetween(nodes[i].point, point);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestIndex = static_cast<int>(i);
        }
    }
    if (distanceOut) *distanceOut = bestDistance;
    return bestIndex;
}

void addLoadApplicationNode(StructuralModelDraft &draft,
                            const cv::Point2f &point,
                            double mergeTolerance)
{
    for (const auto &node : draft.nodes) {
        if (distanceBetween(node.point, point) <= mergeTolerance) return;
    }

    ModelDraftNode node;
    node.sourceNodeIndex = -1;
    node.point = point;
    node.origin = "load_application_candidate";
    node.isBeamEndpoint = false;
    draft.nodes.push_back(std::move(node));
}

int loadExpressionSpecificity(const std::string &text)
{
    const std::string value = compactLower(text);
    if (value.empty()) return 0;
    if (value.find('=') != std::string::npos &&
        (value.find('q') != std::string::npos ||
         value.find('f') != std::string::npos ||
         value.find('m') != std::string::npos)) return 4;
    if (value.size() >= 3 &&
        value.compare(value.size() - 3, 3, "qa2") == 0) return 4;
    if (value.size() >= 2 &&
        value.compare(value.size() - 2, 2, "qa") == 0) return 3;
    if (value == "q" || value == "f" || value == "m") return 1;
    return 0;
}

void createMembersFromSourceTopology(const StructureAnalysis &structure,
                                     StructuralModelDraft &draft,
                                     double beamLength)
{
    // Rebuilding is intentional: V0.8.2 may add dimension-inferred nodes
    // after an initial topology pass, so never append duplicate member pieces.
    draft.members.clear();
    const double nodeOnMemberTolerance = std::max(6.0, beamLength * 0.035);
    const double minimumSegmentLength = std::max(1.0, beamLength * 0.002);

    for (std::size_t sourceIndex = 0;
         sourceIndex < structure.members.size(); ++sourceIndex) {
        const auto &sourceMember = structure.members[sourceIndex];
        if (sourceMember.startNodeIndex < 0 || sourceMember.endNodeIndex < 0 ||
            sourceMember.startNodeIndex >= static_cast<int>(structure.nodes.size()) ||
            sourceMember.endNodeIndex >= static_cast<int>(structure.nodes.size())) continue;

        const cv::Point2f start =
            structure.nodes[static_cast<std::size_t>(sourceMember.startNodeIndex)].point;
        const cv::Point2f end =
            structure.nodes[static_cast<std::size_t>(sourceMember.endNodeIndex)].point;

        std::vector<std::pair<double, int>> breakpoints;
        for (std::size_t nodeIndex = 0; nodeIndex < draft.nodes.size(); ++nodeIndex) {
            const auto projection = projectToSegment(
                draft.nodes[nodeIndex].point, start, end);
            if (projection.distance <= nodeOnMemberTolerance) {
                breakpoints.emplace_back(projection.t, static_cast<int>(nodeIndex));
            }
        }

        std::sort(breakpoints.begin(), breakpoints.end(),
            [](const auto &a, const auto &b) {
                if (std::abs(a.first - b.first) > 1e-8) return a.first < b.first;
                return a.second < b.second;
            });

        std::vector<std::pair<double, int>> uniqueBreakpoints;
        for (const auto &point : breakpoints) {
            if (!uniqueBreakpoints.empty() &&
                distanceBetween(
                    draft.nodes[static_cast<std::size_t>(uniqueBreakpoints.back().second)].point,
                    draft.nodes[static_cast<std::size_t>(point.second)].point) <=
                    nodeOnMemberTolerance * 0.25) continue;
            uniqueBreakpoints.push_back(point);
        }

        int subSegmentIndex = 0;
        for (std::size_t i = 0; i + 1 < uniqueBreakpoints.size(); ++i) {
            const int startNode = uniqueBreakpoints[i].second;
            const int endNode = uniqueBreakpoints[i + 1].second;
            if (startNode == endNode) continue;
            const double length = distanceBetween(
                draft.nodes[static_cast<std::size_t>(startNode)].point,
                draft.nodes[static_cast<std::size_t>(endNode)].point);
            if (length < minimumSegmentLength) continue;

            ModelDraftMember member;
            member.sourceMemberIndex = static_cast<int>(sourceIndex);
            member.segmentIndex = subSegmentIndex++;
            member.startNodeIndex = startNode;
            member.endNodeIndex = endNode;
            member.lengthPixels = length;
            draft.members.push_back(std::move(member));
        }
    }

    if (draft.members.empty() && draft.nodes.size() >= 2) {
        std::vector<std::pair<double, int>> ordered;
        for (std::size_t i = 0; i < draft.nodes.size(); ++i) {
            ordered.emplace_back(
                beamParameter(draft.nodes[i].point, draft.beamStart, draft.beamEnd),
                static_cast<int>(i));
        }
        std::sort(ordered.begin(), ordered.end());
        for (std::size_t i = 0; i + 1 < ordered.size(); ++i) {
            const int a = ordered[i].second;
            const int b = ordered[i + 1].second;
            const double length = distanceBetween(
                draft.nodes[static_cast<std::size_t>(a)].point,
                draft.nodes[static_cast<std::size_t>(b)].point);
            if (length < minimumSegmentLength) continue;
            ModelDraftMember member;
            member.sourceMemberIndex = -1;
            member.segmentIndex = static_cast<int>(i);
            member.startNodeIndex = a;
            member.endNodeIndex = b;
            member.lengthPixels = length;
            draft.members.push_back(std::move(member));
        }
    }
}

double dimensionCoefficient(const std::string &text)
{
    const std::string expression = symbolicDimensionExpression(text);
    if (expression.empty()) return 0.0;
    if (expression == "a") return 1.0;
    const std::size_t star = expression.find("*a");
    if (star == std::string::npos) return 0.0;
    try {
        return std::stod(expression.substr(0, star));
    } catch (...) {
        return 0.0;
    }
}

void addDimensionInferredNodes(StructuralModelDraft &draft,
                               const OcrAnalysis &ocr,
                               double beamLength,
                               double mergeTolerance)
{
    if (draft.members.empty() || beamLength <= 1e-6) return;

    struct DimensionOnMember {
        int textIndex = -1;
        double t = 0.0;
        double coefficient = 0.0;
        cv::Point2f center;
        double confidence = 0.0;
    };

    std::vector<std::vector<DimensionOnMember>> grouped(draft.members.size());
    const double maximumDistance = std::max(30.0, beamLength * 0.35);

    // First associate every dimension label to the currently known member
    // interval. This avoids treating a missing middle label as if the other
    // labels described the entire beam (e.g. sample_03).
    for (std::size_t textIndex = 0; textIndex < ocr.candidates.size(); ++textIndex) {
        const auto &candidate = ocr.candidates[textIndex];
        if (!candidate.eligibleForDraft || candidate.category != OcrCategory::Dimension) continue;
        const double coefficient = dimensionCoefficient(candidate.normalizedText);
        if (coefficient <= 0.0) continue;

        const cv::Point2f center(
            static_cast<float>(candidate.boundingBox.x + candidate.boundingBox.width * 0.5),
            static_cast<float>(candidate.boundingBox.y + candidate.boundingBox.height * 0.5));

        int bestMember = -1;
        double bestDistance = std::numeric_limits<double>::infinity();
        double bestT = 0.0;
        for (std::size_t memberIndex = 0; memberIndex < draft.members.size(); ++memberIndex) {
            const auto &member = draft.members[memberIndex];
            if (member.startNodeIndex < 0 || member.endNodeIndex < 0 ||
                member.startNodeIndex >= static_cast<int>(draft.nodes.size()) ||
                member.endNodeIndex >= static_cast<int>(draft.nodes.size())) continue;
            const auto projection = projectToSegment(
                center,
                draft.nodes[static_cast<std::size_t>(member.startNodeIndex)].point,
                draft.nodes[static_cast<std::size_t>(member.endNodeIndex)].point);
            if (projection.distance < bestDistance) {
                bestDistance = projection.distance;
                bestMember = static_cast<int>(memberIndex);
                bestT = projection.t;
            }
        }
        if (bestMember < 0 || bestDistance > maximumDistance) continue;
        grouped[static_cast<std::size_t>(bestMember)].push_back(
            {static_cast<int>(textIndex), bestT, coefficient, center, candidate.confidence});
    }

    int inferredCount = 0;
    for (std::size_t memberIndex = 0; memberIndex < grouped.size(); ++memberIndex) {
        auto &dimensions = grouped[memberIndex];
        if (dimensions.size() < 2) continue;
        std::sort(dimensions.begin(), dimensions.end(),
            [](const DimensionOnMember &a, const DimensionOnMember &b) {
                return a.t < b.t;
            });
        std::vector<DimensionOnMember> uniqueDimensions;
        for (const auto &dimension : dimensions) {
            if (!uniqueDimensions.empty() &&
                std::abs(uniqueDimensions.back().t - dimension.t) < 0.06) {
                if (dimension.confidence > uniqueDimensions.back().confidence)
                    uniqueDimensions.back() = dimension;
                continue;
            }
            uniqueDimensions.push_back(dimension);
        }
        dimensions.swap(uniqueDimensions);
        if (dimensions.size() < 2) continue;

        const auto &member = draft.members[memberIndex];
        if (member.startNodeIndex < 0 || member.endNodeIndex < 0) continue;
        const cv::Point2f start = draft.nodes[static_cast<std::size_t>(member.startNodeIndex)].point;
        const cv::Point2f end = draft.nodes[static_cast<std::size_t>(member.endNodeIndex)].point;
        const double totalCoefficient = std::accumulate(
            dimensions.begin(), dimensions.end(), 0.0,
            [](double sum, const DimensionOnMember &item) { return sum + item.coefficient; });
        if (totalCoefficient <= 0.0) continue;

        double cumulative = 0.0;
        for (std::size_t i = 0; i + 1 < dimensions.size(); ++i) {
            cumulative += dimensions[i].coefficient;
            const double t = cumulative / totalCoefficient;
            // Reject implausibly tiny end pieces; these are more likely OCR
            // duplication or a dimension that belongs to another interval.
            if (t < 0.04 || t > 0.96) continue;
            const cv::Point2f inferred(
                static_cast<float>(start.x + t * (end.x - start.x)),
                static_cast<float>(start.y + t * (end.y - start.y)));

            bool alreadyPresent = false;
            for (const auto &node : draft.nodes) {
                if (distanceBetween(node.point, inferred) <= mergeTolerance * 1.5) {
                    alreadyPresent = true;
                    break;
                }
            }
            if (alreadyPresent) continue;

            ModelDraftNode node;
            node.sourceNodeIndex = -1;
            node.point = inferred;
            node.origin = "dimension_inferred_candidate";
            node.isBeamEndpoint = false;
            draft.nodes.push_back(std::move(node));
            ++inferredCount;
        }
    }

    if (inferredCount > 0) {
        draft.warnings.push_back(
            "已根据同一杆段上的多个尺寸标注及其比例推断内部节点；节点位置属于几何候选，必须人工核对。 ");
    }
}

void associateNodeLabels(StructuralModelDraft &draft,
                         const OcrAnalysis &ocr,
                         double beamLength)
{
    const double maximumDistance = std::max(12.0, beamLength * 0.18);
    std::vector<double> bestConfidence(draft.nodes.size(), -1.0);
    for (const auto &candidate : ocr.candidates) {
        if (!candidate.eligibleForDraft || candidate.category != OcrCategory::NodeLabel) continue;
        const cv::Point2f center(
            static_cast<float>(candidate.boundingBox.x + candidate.boundingBox.width * 0.5),
            static_cast<float>(candidate.boundingBox.y + candidate.boundingBox.height * 0.5));
        double distance = std::numeric_limits<double>::infinity();
        const int nodeIndex = findNearestNode(draft.nodes, center, &distance);
        if (nodeIndex < 0 || distance > maximumDistance) continue;
        const std::size_t index = static_cast<std::size_t>(nodeIndex);
        if (candidate.confidence > bestConfidence[index]) {
            std::string label = candidate.normalizedText;
            // Single-letter node labels are conventionally uppercase (A/B/C/D).
            // OCR often reads a printed C or D as lowercase c/d.
            if (label.size() == 1 &&
                std::isalpha(static_cast<unsigned char>(label.front()))) {
                label.front() = static_cast<char>(
                    std::toupper(static_cast<unsigned char>(label.front())));
            }
            draft.nodes[index].label = std::move(label);
            bestConfidence[index] = candidate.confidence;
        }
    }
}

void associateDimensions(StructuralModelDraft &draft,
                         const OcrAnalysis &ocr,
                         double beamLength)
{
    const double maximumDistance = std::max(30.0, beamLength * 0.35);
    std::vector<bool> memberHasDimension(draft.members.size(), false);

    for (std::size_t textIndex = 0; textIndex < ocr.candidates.size(); ++textIndex) {
        const auto &candidate = ocr.candidates[textIndex];
        if (!candidate.eligibleForDraft || candidate.category != OcrCategory::Dimension) continue;
        const std::string expression = symbolicDimensionExpression(candidate.normalizedText);
        if (expression.empty()) continue;

        const cv::Point2f center(
            static_cast<float>(candidate.boundingBox.x + candidate.boundingBox.width * 0.5),
            static_cast<float>(candidate.boundingBox.y + candidate.boundingBox.height * 0.5));

        int bestMember = -1;
        double bestDistance = std::numeric_limits<double>::infinity();
        for (std::size_t memberIndex = 0; memberIndex < draft.members.size(); ++memberIndex) {
            const auto &member = draft.members[memberIndex];
            if (member.startNodeIndex < 0 || member.endNodeIndex < 0) continue;
            const auto &start = draft.nodes[static_cast<std::size_t>(member.startNodeIndex)].point;
            const auto &end = draft.nodes[static_cast<std::size_t>(member.endNodeIndex)].point;
            const double distance = projectToSegment(center, start, end).distance;
            if (distance < bestDistance) {
                bestDistance = distance;
                bestMember = static_cast<int>(memberIndex);
            }
        }

        if (bestMember < 0 || bestDistance > maximumDistance) continue;
        auto &member = draft.members[static_cast<std::size_t>(bestMember)];
        if (memberHasDimension[static_cast<std::size_t>(bestMember)]) {
            const int previousIndex = member.dimensionCandidateIndex;
            if (previousIndex >= 0 &&
                previousIndex < static_cast<int>(ocr.candidates.size()) &&
                ocr.candidates[static_cast<std::size_t>(previousIndex)].confidence >=
                    candidate.confidence) continue;
        }
        member.dimensionText = candidate.displayText;
        member.symbolicLength = expression;
        member.dimensionCandidateIndex = static_cast<int>(textIndex);
        member.dimensionSource = "ocr";
        member.dimensionConfidence = candidate.confidence;
        memberHasDimension[static_cast<std::size_t>(bestMember)] = true;
    }
}

void inferMissingDimensionsFromEqualPixelSegments(StructuralModelDraft &draft,
                                                   double relativeTolerance = 0.18)
{
    if (draft.members.size() < 3 || draft.beamFound == false) return;

    // Work in beam-axis order. This rule is deliberately narrow: only one
    // unlabeled interior segment bracketed by two OCR-labeled segments with
    // the same symbolic dimension may inherit that symbol, and only when the
    // pixel lengths are sufficiently similar. The result remains a candidate.
    std::vector<int> ordered;
    ordered.reserve(draft.members.size());
    for (std::size_t i = 0; i < draft.members.size(); ++i) {
        ordered.push_back(static_cast<int>(i));
    }
    std::sort(ordered.begin(), ordered.end(), [&](int left, int right) {
        const auto midpoint = [&](int index) {
            const auto &member = draft.members[static_cast<std::size_t>(index)];
            if (member.startNodeIndex < 0 || member.endNodeIndex < 0 ||
                member.startNodeIndex >= static_cast<int>(draft.nodes.size()) ||
                member.endNodeIndex >= static_cast<int>(draft.nodes.size())) return 0.0;
            const auto &a = draft.nodes[static_cast<std::size_t>(member.startNodeIndex)].point;
            const auto &b = draft.nodes[static_cast<std::size_t>(member.endNodeIndex)].point;
            const cv::Point2f middle((a.x + b.x) * 0.5F, (a.y + b.y) * 0.5F);
            return beamParameter(middle, draft.beamStart, draft.beamEnd);
        };
        return midpoint(left) < midpoint(right);
    });

    for (std::size_t position = 1; position + 1 < ordered.size(); ++position) {
        auto &middle = draft.members[static_cast<std::size_t>(ordered[position])];
        if (!middle.symbolicLength.empty() || middle.lengthPixels <= 1.0) continue;

        const auto &left = draft.members[static_cast<std::size_t>(ordered[position - 1])];
        const auto &right = draft.members[static_cast<std::size_t>(ordered[position + 1])];
        if (left.symbolicLength.empty() ||
            left.symbolicLength != right.symbolicLength ||
            left.dimensionSource != "ocr" || right.dimensionSource != "ocr") continue;

        const double expectedLength = (left.lengthPixels + right.lengthPixels) * 0.5;
        if (expectedLength <= 1.0) continue;
        const double middleDeviation = std::abs(middle.lengthPixels - expectedLength) /
                                       expectedLength;
        const double neighborDeviation = std::abs(left.lengthPixels - right.lengthPixels) /
                                         expectedLength;
        if (middleDeviation > relativeTolerance ||
            neighborDeviation > relativeTolerance) continue;

        middle.symbolicLength = left.symbolicLength;
        middle.dimensionText = left.dimensionText;
        middle.dimensionCandidateIndex = -1;
        middle.dimensionSource = "equal_pixel_length_inference_candidate";
        // This is a rule score, not a calibrated probability.
        middle.dimensionConfidence = 0.45;
    }
}

void attachSupports(const StructureAnalysis &structure,
                    StructuralModelDraft &draft,
                    double nodeLinkTolerance)
{
    for (std::size_t i = 0; i < structure.supportCandidates.size(); ++i) {
        const auto &sourceSupport = structure.supportCandidates[i];
        ModelDraftSupport support;
        support.sourceSupportIndex = static_cast<int>(i);
        support.type = sourceSupport.type;
        support.confidence = sourceSupport.confidence;

        double bestDistance = std::numeric_limits<double>::infinity();
        const int bestNode = findNearestNode(draft.nodes, sourceSupport.point, &bestDistance);
        if (bestNode >= 0 && bestDistance <= nodeLinkTolerance) {
            support.nodeIndex = bestNode;
            draft.nodes[static_cast<std::size_t>(bestNode)].supportIndex =
                static_cast<int>(draft.supports.size());
        }
        draft.supports.push_back(std::move(support));
    }
}

std::vector<int> membersIncidentToNode(const StructuralModelDraft &draft, int nodeIndex)
{
    std::vector<int> result;
    if (nodeIndex < 0) return result;
    for (std::size_t i = 0; i < draft.members.size(); ++i) {
        const auto &member = draft.members[i];
        if (member.startNodeIndex == nodeIndex || member.endNodeIndex == nodeIndex) {
            result.push_back(static_cast<int>(i));
        }
    }
    return result;
}

std::vector<int> membersOverlappingDistributedLoad(
    const StructuralModelDraft &draft,
    const cv::Point2f &loadStart,
    const cv::Point2f &loadEnd,
    double minimumOverlapPixels)
{
    std::vector<int> result;
    const double loadT0 = beamParameter(loadStart, draft.beamStart, draft.beamEnd);
    const double loadT1 = beamParameter(loadEnd, draft.beamStart, draft.beamEnd);
    const double loadMin = std::min(loadT0, loadT1);
    const double loadMax = std::max(loadT0, loadT1);
    const double beamLength = distanceBetween(draft.beamStart, draft.beamEnd);

    for (std::size_t i = 0; i < draft.members.size(); ++i) {
        const auto &member = draft.members[i];
        if (member.startNodeIndex < 0 || member.endNodeIndex < 0) continue;
        const auto &start = draft.nodes[static_cast<std::size_t>(member.startNodeIndex)].point;
        const auto &end = draft.nodes[static_cast<std::size_t>(member.endNodeIndex)].point;
        const double memberT0 = beamParameter(start, draft.beamStart, draft.beamEnd);
        const double memberT1 = beamParameter(end, draft.beamStart, draft.beamEnd);
        const double overlapT =
            std::min(std::max(memberT0, memberT1), loadMax) -
            std::max(std::min(memberT0, memberT1), loadMin);
        const double overlapPixels = std::max(0.0, overlapT) * beamLength;
        if (overlapPixels > minimumOverlapPixels) result.push_back(static_cast<int>(i));
    }
    return result;
}

void attachLoads(const LoadAnalysis &loads,
                 const OcrAnalysis &ocr,
                 StructuralModelDraft &draft,
                 double nodeMergeTolerance,
                 double beamLength)
{
    const double minimumDistributedOverlap = std::max(1.0, beamLength * 0.005);
    const double loadNodeTolerance = std::max(8.0, beamLength * 0.06);

    for (std::size_t i = 0; i < loads.candidates.size(); ++i) {
        const auto &sourceLoad = loads.candidates[i];
        ModelDraftLoad load;
        load.sourceLoadIndex = static_cast<int>(i);
        load.kind = sourceLoad.kind;
        load.direction = sourceLoad.direction;
        load.momentSense = sourceLoad.momentSense;
        load.startPoint = sourceLoad.startPoint;
        load.endPoint = sourceLoad.endPoint;
        load.applicationPoint = sourceLoad.applicationPoint;
        load.confidence = sourceLoad.confidence;

        if (sourceLoad.kind == LoadKind::Distributed) {
            load.associationMode = "member_interval_overlap";
            load.memberIndices = membersOverlappingDistributedLoad(
                draft, sourceLoad.startPoint, sourceLoad.endPoint,
                minimumDistributedOverlap);
        } else {
            const auto projection = projectToSegment(
                sourceLoad.applicationPoint, draft.beamStart, draft.beamEnd);
            double nearestNodeDistance = std::numeric_limits<double>::infinity();
            const int nearestNode = findNearestNode(
                draft.nodes, projection.point, &nearestNodeDistance);

            if (nearestNode >= 0 &&
                nearestNodeDistance <= std::max(nodeMergeTolerance * 1.5,
                                                 loadNodeTolerance * 0.35)) {
                load.applicationNodeIndex = nearestNode;
                load.associationMode = "application_node";
                load.memberIndices = membersIncidentToNode(draft, nearestNode);
            } else {
                load.associationMode = "member_application_point";
                double bestDistance = std::numeric_limits<double>::infinity();
                int bestMember = -1;
                for (std::size_t memberIndex = 0;
                     memberIndex < draft.members.size(); ++memberIndex) {
                    const auto &member = draft.members[memberIndex];
                    if (member.startNodeIndex < 0 || member.endNodeIndex < 0) continue;
                    const double distance = projectToSegment(
                        projection.point,
                        draft.nodes[static_cast<std::size_t>(member.startNodeIndex)].point,
                        draft.nodes[static_cast<std::size_t>(member.endNodeIndex)].point).distance;
                    if (distance < bestDistance) {
                        bestDistance = distance;
                        bestMember = static_cast<int>(memberIndex);
                    }
                }
                if (bestMember >= 0 && bestDistance <= loadNodeTolerance) {
                    load.memberIndices.push_back(bestMember);
                }
            }
        }

        // Prefer a complete expression (e.g. Mc=qa²) over a nearby generic
        // token (e.g. M), even if the generic token has a higher OCR score.
        int bestSpecificity = -1;
        double bestConfidence = -1.0;
        double bestDistance = std::numeric_limits<double>::infinity();
        for (std::size_t textIndex = 0; textIndex < ocr.candidates.size(); ++textIndex) {
            const auto &candidate = ocr.candidates[textIndex];
            if (!candidate.eligibleForDraft || candidate.category != OcrCategory::LoadSymbol ||
                candidate.associationType != OcrAssociationType::Load ||
                candidate.associatedIndex != static_cast<int>(i)) continue;

            load.textCandidateIndices.push_back(static_cast<int>(textIndex));
            const int specificity = loadExpressionSpecificity(candidate.normalizedText);
            const double distance = candidate.associationDistance >= 0.0
                ? candidate.associationDistance : std::numeric_limits<double>::infinity();
            const bool better =
                specificity > bestSpecificity ||
                (specificity == bestSpecificity && candidate.confidence > bestConfidence) ||
                (specificity == bestSpecificity &&
                 std::abs(candidate.confidence - bestConfidence) < 1e-6 &&
                 distance < bestDistance);
            if (!better) continue;

            bestSpecificity = specificity;
            bestConfidence = candidate.confidence;
            bestDistance = distance;
            load.symbolText = candidate.displayText;
            load.normalizedExpression = structuralLoadExpression(candidate.normalizedText);
        }
        draft.loads.push_back(std::move(load));
    }
}

} // namespace

std::string symbolicDimensionExpression(const std::string &text)
{
    const std::string value = compactLower(text);
    if (value == "a") return "a";
    if (value.size() >= 2 && value.back() == 'a') {
        const std::string coefficient = value.substr(0, value.size() - 1);
        if (coefficient.empty()) return "a";
        if (std::all_of(coefficient.begin(), coefficient.end(),
                        [](unsigned char ch) { return std::isdigit(ch) != 0; })) {
            if (coefficient == "1") return "a";
            return coefficient + "*a";
        }
    }
    return {};
}

std::string structuralLoadExpression(const std::string &text)
{
    const std::string value = compactLower(text);
    if (value == "q") return "q";
    if (value == "qa") return "q*a";
    if (value == "qa2") return "q*a^2";
    if (value == "f=qa") return "F=q*a";
    if (value == "f=qa2") return "F=q*a^2";
    if (value == "m=qa") return "M=q*a";
    if (value == "m=qa2") return "M=q*a^2";
    if (value == "mc=qa") return "M_c=q*a";
    if (value == "mc=qa2" || value == "m_c=qa2") return "M_c=q*a^2";
    if (value == "f") return "F";
    if (value == "m") return "M";
    return {};
}

cv::Mat annotateModelDraftOverlay(const cv::Mat &base,
                                  const StructuralModelDraft &draft)
{
    if (base.empty()) return {};
    cv::Mat annotated = base.clone();
    if (!draft.beamFound) return annotated;

    const cv::Scalar memberColor(255, 190, 0);
    const cv::Scalar generatedNodeColor(220, 0, 220);

    for (std::size_t i = 0; i < draft.members.size(); ++i) {
        const auto &member = draft.members[i];
        if (member.startNodeIndex < 0 || member.endNodeIndex < 0 ||
            member.startNodeIndex >= static_cast<int>(draft.nodes.size()) ||
            member.endNodeIndex >= static_cast<int>(draft.nodes.size())) continue;

        const cv::Point start(
            cvRound(draft.nodes[static_cast<std::size_t>(member.startNodeIndex)].point.x),
            cvRound(draft.nodes[static_cast<std::size_t>(member.startNodeIndex)].point.y));
        const cv::Point end(
            cvRound(draft.nodes[static_cast<std::size_t>(member.endNodeIndex)].point.x),
            cvRound(draft.nodes[static_cast<std::size_t>(member.endNodeIndex)].point.y));
        cv::line(annotated, start, end, memberColor, 2, cv::LINE_AA);

        const cv::Point midpoint((start.x + end.x) / 2,
            std::min(annotated.rows - 5,
                     std::max(12, (start.y + end.y) / 2 + 13)));
        const std::string label = "MB" + std::to_string(i + 1);
        cv::putText(annotated, label, midpoint, cv::FONT_HERSHEY_SIMPLEX,
                    0.32, cv::Scalar(0, 0, 0), 3, cv::LINE_AA);
        cv::putText(annotated, label, midpoint, cv::FONT_HERSHEY_SIMPLEX,
                    0.32, memberColor, 1, cv::LINE_AA);
    }

    for (std::size_t i = 0; i < draft.nodes.size(); ++i) {
        const auto &node = draft.nodes[i];
        if (node.sourceNodeIndex >= 0) continue;
        const cv::Point center(cvRound(node.point.x), cvRound(node.point.y));
        cv::circle(annotated, center, 7, generatedNodeColor, 2, cv::LINE_AA);
        const cv::Point labelPoint(
            std::min(annotated.cols - 30, center.x + 7),
            std::min(annotated.rows - 5, std::max(12, center.y + 23)));
        const std::string label = "N" + std::to_string(i + 1) + "*";
        cv::putText(annotated, label, labelPoint, cv::FONT_HERSHEY_SIMPLEX,
                    0.34, cv::Scalar(0, 0, 0), 3, cv::LINE_AA);
        cv::putText(annotated, label, labelPoint, cv::FONT_HERSHEY_SIMPLEX,
                    0.34, generatedNodeColor, 1, cv::LINE_AA);
    }
    return annotated;
}

StructuralModelDraft buildStructuralModelDraft(const StructureAnalysis &structure,
                                                const LoadAnalysis &loads,
                                                const OcrAnalysis &ocr)
{
    StructuralModelDraft draft;
    draft.generated = true;
    draft.beamFound = structure.beamFound;
    draft.beamStart = structure.beamStart;
    draft.beamEnd = structure.beamEnd;

    const double beamLength = structure.beamFound
        ? distanceBetween(structure.beamStart, structure.beamEnd) : 0.0;
    const double nodeMergeTolerance = std::max(4.0, beamLength * 0.025);
    const double nodeLinkTolerance = std::max(10.0, beamLength * 0.045);

    // 1. Copy source geometry nodes and retain their original IDs.
    for (std::size_t i = 0; i < structure.nodes.size(); ++i) {
        const auto &sourceNode = structure.nodes[i];
        ModelDraftNode node;
        node.sourceNodeIndex = static_cast<int>(i);
        node.point = sourceNode.point;
        node.isBeamEndpoint = sourceNode.isBeamEndpoint;
        node.origin = sourceNode.isBeamEndpoint
            ? "beam_endpoint"
            : (sourceNode.isSupportCandidate ? "support_candidate"
                                             : "geometry_candidate");
        draft.nodes.push_back(std::move(node));
    }

    // 2. Interior point forces/couples create model nodes. Nearby candidates
    // are merged, so a force and a couple at the same point share one node.
    if (structure.beamFound && beamLength > 1e-6) {
        const double axisTolerance = std::max(8.0, beamLength * 0.06);
        for (const auto &load : loads.candidates) {
            if (load.kind == LoadKind::Distributed) continue;
            const auto projection = projectToSegment(
                load.applicationPoint, draft.beamStart, draft.beamEnd);
            if (projection.distance > axisTolerance ||
                projection.t <= 0.015 || projection.t >= 0.985) continue;
            addLoadApplicationNode(draft, projection.point, nodeMergeTolerance);
        }
    }

    // 3. Sort nodes along the beam axis, not merely by image x-coordinate.
    if (structure.beamFound) {
        std::sort(draft.nodes.begin(), draft.nodes.end(),
            [&](const ModelDraftNode &a, const ModelDraftNode &b) {
                const double ta = beamParameter(a.point, draft.beamStart, draft.beamEnd);
                const double tb = beamParameter(b.point, draft.beamStart, draft.beamEnd);
                if (std::abs(ta - tb) > 1e-8) return ta < tb;
                return a.point.y < b.point.y;
            });
    }

    // 4. Build an initial topology from geometric and load-application nodes.
    createMembersFromSourceTopology(structure, draft, beamLength);

    // 5. If several dimension labels belong to one still-unsplit interval,
    // infer internal boundaries from their symbolic length ratios (e.g. 2a:a).
    addDimensionInferredNodes(draft, ocr, beamLength, nodeMergeTolerance);

    // 6. Rebuild the topology so both load- and dimension-inferred nodes split
    // the original member. Dimension labels are then associated one-to-one
    // with the resulting sub-members by geometric proximity.
    if (structure.beamFound) {
        std::sort(draft.nodes.begin(), draft.nodes.end(),
            [&](const ModelDraftNode &a, const ModelDraftNode &b) {
                const double ta = beamParameter(a.point, draft.beamStart, draft.beamEnd);
                const double tb = beamParameter(b.point, draft.beamStart, draft.beamEnd);
                if (std::abs(ta - tb) > 1e-8) return ta < tb;
                return a.point.y < b.point.y;
            });
    }
    createMembersFromSourceTopology(structure, draft, beamLength);
    associateNodeLabels(draft, ocr, beamLength);
    associateDimensions(draft, ocr, beamLength);
    inferMissingDimensionsFromEqualPixelSegments(draft);

    // 6. Link supports after the node list has been completed and sorted.
    attachSupports(structure, draft, nodeLinkTolerance);

    // 7. Rebuild load associations geometrically:
    //    distributed loads use interval overlap; point forces/couples use nodes.
    attachLoads(loads, ocr, draft, nodeMergeTolerance, beamLength);

    if (!draft.beamFound) {
        draft.warnings.push_back("未能可靠找到主梁候选；节点、杆件和支座拓扑可能不完整。");
    }
    if (draft.supports.empty()) {
        draft.warnings.push_back("没有检测到支座候选；请人工添加或确认支座。");
    }
    if (draft.loads.empty()) {
        draft.warnings.push_back("没有检测到荷载候选；请人工添加或确认荷载。");
    }
    if (!ocr.engineAvailable || !ocr.initialized) {
        draft.warnings.push_back("本次 OCR 未成功初始化；模型草案没有可用的文字标签和符号表达式。");
    }

    const auto membersWithoutDimensions = std::count_if(
        draft.members.begin(), draft.members.end(),
        [](const ModelDraftMember &member) { return member.symbolicLength.empty(); });
    if (membersWithoutDimensions > 0) {
        draft.warnings.push_back("部分杆件没有关联到尺寸文字；杆长暂时未知，不能按像素长度代替实际长度。");
    }
    const auto inferredDimensions = std::count_if(
        draft.members.begin(), draft.members.end(),
        [](const ModelDraftMember &member) {
            return member.dimensionSource == "equal_pixel_length_inference_candidate";
        });
    if (inferredDimensions > 0) {
        draft.warnings.push_back("部分杆件尺寸由相邻已识别尺寸和像素长度相似性推断；这不是 OCR 识别结果，必须人工确认。");
    }

    const auto loadsWithoutExpressions = std::count_if(
        draft.loads.begin(), draft.loads.end(),
        [](const ModelDraftLoad &load) { return load.normalizedExpression.empty(); });
    if (loadsWithoutExpressions > 0) {
        draft.warnings.push_back("部分荷载没有关联到可解析的 OCR 表达式；荷载大小仍未知。");
    }

    const auto loadsWithoutAssociation = std::count_if(
        draft.loads.begin(), draft.loads.end(),
        [](const ModelDraftLoad &load) {
            return load.applicationNodeIndex < 0 && load.memberIndices.empty();
        });
    if (loadsWithoutAssociation > 0) {
        draft.warnings.push_back("部分荷载候选未能关联到节点或杆件；请检查其作用位置和范围。");
    }

    const auto unlinkedSupports = std::count_if(
        draft.supports.begin(), draft.supports.end(),
        [](const ModelDraftSupport &support) { return support.nodeIndex < 0; });
    if (unlinkedSupports > 0) {
        draft.warnings.push_back("部分支座候选未能关联到结构节点；请检查其位置。");
    }

    const auto generatedLoadNodes = std::count_if(
        draft.nodes.begin(), draft.nodes.end(),
        [](const ModelDraftNode &node) {
            return node.origin == "load_application_candidate";
        });
    if (generatedLoadNodes > 0) {
        draft.warnings.push_back("已根据集中力/力偶作用位置补充内部节点并重新分割杆件；这些新增节点仍需人工核对。");
    }

    draft.warnings.push_back(
        "所有节点、杆件、支座、荷载和文字关系均为自动识别候选，必须人工核对后才能用于力学计算。");
    draft.warnings.push_back(
        "当前坐标采用原图像素坐标（x 向右、y 向下）；符号尺寸仅保留 a、2a、3a 等表达式，尚未换算为实际长度单位。");

    return draft;
}
