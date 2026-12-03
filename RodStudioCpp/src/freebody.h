#pragma once
#include "symbolic.h"

struct FreeBodyLoad {
    QString id,type,nodeId;
    double t=0,start=0,end=1;
    Expression fx,fy,mz;
};
struct FreeBodyDiagram {
    QString memberId,coordinateCaption,error;
    Node a,b;
    int degreeA=1,degreeB=1;
    double length=0;
    Expression distanceScale=Expression(1);
    SymbolicEndAction ends;
    QVector<FreeBodyLoad> loads,nodeLoads;
    Expression sumFx,sumFy,sumMoment;
    bool solved=false,equilibrium=false;
    QString distanceText(double coefficient) const;
    QString loadDescription(const FreeBodyLoad&load) const;
    QString endKind(bool atA) const;
};
class FreeBodySolver {
public:
    // Each connected component is solved once. Unsupported components retain
    // explicit unknown end actions; no zero-valued solution is fabricated.
    static QVector<FreeBodyDiagram> calculate(const Model&model);
};

struct JointMemberAction {
    QString memberId,otherNodeId;
    QPointF direction;
    Expression fx,fy,mz;
};
struct JointFreeBodyDiagram {
    Node node;
    QString coordinateCaption,error;
    Expression distanceScale=Expression(1);
    QVector<JointMemberAction> members;
    QVector<FreeBodyLoad> nodeLoads;
    Expression rx,ry,rm,sumFx,sumFy,sumMoment;
    bool solved=false,equilibrium=false;
    QString coordinateText(double value) const;
    QString kind() const;
};
class JointFreeBodySolver {
public:
    static QVector<JointFreeBodyDiagram> calculate(const Model&model);
};
