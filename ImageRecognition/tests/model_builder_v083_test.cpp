#include "model.h"
#include "test_support.h"
#include <iostream>

static OcrTextCandidate textCandidate(std::string text, OcrCategory category,
                                      int x, int y, int w, int h, double confidence) {
    OcrTextCandidate c;
    c.rawText = text;
    c.normalizedText = text;
    c.displayText = text;
    c.category = category;
    c.boundingBox = cv::Rect{x, y, w, h};
    c.confidence = confidence;
    return c;
}

static void testMissingMiddleDimension() {
    StructureAnalysis s;
    s.beamFound = true;
    s.beamStart = {70, 71}; s.beamEnd = {242, 71};
    s.nodes = {{{71,71},true,true}, {{179,71},false,true}, {{242,71},true,false}};
    s.members = {{0,1},{1,2}};
    s.supportCandidates = {{{71,71},SupportType::Pinned,.78}, {{179,71},SupportType::Roller,.84}};

    LoadAnalysis loads;
    LoadCandidate force; force.kind = LoadKind::PointForce; force.applicationPoint = {127.5f,71};
    LoadCandidate couple; couple.kind = LoadKind::Couple; couple.applicationPoint = {127,71};
    LoadCandidate distributed; distributed.kind = LoadKind::Distributed;
    distributed.startPoint = {183.5f,51.5f}; distributed.endPoint = {239.5f,51.5f};
    loads.candidates = {distributed, force, couple};

    OcrAnalysis ocr; ocr.engineAvailable = true; ocr.initialized = true;
    ocr.candidates = {
        textCandidate("a", OcrCategory::Dimension, 96,94,7,6,94),
        textCandidate("a", OcrCategory::Dimension, 209,94,7,6,92)
    };

    const auto draft = buildStructuralModelDraft(s, loads, ocr);
    CHECK(draft.members.size() == 3);
    CHECK(draft.members[0].symbolicLength == "a");
    CHECK(draft.members[1].symbolicLength == "a");
    CHECK(draft.members[2].symbolicLength == "a");
    CHECK(draft.members[0].dimensionSource == "ocr");
    CHECK(draft.members[1].dimensionSource == "equal_pixel_length_inference_candidate");
    CHECK(draft.members[2].dimensionSource == "ocr");
    CHECK(draft.members[1].dimensionCandidateIndex == -1);
    std::cout << "PASS: missing middle a inferred only as a geometry candidate\n";
}

static void testLowercaseNodeLabel() {
    StructureAnalysis s;
    s.beamFound = true;
    s.beamStart = {45,64}; s.beamEnd = {215,64};
    s.nodes = {{{45,64},true,true}, {{158.3f,64},false,false}, {{215,64},true,false}};
    s.members = {{0,1},{1,2}};
    LoadAnalysis loads;
    LoadCandidate couple; couple.kind = LoadKind::Couple; couple.applicationPoint = {212,64};
    loads.candidates = {couple};
    OcrAnalysis ocr; ocr.engineAvailable = true; ocr.initialized = true;
    ocr.candidates = {textCandidate("c", OcrCategory::NodeLabel, 153,69,7,9,74)};
    const auto draft = buildStructuralModelDraft(s, loads, ocr);
    bool foundC = false;
    for (const auto &node : draft.nodes) if (node.label == "C") foundC = true;
    CHECK(foundC);
    std::cout << "PASS: lowercase OCR node label c normalized to C\n";
}

static void testTwoToOneDimensionSplit() {
    StructureAnalysis s;
    s.beamFound = true;
    s.beamStart = {45,64}; s.beamEnd = {215,64};
    s.nodes = {{{45,64},true,true}, {{215,64},true,false}};
    s.members = {{0,1}};
    s.supportCandidates = {{{45,64},SupportType::Fixed,.90}};

    LoadAnalysis loads;
    LoadCandidate couple; couple.kind = LoadKind::Couple; couple.applicationPoint = {212,64};
    loads.candidates = {couple};

    OcrAnalysis ocr; ocr.engineAvailable = true; ocr.initialized = true;
    ocr.candidates = {
        textCandidate("2a", OcrCategory::Dimension, 94,85,14,8,96),
        textCandidate("a", OcrCategory::Dimension, 181,87,7,6,96),
        textCandidate("c", OcrCategory::NodeLabel, 153,69,7,9,75)
    };

    const auto draft = buildStructuralModelDraft(s, loads, ocr);
    CHECK(draft.nodes.size() == 3);
    CHECK(draft.members.size() == 2);
    CHECK(draft.members[0].symbolicLength == "2*a");
    CHECK(draft.members[1].symbolicLength == "a");
    CHECK(draft.nodes[1].label == "C");
    std::cout << "PASS: 2a:a split preserved and internal C label normalized\n";
}

int main() {
    try {
    testMissingMiddleDimension();
    testLowercaseNodeLabel();
    testTwoToOneDimensionSplit();
    } catch (const std::exception &error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
