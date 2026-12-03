#pragma once
#include "freebodydialog.h"
#include <QDialog>

class QComboBox;
class QTableWidget;
class QLabel;
class JointFreeBodyView:public QWidget {
public:
    explicit JointFreeBodyView(QWidget*parent=nullptr);
    void setBody(JointFreeBodyDiagram body);
    const std::optional<JointFreeBodyDiagram>& body()const{return body_;}
    const QVector<FreeBodyGlyph>& glyphs()const{return glyphs_;}
    QImage renderImage(int width=2200);
    QSize sizeHint()const override;
protected:
    void paintEvent(QPaintEvent*)override;
private:
    std::optional<JointFreeBodyDiagram> body_;
    QVector<FreeBodyGlyph> glyphs_;
    QStringList legendLines()const;
    int logicalHeight()const;
    void draw(QPainter&,const QRectF&);
};
class JointFreeBodyDialog:public QDialog {
public:
    explicit JointFreeBodyDialog(const Model&,const QString&nodeId={},QWidget*parent=nullptr);
    const QVector<JointFreeBodyDiagram>& diagrams()const{return diagrams_;}
    bool saveCurrentPng(const QString&path);
    QStringList saveAllPng(const QString&directory);
private:
    QVector<JointFreeBodyDiagram> diagrams_;
    JointFreeBodyView*view_;
    QComboBox*nodes_;
    QTableWidget*details_,*all_;
    QLabel*summary_,*message_;
    void refreshAll();
    void refreshCurrent();
};
