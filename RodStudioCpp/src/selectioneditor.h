#pragma once
#include "model.h"
#include <QSet>
#include <QRectF>

class SelectionEditor {
public:
    static QVector<Selection> normalize(const Model&,const QVector<Selection>&);
    static QSet<QString> affectedNodes(const Model&,const QVector<Selection>&);
    static QRectF bounds(const Model&,const QVector<Selection>&);
    static QPair<Model,QVector<Selection>> snapshot(const Model&,const QVector<Selection>&);
    static QVector<Selection> translate(Model&,const QVector<Selection>&,QPointF delta,bool joinCoincident=false);
    static QVector<Selection> duplicate(Model&target,const Model&source,const QVector<Selection>&,QPointF delta);
    static void remove(Model&,const QVector<Selection>&);
};
