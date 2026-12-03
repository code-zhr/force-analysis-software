#include "model.h"
#include "test_support.h"

#include <cmath>
#include <functional>
#include <iostream>
#include <numeric>
#include <utility>

namespace {
StructureAnalysis beam(const std::vector<float> &positions)
{
    StructureAnalysis s;
    s.beamFound = true;
    s.beamStart = {positions.front(), 50};
    s.beamEnd = {positions.back(), 50};
    for (std::size_t i = 0; i < positions.size(); ++i) {
        s.nodes.push_back({{positions[i], 50}, i == 0 || i + 1 == positions.size(), false});
        if (i) s.members.push_back({static_cast<int>(i - 1), static_cast<int>(i)});
    }
    return s;
}

OcrTextCandidate text(const std::string &value, OcrCategory category, int x, int y = 75)
{
    OcrTextCandidate c;
    c.rawText = c.normalizedText = c.displayText = value;
    c.category = category;
    c.boundingBox = {x - 3, y, 6, 8};
    c.confidence = 90;
    return c;
}

void validTopology(const StructuralModelDraft &d, double expectedLength)
{
    double sum = 0;
    for (const auto &m : d.members) {
        CHECK(m.startNodeIndex >= 0 && m.endNodeIndex >= 0);
        CHECK(m.startNodeIndex < static_cast<int>(d.nodes.size()));
        CHECK(m.endNodeIndex < static_cast<int>(d.nodes.size()));
        CHECK(m.startNodeIndex < m.endNodeIndex);
        CHECK(m.lengthPixels > 0 && std::isfinite(m.lengthPixels));
        sum += m.lengthPixels;
    }
    CHECK(std::abs(sum - expectedLength) < 1e-4);
    for (const auto &l : d.loads) {
        CHECK(l.applicationNodeIndex < static_cast<int>(d.nodes.size()));
        for (const int i : l.memberIndices) CHECK(i >= 0 && i < static_cast<int>(d.members.size()));
    }
}

void expressions()
{
    const std::vector<std::pair<std::string, std::string>> dimensions = {
        {"a", "a"}, {"1a", "a"}, {"2a", "2*a"}, {" 3 A ", "3*a"},
        {"12a", "12*a"}, {"", ""}, {"a2", ""}, {"2b", ""}, {"2*a", ""},
        {"1.5a", ""}, {"-a", ""}
    };
    for (const auto &item : dimensions) CHECK(symbolicDimensionExpression(item.first) == item.second);
    const std::vector<std::pair<std::string, std::string>> loads = {
        {"q", "q"}, {"qa", "q*a"}, {"qa2", "q*a^2"},
        {" F = q a ", "F=q*a"}, {"Mc=qa2", "M_c=q*a^2"},
        {"m_c=qa2", "M_c=q*a^2"}, {"M=qa2", "M=q*a^2"},
        {"f", "F"}, {"m", "M"}, {"", ""}, {"qa3", ""}, {"P=qa", ""},
        {"2q", ""}, {"qa^2", ""}, {"qa\xc2\xb2", ""}
    };
    // These parsers accept canonical OCR tokens, not arbitrary mathematical input.
    for (const auto &item : loads) CHECK(structuralLoadExpression(item.first) == item.second);
}

void noOcrDoesNotInventParameters()
{
    auto s = beam({0, 100});
    LoadCandidate c;
    c.kind = LoadKind::Couple;
    c.applicationPoint = {50, 50};
    LoadAnalysis loads;
    loads.candidates = {c};
    const auto d = buildStructuralModelDraft(s, loads, {});
    CHECK(d.loads.size() == 1);
    CHECK(d.loads[0].normalizedExpression.empty());
    CHECK(d.loads[0].symbolText.empty());
    for (const auto &m : d.members) CHECK(m.symbolicLength.empty());
    CHECK(!d.warnings.empty());
    validTopology(d, 100);
}

void colocatedLoadsShareContinuousNode()
{
    auto s = beam({0, 200});
    LoadAnalysis l;
    LoadCandidate force;
    force.kind = LoadKind::PointForce;
    force.applicationPoint = {80, 50};
    LoadCandidate couple = force;
    couple.kind = LoadKind::Couple;
    couple.applicationPoint.x = 81;
    l.candidates = {force, couple};
    const auto d = buildStructuralModelDraft(s, l, {});
    CHECK(d.nodes.size() == 3 && d.members.size() == 2);
    CHECK(d.loads[0].applicationNodeIndex == d.loads[1].applicationNodeIndex);
    CHECK(d.loads[0].memberIndices == std::vector<int>({0, 1}));
    CHECK(d.loads[1].memberIndices == std::vector<int>({0, 1}));
    // Splitting a continuous beam does not create an internal hinge.
    validTopology(d, 200);
    CHECK(s.nodes.size() == 2 && s.members.size() == 1);
}

void distributedLoadRequiresPositiveOverlap()
{
    auto s = beam({0, 100, 200});
    LoadAnalysis l;
    LoadCandidate c;
    c.kind = LoadKind::Distributed;
    c.startPoint = {0, 30};
    c.endPoint = {100, 30};
    l.candidates = {c};
    auto d = buildStructuralModelDraft(s, l, {});
    CHECK(d.loads[0].memberIndices == std::vector<int>({0}));
    std::swap(l.candidates[0].startPoint, l.candidates[0].endPoint);
    d = buildStructuralModelDraft(s, l, {});
    CHECK(d.loads[0].memberIndices == std::vector<int>({0}));
    l.candidates[0].startPoint = l.candidates[0].endPoint = {100, 30};
    d = buildStructuralModelDraft(s, l, {});
    CHECK(d.loads[0].memberIndices.empty());
    validTopology(d, 200);
}

void missingDimensionRequiresMatchingNeighbors()
{
    auto s = beam({0, 60, 120, 180});
    OcrAnalysis o;
    o.candidates = {text("a", OcrCategory::Dimension, 30), text("2a", OcrCategory::Dimension, 150)};
    auto d = buildStructuralModelDraft(s, {}, o);
    CHECK(d.members[1].symbolicLength.empty());
    o.candidates.pop_back();
    d = buildStructuralModelDraft(s, {}, o);
    CHECK(d.members[1].symbolicLength.empty());
    o.candidates.push_back(text("a", OcrCategory::Dimension, 150));
    d = buildStructuralModelDraft(s, {}, o);
    CHECK(d.members[1].symbolicLength == "a");
    CHECK(d.members[1].dimensionCandidateIndex == -1);
    CHECK(d.members[1].dimensionSource == "equal_pixel_length_inference_candidate");
    CHECK(d.members[1].dimensionConfidence == 0.45);
}

void unequalPixelsDoNotInferEqualDimensions()
{
    auto s = beam({0, 60, 160, 220});
    OcrAnalysis o;
    o.candidates = {text("a", OcrCategory::Dimension, 30), text("a", OcrCategory::Dimension, 190)};
    const auto d = buildStructuralModelDraft(s, {}, o);
    CHECK(d.members[1].symbolicLength.empty());
    validTopology(d, 220);
}

void distantSupportsRemainUnlinked()
{
    auto s = beam({0, 100});
    s.supportCandidates = {{{0, 50}, SupportType::Pinned, 0.8}, {{900, 50}, SupportType::Roller, 0.8}};
    const auto d = buildStructuralModelDraft(s, {}, {});
    CHECK(d.supports.size() == 2);
    CHECK(d.supports[0].nodeIndex == 0);
    CHECK(d.supports[1].nodeIndex == -1);
}

void completeFormulaWinsOverFragment()
{
    auto s = beam({0, 100});
    LoadAnalysis l;
    LoadCandidate c;
    c.kind = LoadKind::Couple;
    c.applicationPoint = {50, 50};
    l.candidates = {c};
    OcrAnalysis o;
    auto fragment = text("M", OcrCategory::LoadSymbol, 50, 10);
    fragment.associationType = OcrAssociationType::Load;
    fragment.associatedIndex = 0;
    fragment.confidence = 99;
    auto full = fragment;
    full.normalizedText = "Mc=qa2";
    full.displayText = "Mc=qa\xc2\xb2";
    full.confidence = 40;
    o.candidates = {fragment, full};
    const auto d = buildStructuralModelDraft(s, l, o);
    CHECK(d.loads[0].normalizedExpression == "M_c=q*a^2");
    CHECK(d.loads[0].textCandidateIndices == std::vector<int>({0, 1}));
}

void emptyInputAndInvalidSourceTopology()
{
    auto d = buildStructuralModelDraft({}, {}, {});
    CHECK(d.generated && !d.beamFound);
    CHECK(d.nodes.empty() && d.members.empty());
    CHECK(!d.warnings.empty());
    auto s = beam({0, 100});
    s.members = {{-1, 999}};
    d = buildStructuralModelDraft(s, {}, {});
    validTopology(d, 100);
    CHECK(d.members[0].sourceMemberIndex == -1);
}
}

int main(int argc, char **argv)
{
    try {
        if (argc == 2 && std::string(argv[1]) == "--intentional-failure") CHECK(false);
        const std::vector<std::pair<const char *, std::function<void()>>> cases = {
            {"canonical expressions and unsupported input", expressions},
            {"unknown OCR parameters stay unknown", noOcrDoesNotInventParameters},
            {"colocated loads and length conservation", colocatedLoadsShareContinuousNode},
            {"positive overlap and reversed interval", distributedLoadRequiresPositiveOverlap},
            {"matching-neighbor inference and provenance", missingDimensionRequiresMatchingNeighbors},
            {"unequal pixel segments", unequalPixelsDoNotInferEqualDimensions},
            {"unlinked support", distantSupportsRemainUnlinked},
            {"formula specificity", completeFormulaWinsOverFragment},
            {"empty data and invalid source indices", emptyInputAndInvalidSourceTopology}
        };
        for (const auto &item : cases) {
            item.second();
            std::cout << "PASS: " << item.first << '\n';
        }
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
