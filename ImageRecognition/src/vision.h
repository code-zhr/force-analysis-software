#pragma once

#include <opencv2/core.hpp>

#include <string>
#include <vector>

struct LineSegment {
    cv::Point2f start;
    cv::Point2f end;
    double length = 0.0;
    double angleDegrees = 0.0;
};

struct LineIntersection {
    cv::Point2f point;
    std::vector<int> lineIndices;
};

struct DetectionResult {
    cv::Mat gray;
    cv::Mat binary;
    cv::Mat edges;
    cv::Mat annotated;
    std::vector<LineSegment> lines;
    std::vector<LineIntersection> intersections;
    int rawSegmentCount = 0;
};

struct HorizontalCandidate {
    cv::Point2f start;
    cv::Point2f end;
    double score = 0.0;
    double supportCoverage = 0.0;
    int supportClusterCount = 0;
    bool fixedEndCue = false;
};

enum class SupportType {
    Unknown,
    Pinned,
    Roller,
    Fixed
};

struct SupportCandidate {
    cv::Point2f point;
    SupportType type = SupportType::Unknown;
    double confidence = 0.0;
    int horizontalLineClusterCount = 0;
    bool triangularCue = false;
    bool fixedBoundaryCue = false;
};

struct StructuralNode {
    cv::Point2f point;
    bool isBeamEndpoint = false;
    bool isSupportCandidate = false;
};

struct MemberCandidate {
    int startNodeIndex = -1;
    int endNodeIndex = -1;
};

struct StructureAnalysis {
    cv::Mat annotated;
    bool beamFound = false;
    cv::Point2f beamStart;
    cv::Point2f beamEnd;
    double beamScore = 0.0;
    double supportCoverage = 0.0;
    bool fixedEndCandidate = false;
    std::vector<HorizontalCandidate> horizontalCandidates;
    std::vector<SupportCandidate> supportCandidates;
    std::vector<StructuralNode> nodes;
    std::vector<MemberCandidate> members;
};

enum class LoadKind {
    Distributed,
    PointForce,
    Couple
};

enum class MomentSense {
    Unknown,
    Clockwise,
    CounterClockwise
};

enum class LoadDirection {
    Down,
    Up,
    Left,
    Right,
    Unknown
};

struct LoadCandidate {
    LoadKind kind = LoadKind::Distributed;
    LoadDirection direction = LoadDirection::Unknown;
    MomentSense momentSense = MomentSense::Unknown;
    cv::Point2f startPoint;
    cv::Point2f endPoint;
    cv::Point2f applicationPoint;
    std::vector<cv::Point2f> arrowCenters;
    std::vector<int> memberIndices;
    int arrowCount = 0;
    double confidence = 0.0;
    bool needsReview = true;
};

struct LoadAnalysis {
    cv::Mat annotated;
    bool beamFound = false;
    std::vector<LoadCandidate> candidates;
};

enum class OcrCategory {
    LoadSymbol,
    Dimension,
    NodeLabel
};

enum class OcrAssociationType {
    None,
    Node,
    Member,
    Load
};

struct OcrTextCandidate {
    std::string rawText;
    std::string normalizedText; // Canonical machine-friendly form, e.g. qa2.
    std::string displayText;    // Human-readable form, e.g. qa².
    cv::Rect boundingBox;
    double confidence = 0.0;
    OcrCategory category = OcrCategory::LoadSymbol;
    OcrAssociationType associationType = OcrAssociationType::None;
    int associatedIndex = -1;
    double associationDistance = -1.0;
    // Provenance fields are additive; legacy OCR paths retain their existing behavior.
    std::string sourceEngine;
    std::string fusionStatus;
    std::string paddleText;
    std::string qwenText;
    std::string tesseractText;
    std::string fusionReason;
    bool eligibleForDraft = true;
};

struct OcrAnalysis {
    cv::Mat annotated;
    bool engineAvailable = false;
    bool initialized = false;
    std::string message;
    std::vector<OcrTextCandidate> candidates;
};

// Produces a binary preview. Foreground drawing pixels are white.
cv::Mat makeBinaryPreview(const cv::Mat &image);

// V0.1: detects candidate line segments and their intersections.
DetectionResult detectStructureLines(const cv::Mat &image);

// V0.4: heuristically selects a main horizontal beam, estimates endpoints and
// support positions, classifies pin/roller/fixed-end support cues, and connects
// adjacent candidates along that single beam. Results require human review.
StructureAnalysis analyzeMainBeam(const cv::Mat &image);

// V0.6: detects geometry-based distributed-load, vertical point-force, and
// opposed-horizontal-arrow couple candidates on a near-horizontal main beam.
// All detections are candidates and must be checked by a person before analysis.
LoadAnalysis analyzeLoads(const cv::Mat &image, const StructureAnalysis &structure);

// V0.7: offline OCR for common structural labels, load symbols and dimensions.
// Results are text candidates with approximate geometry associations; they are
// not interpreted as verified engineering values.
OcrAnalysis analyzeStructuralText(const cv::Mat &image,
                                  const cv::Mat &baseAnnotated,
                                  const StructureAnalysis &structure,
                                  const LoadAnalysis &loads);
