#pragma once
#include "shear.h"

struct MomentPiece {
    double s0=0,s1=0,m0=0,m1=0,slope0=0,slope1=0;
    QString memberId;
    double valueAt(double s) const;
    double slopeAt(double s) const;
};
struct MomentStation {
    double s=0,before=0,after=0;
    QString event;
};
struct MomentResult {
    ShearResult shear;
    QVector<MomentPiece> pieces;
    QVector<MomentStation> stations;
    double maxAbs=0,peakS=0,peakValue=0;
    double valueAt(double s,bool after=true) const;
};
class MomentSolver {
public:
    static MomentResult calculate(const Model& model,QPointF start,QPointF end);
    static MomentResult fromShear(const Model& model,ShearResult shear);
};
