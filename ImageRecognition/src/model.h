#pragma once

#include "vision.h"

#include <string>
#include <vector>

// A reviewable model draft assembled from geometry, load and OCR candidates.
// It is not a verified or calculation-ready engineering model.
struct ModelDraftNode {
    int sourceNodeIndex = -1; // -1: inferred from an interior load application point.
    cv::Point2f point;
    std::string label;
    std::string origin = "geometry_candidate";
    bool isBeamEndpoint = false;
    int supportIndex = -1;
};

struct ModelDraftMember {
    int sourceMemberIndex = -1; // Split pieces may share one original member ID.
    int segmentIndex = 0;       // 0-based sub-segment index within the source member.
    int startNodeIndex = -1;
    int endNodeIndex = -1;
    double lengthPixels = 0.0;
    std::string dimensionText;
    std::string symbolicLength;
    int dimensionCandidateIndex = -1;
    // "ocr" or a clearly marked geometry-only inference candidate.
    std::string dimensionSource = "unknown";
    double dimensionConfidence = 0.0;
};

struct ModelDraftSupport {
    int sourceSupportIndex = -1;
    int nodeIndex = -1;
    SupportType type = SupportType::Unknown;
    double confidence = 0.0;
};

struct ModelDraftLoad {
    int sourceLoadIndex = -1;
    LoadKind kind = LoadKind::Distributed;
    LoadDirection direction = LoadDirection::Unknown;
    MomentSense momentSense = MomentSense::Unknown;
    cv::Point2f startPoint;
    cv::Point2f endPoint;
    cv::Point2f applicationPoint;
    int applicationNodeIndex = -1;
    std::string associationMode;
    std::vector<int> memberIndices;
    std::vector<int> textCandidateIndices;
    std::string symbolText;
    std::string normalizedExpression;
    double confidence = 0.0;
};

struct StructuralModelDraft {
    bool generated = false;
    bool beamFound = false;
    cv::Point2f beamStart;
    cv::Point2f beamEnd;
    std::vector<ModelDraftNode> nodes;
    std::vector<ModelDraftMember> members;
    std::vector<ModelDraftSupport> supports;
    std::vector<ModelDraftLoad> loads;
    std::vector<std::string> warnings;
};

StructuralModelDraft buildStructuralModelDraft(const StructureAnalysis &structure,
                                                const LoadAnalysis &loads,
                                                const OcrAnalysis &ocr);

std::string symbolicDimensionExpression(const std::string &text);
std::string structuralLoadExpression(const std::string &text);

// Draw the rebuilt draft topology over the current preview for visual review.
cv::Mat annotateModelDraftOverlay(const cv::Mat &base,
                                  const StructuralModelDraft &draft);
