#pragma once
#ifndef RODSTUDIO_ENABLE_IMAGE_IMPORT
#define RODSTUDIO_ENABLE_IMAGE_IMPORT 0
#endif
#include "canvas.h"
#include <QMainWindow>
#include <functional>
class QTreeWidget;
class QScrollArea;
class QLabel;
class QAction;
class QComboBox;
class QCloseEvent;

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(bool fresh=false);
protected:
    void closeEvent(QCloseEvent*) override;
    bool eventFilter(QObject*,QEvent*) override;
private:
    Model model_ = Model::example();
    Canvas* canvas_;
    QTreeWidget* tree_;
    QScrollArea* properties_;
    QLabel* stats_;
    QComboBox* coordinateMode_;
    QComboBox*displayPreset_;
    QAction *undoAction_, *redoAction_;
    Selection selected_;
    QVector<Selection> selections_;
    QVector<Model> undo_, redo_;
    QString path_, autosavePath_;
    bool dirty_=false;
    bool perform(const QString& message,const std::function<void(Model&)>& mutate,Selection selected={});
    void select(Selection selection);
    void selectMany(const QVector<Selection>&);
    void transformSelection(bool copying,const Model*source=nullptr,QVector<Selection> items={});
    void copySelection();
    void pasteSelection();
    void refresh();
    void properties();
    void history(bool redo);
    void removeSelection();
    void preciseMember();
    void symbolicLengthSettings();
    void coordinateSettings(int requestedMode=-1);
    void editMemberLength(const QString& memberId);
    void preciseLoad(const QString& type);
    void preciseSupport();
    void showShear();
    void showMoment();
    void showAxial();
    void showFreeBody();
    void showJointFreeBody();
    void addStructure(const QString& type);
    void setCanvasDisplay(const CanvasDisplayOptions&,bool save=true);
    void canvasDisplaySettings();
    void canvasAction(const QString& tool,const Hit& hit);
    void editLoad(Load load,bool editing=false);
    bool save(bool saveAs=false);
    bool maybeSave();
    void open();
#if RODSTUDIO_ENABLE_IMAGE_IMPORT
    void importImage();
#endif
    void newModel();
    void loadExample(const QString& type);
    void autosave();
    void guide();
};
