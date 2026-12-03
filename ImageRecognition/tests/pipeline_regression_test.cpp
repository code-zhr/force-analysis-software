#include "application/recognition_workflow.h"
#include "infrastructure/result_json.h"
#include "json_test_support.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QSaveFile>
#include <opencv2/imgcodecs.hpp>
#include <functional>

namespace {
QJsonObject qualityProjection(const QJsonObject &root)
{
    const auto d = root.value("model_draft").toObject();
    QJsonArray nodes, members, supports, loads;
    for (const auto &v : d.value("nodes").toArray()) nodes.append(QJsonObject{{"label", v.toObject().value("label")}});
    for (const auto &v : d.value("members").toArray()) members.append(QJsonObject{{"symbolic_length", v.toObject().value("symbolic_length")}});
    for (const auto &v : d.value("supports").toArray()) {
        const auto o = v.toObject();
        supports.append(QJsonObject{{"type", o.value("type")}, {"node_id", o.value("node_id")}});
    }
    for (const auto &v : d.value("loads").toArray()) {
        const auto o = v.toObject();
        QJsonObject item;
        for (const auto *key : {"kind", "direction", "moment_sense", "application_node_id", "member_ids"}) item.insert(key, o.value(key));
        QString expression = o.value("normalized_expression").toString();
        const auto equal = expression.indexOf('=');
        if (equal >= 0) expression = expression.mid(equal + 1);
        item.insert("magnitude_expression", expression);
        loads.append(item);
    }
    return {{"nodes", nodes}, {"members", members}, {"supports", supports}, {"loads", loads}};
}

bool checkQuality(const QJsonValue &expected, const QJsonValue &actual, const QString &caseId,
                  const QJsonArray &issues, QJsonArray &known, QJsonArray &unexpected,
                  const QString &path = QString())
{
    if (expected == actual) return true;
    if (expected.isObject() && actual.isObject() && expected.toObject().keys() == actual.toObject().keys()) {
        bool okay = true;
        const auto object = expected.toObject();
        for (auto i = object.begin(); i != object.end(); ++i)
            okay = checkQuality(i.value(), actual.toObject().value(i.key()), caseId, issues, known, unexpected, path + '/' + i.key()) && okay;
        return okay;
    }
    if (expected.isArray() && actual.isArray() && expected.toArray().size() == actual.toArray().size()) {
        bool okay = true;
        for (qsizetype i = 0; i < expected.toArray().size(); ++i)
            okay = checkQuality(expected.toArray()[i], actual.toArray()[i], caseId, issues, known, unexpected, path + '/' + QString::number(i)) && okay;
        return okay;
    }
    QJsonObject mismatch{{"path", path}, {"expected", expected}, {"actual", actual}};
    for (const auto &v : issues) {
        const auto issue = v.toObject();
        if (issue.value("case_id") == caseId && issue.value("path") == path && issue.value("observed_values").toArray().contains(actual)) {
            mismatch.insert("issue_id", issue.value("id"));
            known.append(mismatch);
            std::cout << "KNOWN DEFECT " << issue.value("id").toString().toStdString() << " at " << path.toStdString() << '\n';
            return true;
        }
    }
    unexpected.append(mismatch);
    std::cerr << "NEW QUALITY MISMATCH at " << path.toStdString() << '\n';
    return false;
}

void writeObject(const QString &path, const QJsonObject &object)
{
    QSaveFile f(path);
    CHECK(f.open(QIODevice::WriteOnly));
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
    CHECK(f.write(bytes) == bytes.size());
    CHECK(f.commit());
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        if (argc == 2 && std::string(argv[1]) == "--self-test-quality-gate") {
            const QJsonValue expected = "correct", wrong = "wrong", different = "different";
            const QJsonArray issues{QJsonObject{{"id", "EXAMPLE"}, {"case_id", "case"},
                {"path", "/field"}, {"observed_values", QJsonArray{wrong}}}};
            QJsonArray known, unexpected;
            CHECK(checkQuality(expected, expected, "case", issues, known, unexpected, "/field"));
            CHECK(checkQuality(expected, wrong, "case", issues, known, unexpected, "/field"));
            CHECK(!checkQuality(expected, different, "case", issues, known, unexpected, "/field"));
            CHECK(!checkQuality(expected, wrong, "another_case", issues, known, unexpected, "/field"));
            CHECK(!checkQuality(expected, wrong, "case", issues, known, unexpected, "/another_field"));
            CHECK(known.size() == 1 && unexpected.size() == 3);
            std::cout << "PASS: known-issue exceptions require the exact case, field and observed value\n";
            return 0;
        }
        CHECK(argc == 6 || argc == 8);
        const QString imagePath = QString::fromLocal8Bit(argv[1]);
        const auto annotation = readJsonObject(QString::fromLocal8Bit(argv[2]));
        const auto issues = readJsonObject(QString::fromLocal8Bit(argv[3])).value("issues").toArray();
        const auto history = readJsonObject(QString::fromLocal8Bit(argv[4]));
        const QString output = QString::fromLocal8Bit(argv[5]);
        CHECK(QDir().mkpath(output));
        QFile f(imagePath);
        CHECK(f.open(QIODevice::ReadOnly));
        const auto bytes = f.readAll();
        CHECK(QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()) == annotation.value("image_sha256"));
        const auto image = cv::imdecode(std::vector<uchar>(bytes.begin(), bytes.end()), cv::IMREAD_COLOR);
        CHECK(!image.empty());
        const auto r = RecognitionWorkflow{}.run(image);
        if (!r.ocr.engineAvailable || !r.ocr.initialized) {
            writeObject(output + "/quality.json", {{"status", "skipped_ocr_unavailable"}, {"reason", QString::fromUtf8(r.ocr.message.c_str())}});
            std::cerr << "SKIP: " << r.ocr.message << '\n';
            return 77;
        }
        const ResultExportView view{imagePath, image.size(), r.detection, &r.structure, &r.loads, &r.ocr, &r.draft};
        const auto actual = makeLegacyResultJson(view);
        validateDraftJson(actual);
        CHECK(writeLegacyResultJson(output + "/result.json", view));
        CHECK(sameJson(actual, readJsonObject(output + "/result.json")));
        // Cross-platform geometry uses a pixel tolerance; OCR confidence is not an accuracy gate.
        const auto oldNodes = history.value("model_draft").toObject().value("nodes").toArray();
        const auto newNodes = actual.value("model_draft").toObject().value("nodes").toArray();
        CHECK(oldNodes.size() == newNodes.size());
        for (qsizetype i = 0; i < oldNodes.size(); ++i) {
            for (const auto *key : {"x_px", "y_px"})
                CHECK(std::abs(oldNodes[i].toObject().value(key).toDouble() - newNodes[i].toObject().value(key).toDouble()) <= 2.0);
        }
        const auto projection = qualityProjection(actual);
        QJsonArray known, unexpected;
        const bool qualityOkay = checkQuality(annotation.value("expected"), projection,
            annotation.value("case_id").toString(), issues, known, unexpected);
        writeObject(output + "/quality.json", {{"gate_passed", qualityOkay},
            {"annotation_status", annotation.value("annotation_status")}, {"known_defects", known},
            {"unexpected_mismatches", unexpected}, {"expected", annotation.value("expected")}, {"actual", projection}});
        CHECK(qualityOkay);
        if (argc == 8) {
            CHECK(std::string(argv[6]) == "--exact");
            CHECK(sameJson(readJsonObject(QString::fromLocal8Bit(argv[7])), actual, QString(), 0.0));
        }
        std::cout << "PASS: real image workflow, references, geometry, quality gates and JSON output; known defects=" << known.size() << '\n';
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
