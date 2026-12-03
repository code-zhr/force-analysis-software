#pragma once
#include "moment.h"
#include "displayformat.h"

struct SymbolicPiece {
    double s0=0,s1=0;
    QString memberId;
    Expression q0,qSlope,m0,mSlope,mCurve;
    Expression n0,nSlope;
    Expression distanceScale=Expression(1);
    Expression shearAt(double s) const;
    Expression momentAt(double s) const;
    Expression shearFormula() const;
    Expression momentFormula() const;
    Expression axialAt(double s) const;
    Expression axialFormula() const;
};
struct SymbolicStation {
    double s=0;
    Expression qBefore,qAfter,mBefore,mAfter;
    QString event;
    Expression nBefore,nAfter;
};
struct SymbolicReaction {
    QString nodeId;
    QPointF position;
    Expression fx,fy,mz;
};
struct SymbolicEndAction {
    QString memberId;
    Expression ax,ay,ma,bx,by,mb;
};
struct SymbolicComponent {
    // Ordinates use ordinateFactor(moment) times the numeric coefficient curves.
    // No parameter substitution is used to obtain these curves.
    Expression factor;
    MomentResult coefficient;
    Expression momentScale=Expression(1);
    Expression ordinateFactor(bool moment) const { return moment?factor*momentScale:factor; }
};
struct SymbolicResult {
    QPointF start,end,tangent;
    double length=0;
    int componentMembers=0;
    QStringList variables;
    QVector<SymbolicPiece> pieces;
    QVector<SymbolicStation> stations;
    QVector<SymbolicReaction> reactions;
    QVector<SymbolicEndAction> endActions;
    QVector<SymbolicComponent> components;
    QVector<DiagramSpan> spans;
    QVector<DiagramBoundary> boundaries;
    Model activeModel;
    Expression distanceScale=Expression(1);
    QString distanceText(double s) const { return distanceScale.isConstant()?DisplayFormat::number(distanceScale.constantValue()*s):(distanceScale*Expression(s)).text(); }
    Expression shearAt(double s,bool after=true) const;
    Expression momentAt(double s,bool after=true) const;
    Expression axialAt(double s,bool after=true) const;
    // Section APIs use reference geometry distances. Formula s and distanceText
    // express physical distances after multiplication by distanceScale.
    // Evaluate the complete symbolic response on one common ordinate scale.
    // Reference values affect geometry only; pieces and section labels stay symbolic.
    MomentResult combinedDiagram(const QMap<QString,double>& values) const;
};
class SymbolicSolver {
public:
    static SymbolicResult calculate(const Model& model,QPointF start,QPointF end);
    static Model substitute(const Model& model,const QMap<QString,double>& values);
};
