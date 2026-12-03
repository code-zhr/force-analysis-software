#pragma once
#include "freebody.h"
#include <QDialog>
#include <QWidget>
#include <QImage>
#include <optional>
class QPainter;
class QComboBox;
class QTableWidget;
class QLabel;

struct FreeBodyGlyph {
    QString id,kind;
    QPointF anchor,vector;
};
class FreeBodyView final : public QWidget {
public:
    explicit FreeBodyView(QWidget*parent=nullptr);
    void setBody(FreeBodyDiagram body);
    const std::optional<FreeBodyDiagram>& body() const { return body_; }
    const QVector<FreeBodyGlyph>& glyphs() const { return glyphs_; }
    QImage renderImage(int width=2200);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent*) override;
private:
    std::optional<FreeBodyDiagram> body_;
    QVector<FreeBodyGlyph> glyphs_;
    QStringList legendLines() const;
    int logicalHeight() const;
    void draw(QPainter&p,const QRectF&area);
};
class FreeBodyDialog final : public QDialog {
public:
    explicit FreeBodyDialog(const Model&model,const QString&memberId={},QWidget*parent=nullptr);
    const QVector<FreeBodyDiagram>& diagrams() const { return diagrams_; }
    bool saveCurrentPng(const QString&path);
    QStringList saveAllPng(const QString&directory);
private:
    QVector<FreeBodyDiagram> diagrams_;
    QComboBox*members_;
    FreeBodyView*view_;
    QTableWidget *details_,*all_;
    QLabel *summary_,*message_;
    void refreshCurrent();
    void refreshAll();
};
