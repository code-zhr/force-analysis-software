#pragma once
#include "imageimportmodel.h"
#include <QDialog>
#include <QProcess>
class QLineEdit;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QTabWidget;
class QCheckBox;
class QCloseEvent;

class ImageImportDialog : public QDialog {
public:
    explicit ImageImportDialog(QWidget *parent=nullptr);
    ~ImageImportDialog() override;
    Model importedModel() const { return imported_; }
    QString resultPath() const { return finalPath_; }
    void loadRecognition(const QJsonObject &root);
protected:
    void closeEvent(QCloseEvent *) override;
    void reject() override;
private:
    QLineEdit *image_,*name_;
    QString pythonPath_,cliPath_;
    QComboBox *ocrMode_;
    QLabel *picture_,*status_;
    QPlainTextEdit *log_,*evidence_;
    QPushButton *run_,*import_,*choose_,*loadDraft_,*cancelRun_,*environmentSettings_;
    QTableWidget *nodes_,*members_,*loads_;
    QTabWidget *tabs_;
    QCheckBox *confirmed_,*overlay_;
    QProcess process_;
    ImageReview review_;
    Model imported_;
    QString runDir_,finalPath_,imageHash_;
    enum Stage { Idle, CheckEnvironment, Ocr, Geometry } stage_=Idle;
    bool ready_=false;
    void start();
    void startGeometry();
    void startOcr();
    void configureEnvironment();
    void finished(int,QProcess::ExitStatus);
    void busy(bool);
    void stop();
    void confirmImport();
    ImageReview editedReview() const;
    void loadDraft();
    void showPicture(const QString &);
};
