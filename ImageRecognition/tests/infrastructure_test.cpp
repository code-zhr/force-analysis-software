#include "application/recognition_workflow.h"
#include "infrastructure/result_json.h"
#include "json_test_support.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QTemporaryDir>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        CHECK(argc == 2);
        const QString root = QString::fromLocal8Bit(argv[1]);
        const auto manifest = readJsonObject(root + "/tests/baseline_sha256.json");
        for (auto i = manifest.begin(); i != manifest.end(); ++i) {
            QFile f(root + '/' + i.key());
            CHECK(f.open(QIODevice::ReadOnly));
            CHECK(QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex()) == i.value());
        }
        std::cout << "PASS: immutable sample and historical output hashes\n";
        bool rejectedEmpty = false;
        try { RecognitionWorkflow{}.run({}); } catch (const std::invalid_argument &) { rejectedEmpty = true; }
        CHECK(rejectedEmpty);
        QTemporaryDir temp;
        CHECK(temp.isValid());
        // An invalid model in the first search directory exercises initialization
        // failure even on Windows machines with a valid MSYS2 fallback installed.
        QFile invalidModel(temp.path() + "/eng.traineddata");
        CHECK(invalidModel.open(QIODevice::WriteOnly));
        CHECK(invalidModel.write("invalid model") == 13);
        invalidModel.close();
        const bool hadPrefix = qEnvironmentVariableIsSet("TESSDATA_PREFIX");
        const auto previous = qgetenv("TESSDATA_PREFIX");
        qputenv("TESSDATA_PREFIX", temp.path().toUtf8());
        const cv::Mat blank(100, 200, CV_8UC3, cv::Scalar(255, 255, 255));
        const auto result = RecognitionWorkflow{}.run(blank);
        if (hadPrefix) qputenv("TESSDATA_PREFIX", previous); else qunsetenv("TESSDATA_PREFIX");
        CHECK(!result.structure.beamFound && !result.draft.beamFound);
        CHECK(!result.ocr.initialized && !result.ocr.message.empty());
        CHECK(result.draft.nodes.empty() && result.draft.loads.empty());
        DetectionResult detection;
        ResultExportView view{"\xe4\xb8\xad\xe6\x96\x87.jpg", {200, 100}, detection};
        auto j = makeLegacyResultJson(view);
        CHECK(j.value("version") == "0.1.0" && !j.contains("model_draft"));
        view.structure = &result.structure;
        CHECK(makeLegacyResultJson(view).value("version") == "0.4.0");
        view.loads = &result.loads;
        CHECK(makeLegacyResultJson(view).value("version") == "0.6.0");
        OcrAnalysis o;
        view.ocr = &o;
        CHECK(makeLegacyResultJson(view).value("version") == "0.7.5.3");
        view.ocr = nullptr;
        view.draft = &result.draft;
        j = makeLegacyResultJson(view);
        CHECK(j.value("version") == "0.8.3");
        CHECK(j.value("model_draft").toObject().value("physical_units_known") == false);
        CHECK(!j.contains("ocr_analysis"));
        const QString output = temp.path() + QString::fromUtf8("/\xe7\xbb\x93\xe6\x9e\x9c.json");
        QString error;
        CHECK(writeLegacyResultJson(output, view, &error));
        CHECK(sameJson(j, readJsonObject(output)));
        CHECK(!writeLegacyResultJson(temp.path() + "/missing/result.json", view, &error));
        CHECK(!error.isEmpty());
        std::cout << "PASS: empty input, blank image, invalid OCR data, partial exports, Unicode JSON and write failure\n";
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
