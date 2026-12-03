#include "application/recognition_workflow.h"
#include "infrastructure/result_json.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>
#include <opencv2/imgcodecs.hpp>
#include <exception>
#include <vector>

namespace {
QString absolutePath(const QString &path)
{
    const QFileInfo info(path);
    return info.exists() ? info.canonicalFilePath() : QDir::cleanPath(info.absoluteFilePath());
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("recognition_cli"));
    QCoreApplication::setApplicationVersion(QStringLiteral(IR_BUILD_VERSION));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Offline structural-image candidates; exported JSON requires human review."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("image"), QStringLiteral("Input image path"));
    parser.addOption({{QStringLiteral("o"), QStringLiteral("output")}, QStringLiteral("Output legacy JSON path"), QStringLiteral("json")});
    parser.addOption({QStringLiteral("overlay"), QStringLiteral("Optional output PNG preview"), QStringLiteral("png")});
    parser.addOption({QStringLiteral("require-ocr"), QStringLiteral("Fail if the local OCR engine/model cannot initialize")});
    parser.addOption({QStringLiteral("ocr-json"), QStringLiteral("Use a V0.3 single-image OCR record with matching SHA-256"), QStringLiteral("json")});
    parser.addOption({QStringLiteral("fuse-ocr"), QStringLiteral("Fuse V0.3 PaddleOCR/Qwen candidates with local Tesseract candidates; requires --ocr-json")});
    parser.process(app);
    QTextStream out(stdout), err(stderr);
    if (parser.isSet(QStringLiteral("fuse-ocr")) && !parser.isSet(QStringLiteral("ocr-json"))) {
        err << "--fuse-ocr requires --ocr-json.\n";
        return 2;
    }
    if (parser.positionalArguments().size() != 1 || !parser.isSet(QStringLiteral("output")) ||
        parser.value(QStringLiteral("output")).isEmpty()) {
        err << "Usage: recognition_cli IMAGE --output RESULT.json [--overlay PREVIEW.png] [--require-ocr] [--ocr-json V03.json --fuse-ocr]\n";
        return 2;
    }
    const QString input = parser.positionalArguments().front();
    const QString output = parser.value(QStringLiteral("output"));
    const QString overlay = parser.value(QStringLiteral("overlay"));
    if(parser.isSet("ocr-json")){
        const auto source=absolutePath(parser.value("ocr-json"));
        if(source==absolutePath(output)||(!overlay.isEmpty()&&source==absolutePath(overlay))){err<<"OCR evidence and output paths must be distinct.\n";return 2;}
    }
    if (absolutePath(input) == absolutePath(output) ||
        (!overlay.isEmpty() && (absolutePath(input) == absolutePath(overlay) || absolutePath(output) == absolutePath(overlay)))) {
        err << "Input, JSON and overlay paths must be distinct.\n";
        return 2;
    }
    try {
        QFile file(input);
        if (!file.open(QIODevice::ReadOnly)) {
            err << "Cannot read input: " << file.errorString() << '\n';
            return 3;
        }
        const QByteArray bytes = file.readAll();
        const std::vector<uchar> buffer(bytes.begin(), bytes.end());
        if (buffer.empty()) { err << "Input is empty.\n"; return 3; }
        const cv::Mat image = cv::imdecode(buffer, cv::IMREAD_COLOR);
        if (image.empty()) { err << "Cannot decode input image.\n"; return 3; }
        QJsonObject external;
        if(parser.isSet("ocr-json")){
            QFile ocrFile(parser.value("ocr-json"));
            if(!ocrFile.open(QIODevice::ReadOnly)||ocrFile.size()>32*1024*1024)throw std::runtime_error("Cannot read V0.3 OCR JSON (max 32 MB)");
            QJsonParseError parseError;const auto doc=QJsonDocument::fromJson(ocrFile.readAll(),&parseError);
            if(parseError.error!=QJsonParseError::NoError||!doc.isObject())throw std::runtime_error("Invalid V0.3 OCR JSON");
            external=doc.object();
            const auto expected=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();
            if(external["source_sha256"].toString().toLatin1()!=expected)throw std::runtime_error("OCR belongs to a different image: SHA-256 mismatch");
            if(!parser.isSet(QStringLiteral("fuse-ocr")) && external.value("summary").toObject().value("recognition_error").toInt()>0)
                throw std::runtime_error("V0.3 OCR contains backend errors; rerun OCR or choose Tesseract mode");
        }
        const auto r = RecognitionWorkflow{}.run(image, external, parser.isSet(QStringLiteral("fuse-ocr")));
        if (parser.isSet(QStringLiteral("fuse-ocr")) && (!r.ocr.engineAvailable || !r.ocr.initialized)) {
            err << "Dual-engine fusion requires a working local Tesseract engine.\n";
            return 4;
        }
        if (parser.isSet(QStringLiteral("require-ocr")) && (!r.ocr.engineAvailable || !r.ocr.initialized)) {
            err << "OCR unavailable: " << QString::fromUtf8(r.ocr.message.c_str()) << '\n';
            return 4;
        }
        QString error;
        const ResultExportView view{input, image.size(), r.detection,
            !r.structure.annotated.empty() ? &r.structure : nullptr,
            !r.loads.annotated.empty() ? &r.loads : nullptr,
            r.ocr.engineAvailable && r.ocr.initialized ? &r.ocr : nullptr, &r.draft};
        if(!external.isEmpty()){
            auto combined=makeLegacyResultJson(view);combined["v03_ocr_evidence"]=external;
            auto ocr=combined["ocr_analysis"].toObject();
            ocr["engine"] = parser.isSet(QStringLiteral("fuse-ocr"))
                ? QStringLiteral("Tesseract + PaddleOCR + local Qwen3-VL (conservative fusion)")
                : QStringLiteral("PaddleOCR + local Qwen3-VL (V0.3 bridge)");
            combined["ocr_analysis"]=ocr;
            if (!r.fusionEvidence.isEmpty()) combined["dual_engine_fusion"] = r.fusionEvidence;
            QSaveFile file(output);const auto data=QJsonDocument(combined).toJson();
            if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())throw std::runtime_error("Cannot save combined OCR evidence");
        }else if(!writeLegacyResultJson(output,view,&error)){
            err << "Cannot write JSON: " << error << '\n';return 5;
        }
        if (!overlay.isEmpty()) {
            std::vector<uchar> encoded;
            QSaveFile png(overlay);
            if (!cv::imencode(".png", r.preview, encoded) || !png.open(QIODevice::WriteOnly) ||
                png.write(reinterpret_cast<const char *>(encoded.data()), static_cast<qint64>(encoded.size())) != static_cast<qint64>(encoded.size()) || !png.commit()) {
                err << "JSON saved; cannot write PNG: " << png.errorString() << '\n';
                return 5;
            }
        }
        out << "Draft saved: nodes=" << r.draft.nodes.size() << " members=" << r.draft.members.size()
            << " supports=" << r.draft.supports.size() << " loads=" << r.draft.loads.size()
            << " OCR=" << (r.ocr.initialized ? "ready" : "unavailable") << '\n';
        return 0;
    } catch (const std::exception &e) {
        err << "Recognition failed: " << e.what() << '\n';
        return 6;
    }
}
