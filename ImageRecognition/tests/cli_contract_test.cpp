#include "json_test_support.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    try {
        CHECK(argc == 3);
        const QString cli = QString::fromLocal8Bit(argv[1]);
        const QString source = QString::fromLocal8Bit(argv[2]);
        QTemporaryDir temp;
        CHECK(temp.isValid());
        const auto run = [&](const QStringList &args) {
            QProcess process;
            process.start(cli, args);
            CHECK(process.waitForStarted());
            CHECK(process.waitForFinished(30000));
            CHECK(process.exitStatus() == QProcess::NormalExit);
            return process.exitCode();
        };
        const QString input = temp.path() + QString::fromUtf8("/\xe4\xb8\xad\xe6\x96\x87.jpg");
        CHECK(QFile::copy(source, input));
        const QString output = temp.path() + "/result.json", overlay = temp.path() + "/preview.png";
        CHECK(run({input, "--output", output, "--overlay", overlay}) == 0);
        CHECK(QFile::exists(overlay));
        const auto root = readJsonObject(output);
        validateDraftJson(root);
        CHECK(root.value("source_image").toString() == QFileInfo(input).fileName());
        const int expectedOcrExit = root.contains("ocr_analysis") ? 0 : 4;
        CHECK(run({input, "--output", output, "--require-ocr"}) == expectedOcrExit);
        CHECK(run({input, "--output", output, "--fuse-ocr"}) == 2);
        if (expectedOcrExit == 0) {
            QFile imageFile(input); CHECK(imageFile.open(QIODevice::ReadOnly));
            const QByteArray imageBytes=imageFile.readAll();
            const auto hash=QCryptographicHash::hash(imageBytes,QCryptographicHash::Sha256).toHex();
            const auto fusionRecord=temp.path()+"/v03_empty_record.json";
            QJsonObject v03{{"source_sha256",QString::fromLatin1(hash)},
                {"image_size",QJsonObject{{"width",root["image_width"].toInt()},
                                           {"height",root["image_height"].toInt()}}},
                {"summary",QJsonObject{{"recognition_error",0}}},
                {"items",QJsonArray{}}};
            QFile recordFile(fusionRecord);CHECK(recordFile.open(QIODevice::WriteOnly));
            recordFile.write(QJsonDocument(v03).toJson());recordFile.close();
            CHECK(run({input,"--output",output,"--ocr-json",fusionRecord,"--fuse-ocr"})==0);
            const auto fused=readJsonObject(output);
            CHECK(fused["dual_engine_fusion"].toObject()["enabled"].toBool());
            CHECK(fused["ocr_analysis"].toObject()["engine"].toString().contains("conservative fusion"));
        }
        CHECK(run({input, "--output", input}) == 2);
        CHECK(run({input, "--output", output, "--overlay", output}) == 2);
        CHECK(run({temp.path() + "/absent.jpg", "--output", output}) == 3);
        QFile bad(temp.path() + "/bad.jpg");
        CHECK(bad.open(QIODevice::WriteOnly));
        bad.write("not an image"); bad.close();
        CHECK(run({bad.fileName(), "--output", output}) == 3);
        CHECK(run({input, "--output", temp.path() + "/absent/result.json"}) == 5);
        std::cout << "PASS: CLI Unicode paths, JSON/PNG, OCR requirement and error exit codes\n";
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
