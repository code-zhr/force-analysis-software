#include "model.h"
#include "infrastructure/result_json.h"
#include "json_test_support.h"
#include <QCoreApplication>

namespace {
cv::Point2f point(const QJsonObject &o, const char *x, const char *y)
{
    CHECK(o.value(x).isDouble() && o.value(y).isDouble());
    return {static_cast<float>(o.value(x).toDouble()), static_cast<float>(o.value(y).toDouble())};
}
int index(const QJsonArray &array, const QJsonValue &id)
{
    if (id.isNull() || id.isUndefined()) return -1;
    for (qsizetype i = 0; i < array.size(); ++i) if (array[i].toObject().value("id") == id) return static_cast<int>(i);
    throw std::runtime_error("Unknown source candidate reference");
}
SupportType supportType(const QString &s)
{
    if (s == "pinned_support_candidate") return SupportType::Pinned;
    if (s == "roller_support_candidate") return SupportType::Roller;
    if (s == "fixed_end_candidate") return SupportType::Fixed;
    return SupportType::Unknown;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        CHECK(argc == 2);
        const auto root = readJsonObject(QString::fromLocal8Bit(argv[1]));
        validateDraftJson(root);
        const auto j = root.value("structure_analysis").toObject();
        const auto nodes = j.value("node_candidates").toArray();
        const auto members = j.value("member_candidates").toArray();
        const auto supports = j.value("support_position_candidates").toArray();
        const auto loads = j.value("load_candidates").toArray();
        StructureAnalysis s;
        s.beamFound = j.value("beam_found").toBool();
        const auto b = j.value("main_beam_candidate").toObject();
        s.beamStart = point(b, "x1", "y1"); s.beamEnd = point(b, "x2", "y2");
        for (const auto &v : nodes) {
            const auto o = v.toObject();
            s.nodes.push_back({point(o, "x", "y"), o.value("is_beam_endpoint").toBool(), o.value("is_support_candidate").toBool()});
        }
        for (const auto &v : members) {
            const auto o = v.toObject();
            s.members.push_back({index(nodes, o.value("start_node")), index(nodes, o.value("end_node"))});
        }
        for (const auto &v : supports) {
            const auto o = v.toObject();
            SupportCandidate c;
            c.point = point(o, "x", "y");
            c.type = supportType(o.value("type").toString());
            c.confidence = o.value("confidence").toDouble();
            s.supportCandidates.push_back(c);
        }
        LoadAnalysis l;
        for (const auto &v : loads) {
            const auto o = v.toObject();
            LoadCandidate c;
            const auto kind = o.value("kind").toString();
            CHECK(kind == "distributed_load_candidate" || kind == "vertical_point_force_candidate" || kind == "couple_candidate");
            c.kind = kind == "distributed_load_candidate" ? LoadKind::Distributed :
                (kind == "couple_candidate" ? LoadKind::Couple : LoadKind::PointForce);
            const auto direction = o.value("direction").toString();
            c.direction = direction == "down" ? LoadDirection::Down :
                (direction == "up" ? LoadDirection::Up : (direction == "left" ? LoadDirection::Left :
                (direction == "right" ? LoadDirection::Right : LoadDirection::Unknown)));
            const auto sense = o.value("moment_sense").toString();
            c.momentSense = sense == "clockwise_candidate" ? MomentSense::Clockwise :
                (sense == "counterclockwise_candidate" ? MomentSense::CounterClockwise : MomentSense::Unknown);
            c.startPoint = point(o, "x1", "y1"); c.endPoint = point(o, "x2", "y2");
            c.applicationPoint = point(o, "application_x", "application_y");
            c.confidence = o.value("confidence").toDouble();
            l.candidates.push_back(c);
        }
        const auto oj = root.value("ocr_analysis").toObject();
        OcrAnalysis o;
        o.engineAvailable = oj.value("engine_available").toBool();
        o.initialized = oj.value("initialized").toBool();
        for (const auto &v : oj.value("text_candidates").toArray()) {
            const auto t = v.toObject();
            OcrTextCandidate c;
            c.rawText = t.value("raw_text").toString().toStdString();
            c.normalizedText = t.value("normalized_text").toString().toStdString();
            c.displayText = t.value("display_text").toString().toStdString();
            c.confidence = t.value("confidence").toDouble();
            c.boundingBox = {t.value("x").toInt(), t.value("y").toInt(), t.value("width").toInt(), t.value("height").toInt()};
            const auto category = t.value("category").toString();
            c.category = category == "dimension_candidate" ? OcrCategory::Dimension :
                (category == "node_label_candidate" ? OcrCategory::NodeLabel : OcrCategory::LoadSymbol);
            const auto association = t.value("association_type").toString();
            if (association == "nearest_load_candidate") { c.associationType = OcrAssociationType::Load; c.associatedIndex = index(loads, t.value("associated_id")); }
            else if (association == "nearest_node_candidate") { c.associationType = OcrAssociationType::Node; c.associatedIndex = index(nodes, t.value("associated_id")); }
            else if (association == "nearest_member_candidate") { c.associationType = OcrAssociationType::Member; c.associatedIndex = index(members, t.value("associated_id")); }
            c.associationDistance = t.value("association_distance_px").toDouble(-1);
            o.candidates.push_back(c);
        }
        const auto draft = buildStructuralModelDraft(s, l, o);
        DetectionResult detection;
        const auto rebuilt = makeLegacyResultJson({QString(), {}, detection, nullptr, nullptr, nullptr, &draft});
        CHECK(sameJson(root.value("model_draft"), rebuilt.value("model_draft"), "/model_draft"));
        std::cout << "PASS: frozen candidates rebuild the complete historical model_draft\n";
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
