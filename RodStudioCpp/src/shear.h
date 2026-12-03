#pragma once
#include "model.h"

struct MemberEndAction {
    QString memberId;
    QPointF forceA, forceB; // Forces exerted on the member by its end joints.
    double momentA=0, momentB=0;
};
struct SupportReaction {
    QString nodeId;
    QPointF position, force;
    double moment=0;
};
struct ShearPiece {
    double s0=0,s1=0,q0=0,q1=0;
    QString memberId;
};
struct ShearStation {
    double s=0,before=0,after=0;
    QString event;
};
struct DiagramSpan {
    double s0=0,s1=0;
    QString memberId;
};
struct DiagramBoundary {
    double s=0;
    QString nodeId;
    bool hinge=false;
    QString label() const { return (hinge?QStringLiteral("内铰 "):QStringLiteral("分界 "))+nodeId; }
};
struct ShearResult {
    QPointF start,end,tangent,normal;
    double length=0,maxAbs=0;
    int componentMembers=0;
    QVector<ShearPiece> pieces;
    QVector<ShearStation> stations;
    QVector<SupportReaction> reactions;
    QVector<MemberEndAction> endActions;
    QVector<DiagramSpan> spans;
    QVector<DiagramBoundary> boundaries;
    // Axial scalar curves reuse the piece representation: q0/q1 store N.
    QVector<ShearPiece> axialPieces;
    QVector<ShearStation> axialStations;
    double maxAbsAxial=0;
    double valueAt(double s,bool after=true) const;
    double axialAt(double s,bool after=true) const;
    ShearResult axialDiagram() const;
};

class ShearSolver {
public:
    // Solves the connected component containing the straight query path.
    // Stable statically determinate planar frames at any member orientation.
    // tangent follows the query, normal is its +90 degree rotation;
    // axial force is tension-positive. Reactions/end actions stay global X/Y.
    static ShearResult calculate(const Model& model,QPointF start,QPointF end);
};
