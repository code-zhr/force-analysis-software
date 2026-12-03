#pragma once
#include "model.h"
#include <QSet>
#include <optional>

struct TemplatePlacement {
    QString type;
    QPointF origin;
    double width=0,height=0;
    bool inverted=false,equilateral=false;
    QStringList snappedNodes;
    QVector<QPointF> points()const{return Model::structurePoints(type,origin,width,height,inverted);}
};
struct JoinMapping {QMap<QString,QString> nodes,members;};
class StructureTools {
public:
    static TemplatePlacement snapTemplate(const Model&,const TemplatePlacement&,double tolerance);
    static QPointF snapTranslation(const Model&,const QSet<QString>&moving,QPointF delta,double tolerance,QStringList*matches=nullptr);
    static JoinMapping joinCoincident(Model&,const QSet<QString>&moving);
    // Returns a constrained displacement when the member bounds an axis-aligned
    // four-member rectangle. Rejects inversion/collapse of any adjacent rectangle.
    static std::optional<QPointF> rectangleDelta(const Model&,const QString&memberId,QPointF delta);
};
