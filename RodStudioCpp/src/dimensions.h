#pragma once
#include "model.h"

struct DimensionChain {
    QPointF start,end,tangent;
    double length=0;
    QStringList memberIds,nodeIds;
    QVector<double> cuts;
};
struct LoadDistance {
    QString positionLabel,fromLabel,toLabel;
    double from=0,to=0;
};
class Dimensions {
public:
    // Merge connected collinear members; dimensions include every node and load event.
    static QVector<DimensionChain> chains(const Model& model);
    // Straight, connected query ranges in geometric order. Hinges are retained.
    static QVector<DimensionChain> diagramChains(const Model& model);
    // Nearest hinge/support on each side, falling back to a free end node.
    static QVector<LoadDistance> loadDistances(const Model& model,const Load& load);
};
