#pragma once
#include "model.h"
#include "canvasdisplay.h"
#include "structuretools.h"
#include <QWidget>
#include <QPainterPath>
#include <QMap>
#include <QSet>
#include <QColor>
#include <QFont>
#include <functional>
#include <optional>

struct Hit { QString type, id; QPointF point; double t = 0; };
struct DimensionMark { QString text;QRectF bounds;bool total=false; };
struct MomentMark { QString id;QPointF center;double radius=0; };
struct LabelMark { QString id,kind,text;QRectF bounds;QPointF anchor;bool leader=false; };
class QPainter;
class Canvas : public QWidget {
public:
    explicit Canvas(Model* model, QWidget* parent = nullptr);
    QString tool = "select";
    QString selectionTarget="auto";
    Selection selection;
    QVector<Selection> selections;
    bool snap = true, labels = true, dimensions = true;
    bool automaticLabels=true;
    bool automaticAlignment=true;
    bool nodeSnapping=true;
    CanvasDisplayOptions display;
    const QVector<LabelMark>& labelMarks()const{return labelMarks_;}
    const QVector<DimensionMark>& dimensionMarks() const { return dimensionMarks_; }
    const QVector<MomentMark>& momentMarks() const { return momentMarks_; }
    std::function<void(Selection)> onSelect;
    std::function<void(QVector<Selection>)> onSelectMany;
    std::function<void(QVector<Selection>,QPointF)> onMoveGroup;
    std::function<void(QString, Hit)> onAction;
    std::function<bool(QPointF,QPointF)> onMember;
    std::function<bool(const TemplatePlacement&)> onTemplate;
    std::function<void(QString,QPointF)> onMove;
    std::function<void(QString,QPointF)> onMoveMember;
    std::function<void(QString,QPointF)> onResizeEdge;
    std::function<void(QString,QString,double)> onMoveLoad;
    std::function<void(Selection)> onEdit;
    std::function<void(QString)> onMessage;
    void setTool(const QString& value);
    void fit();
    void zoom(double factor);
    QPointF toScreen(QPointF p) const;
    QPointF toWorld(QPointF p) const;
    Hit hit(QPointF screenPoint, bool includeLoads = true) const;
    QVector<Hit> hits(QPointF screenPoint,bool includeLoads=true) const;
    QVector<Selection> selectedItems() const;
    QVector<Selection> boxSelection(QRectF screenRect,bool includeHiddenLoads=false) const;
    void selectAll();
    double gridStep()const;
    QPointF drawingPoint(QPointF pixel,Qt::KeyboardModifiers modifiers=Qt::NoModifier)const;
    std::optional<TemplatePlacement> templatePreview()const;
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void keyReleaseEvent(QKeyEvent*) override;
    bool focusNextPrevChild(bool next) override;
    void dragEnterEvent(QDragEnterEvent*)override;
    void dragMoveEvent(QDragMoveEvent*)override;
    void dragLeaveEvent(QDragLeaveEvent*)override;
    void dropEvent(QDropEvent*)override;
    bool eventFilter(QObject*,QEvent*)override;
private:
    Model* model_;
    QPointF camera_{3,2}; double scale_ = 75;
    std::optional<QPointF> start_;
    QPointF hover_,press_,cameraBefore_,preview_;
    Hit pressed_;
    bool dragging_=false, pan_=false, moved_=false, space_=false, fitted_=false;
    QMap<QString,QPainterPath> loadHits_,supportHits_;
    QVector<DimensionMark> dimensionMarks_;
    QVector<MomentMark> momentMarks_;
    struct PendingLabel {QString id,kind,text;QRectF preferred;QPointF anchor;QColor color;QFont font;bool selected=false;int dimension=-1;};
    QVector<PendingLabel> pendingLabels_;
    QVector<LabelMark> labelMarks_;
    QVector<QRectF> labelObstacles_;
    void queueLabel(QString id,QString kind,QString text,QRectF preferred,QPointF anchor,QColor color,const QFont&font,bool selected=false,int dimension=-1);
    void drawLabels(QPainter&);
    std::optional<Load> loadPreview_;
    QString loadDestination_,loadDropError_;
    double loadDestinationT_=0;
    QPointF hoverPixel_;
    bool pickLoads_=true;
    bool marquee_=false,additive_=false,groupDrag_=false;
    QPointF boxEnd_,groupDelta_;
    QVector<Selection> boxBefore_;
    QSet<QString> groupNodes_,independentLoads_;
    QSet<QString> labelNodes_;
    bool memberArmed_=false,memberDrag_=false;
    QPointF memberOrigin_;
    std::optional<QPointF> templateStart_;
    QPointF templateEnd_,dropPoint_;
    QString dropTemplate_;
    bool templateInverted_=false,rectangleDrag_=false;
    Qt::KeyboardModifiers templateModifiers_=Qt::NoModifier;
    QString geometryDropError_;
    QStringList snappedNodeIds_;
    TemplatePlacement defaultTemplate(const QString&,QPointF)const;
    TemplatePlacement draggedTemplate(const QString&,QPointF,QPointF)const;
    TemplatePlacement snapTemplate(TemplatePlacement)const;
    QPointF geometryTranslation(QPointF,const QSet<QString>&,bool constrainRectangle=false,bool snapDelta=true);
    bool isSelected(const QString&type,const QString&id) const;
    void choose(const QVector<Selection>&items);
    void drawDimensions(QPainter& painter);
    QPointF nodePoint(const QString& id) const;
    QPointF loadPoint(const Load& load) const;
    QPointF candidate(QPointF pixel,Qt::KeyboardModifiers modifiers=Qt::NoModifier) const;
    void updateDrag(QPointF pixel);
    QPointF snapped(QPointF p) const;
};
