#pragma once
#include "test_support.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <cmath>
#include <iostream>

inline QJsonObject readJsonObject(const QString &path)
{
    QFile f(path);
    CHECK(f.open(QIODevice::ReadOnly));
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &error);
    CHECK(error.error == QJsonParseError::NoError && doc.isObject());
    return doc.object();
}

inline bool sameJson(const QJsonValue &expected, const QJsonValue &actual,
                     const QString &path = QString(), double tolerance = 1e-4)
{
    if (expected.type() != actual.type()) {
        std::cerr << "JSON type mismatch at " << path.toStdString() << '\n';
        return false;
    }
    if (expected.isObject()) {
        const auto e = expected.toObject(), a = actual.toObject();
        if (e.keys() != a.keys()) {
            std::cerr << "JSON fields differ at " << path.toStdString() << '\n';
            return false;
        }
        for (auto it = e.begin(); it != e.end(); ++it)
            if (!sameJson(it.value(), a.value(it.key()), path + '/' + it.key(), tolerance)) return false;
        return true;
    }
    if (expected.isArray()) {
        const auto e = expected.toArray(), a = actual.toArray();
        if (e.size() != a.size()) {
            std::cerr << "JSON array size differs at " << path.toStdString() << '\n';
            return false;
        }
        for (qsizetype i = 0; i < e.size(); ++i)
            if (!sameJson(e[i], a[i], path + '/' + QString::number(i), tolerance)) return false;
        return true;
    }
    const bool equal = expected.isDouble()
        ? std::isfinite(expected.toDouble()) && std::isfinite(actual.toDouble()) &&
          std::abs(expected.toDouble() - actual.toDouble()) <= tolerance
        : expected == actual;
    if (!equal) std::cerr << "JSON value differs at " << path.toStdString() << '\n';
    return equal;
}

inline QSet<QString> ids(const QJsonArray &array)
{
    QSet<QString> result;
    for (const auto &v : array) {
        const QString id = v.toObject().value("id").toString();
        CHECK(!id.isEmpty() && !result.contains(id));
        result.insert(id);
    }
    return result;
}

inline void validateDraftJson(const QJsonObject &root)
{
    CHECK(root.value("format") == "rodstudio-image-detection");
    const auto d = root.value("model_draft").toObject();
    CHECK(d.value("status") == "candidate_model_requires_human_review");
    CHECK(d.value("physical_units_known").isBool() && !d.value("physical_units_known").toBool());
    const auto nodes = d.value("nodes").toArray(), members = d.value("members").toArray();
    const auto supportArray = d.value("supports").toArray(), loadArray = d.value("loads").toArray();
    const auto nodeIds = ids(nodes), memberIds = ids(members), supportIds = ids(supportArray);
    ids(loadArray);
    const auto structure = root.value("structure_analysis").toObject();
    const auto sourceNodes = ids(structure.value("node_candidates").toArray());
    const auto sourceMembers = ids(structure.value("member_candidates").toArray());
    const auto sourceSupports = ids(structure.value("support_position_candidates").toArray());
    const auto sourceLoads = ids(structure.value("load_candidates").toArray());
    const auto texts = ids(root.value("ocr_analysis").toObject().value("text_candidates").toArray());
    const auto reference = [](const QJsonObject &object, const char *key, const QSet<QString> &set, bool nullable) {
        const auto value = object.value(key);
        CHECK(!value.isUndefined());
        CHECK((nullable && value.isNull()) || (value.isString() && set.contains(value.toString())));
    };
    for (const auto &n : nodes) {
        const auto o = n.toObject();
        CHECK(o.value("needs_human_review").toBool());
        CHECK(o.value("x_px").isDouble() && o.value("y_px").isDouble());
        reference(o, "source_node_id", sourceNodes, true);
        reference(o, "support_id", supportIds, true);
    }
    double sum = 0;
    for (const auto &m : members) {
        const auto o = m.toObject();
        CHECK(o.value("needs_human_review").toBool() && o.value("physical_length").isNull());
        reference(o, "start_node_id", nodeIds, false);
        reference(o, "end_node_id", nodeIds, false);
        reference(o, "source_member_id", sourceMembers, true);
        reference(o, "dimension_text_id", texts, true);
        CHECK(o.value("start_node_id") != o.value("end_node_id"));
        CHECK(o.value("length_px").toDouble() > 0);
        sum += o.value("length_px").toDouble();
        if (o.value("dimension_source") == "equal_pixel_length_inference_candidate") {
            CHECK(o.value("dimension_text_id").isNull());
            CHECK(o.value("dimension_confidence").toDouble() == 0.45);
        }
    }
    if (!members.empty() && nodes.size() >= 2) {
        const auto first = nodes.first().toObject(), last = nodes.last().toObject();
        const double length = std::hypot(last.value("x_px").toDouble() - first.value("x_px").toDouble(),
                                         last.value("y_px").toDouble() - first.value("y_px").toDouble());
        CHECK(std::abs(sum - length) < 1e-3);
    }
    for (const auto &s : supportArray) {
        reference(s.toObject(), "node_id", nodeIds, true);
        reference(s.toObject(), "source_support_id", sourceSupports, false);
        CHECK(s.toObject().value("needs_human_review").toBool());
    }
    for (const auto &l : loadArray) {
        const auto o = l.toObject();
        reference(o, "application_node_id", nodeIds, true);
        reference(o, "source_load_id", sourceLoads, false);
        CHECK(o.value("needs_human_review").toBool());
        for (const auto &v : o.value("member_ids").toArray()) CHECK(memberIds.contains(v.toString()));
        for (const auto &v : o.value("text_candidate_ids").toArray()) CHECK(texts.contains(v.toString()));
    }
}
