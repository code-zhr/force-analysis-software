#pragma once
#include <QRectF>
#include <QVector>
#include <QHash>

// Screen-space placement. Geometry and model coordinates are never modified.
class LabelLayout {
public:
    explicit LabelLayout(QRectF available);
    void addObstacle(QRectF rect);
    QRectF place(QRectF preferred);
private:
    QRectF area_;
    QVector<QRectF> geometry_,occupied_;
    QHash<quint64,QVector<int>> geometryGrid_,occupiedGrid_;
    void insert(QRectF,QVector<QRectF>&,QHash<quint64,QVector<int>>&);
    double overlap(QRectF,const QVector<QRectF>&,const QHash<quint64,QVector<int>>&)const;
};
