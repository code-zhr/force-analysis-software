#pragma once
#include <QJsonObject>
#include <QPointF>
#include <QString>
#include <QVector>
#include "expression.h"
#include <stdexcept>

// Saves: numeric v3, symbolic loads v4, common length v5/v6; multi-member hinges v7.
struct Node {
    QString id;
    QPointF p;
    bool hinge = false;
    QString support;
    // Side of the node occupied by the fixed wall; older files use down.
    QString supportDirection = "down";
};
struct Member { QString id, a, b; };
struct Load {
    QString id, type, nodeId, memberId, splitSide = "start";
    double t = .5, start = 0, end = 1;
    double fx = 0, fy = -10, qx = 0, qy = -2, mz = 10;
    QMap<QString,QString> expressions;
    QStringList componentKeys() const;
    double component(const QString& key) const;
    Expression expression(const QString& key) const;
    QString componentText(const QString& key) const;
    QString displayComponent(const QString& key) const;
    void setComponent(const QString& key,const QString& text);
    void setComponent(const QString& key,double value);
    double referenceComponent(const QString& key) const;
};
struct Selection {
    QString type, id;
    bool empty() const { return id.isEmpty(); }
    bool isNode() const { return type=="node"||type=="hinge"||type=="support"; }
};
struct Projection { QPointF p; double t, distance; };
struct Resultant { double fx = 0, fy = 0, mz = 0; };
class ModelError : public std::runtime_error {
public: explicit ModelError(const QString& text) : std::runtime_error(text.toUtf8().constData()) {}
};
class Model {
public:
    QString name = QStringLiteral("我的力学模型");
    // Geometry is stored as numeric multiples of this positive length parameter.
    // Empty means the legacy numeric metre coordinates.
    QString lengthParameter;
    bool numericCoordinates=false;
    double lengthReference=1;
    bool symbolicCoordinates() const { return !lengthParameter.isEmpty()&&!numericCoordinates; }
    double coordinateScale() const { return !lengthParameter.isEmpty()&&numericCoordinates?lengthReference:1; }
    void setCoordinateOptions(bool numeric,const QString& parameter,double reference=1);
    Model analysisModel() const;
    QString loadText(const Load& load,const QString& key) const;
    double loadReference(const Load& load,const QString& key) const;
    QVector<Node> nodes;
    QVector<Member> members;
    QVector<Load> loads;
    int nextNode = 1, nextMember = 1, nextLoad = 1;
    const Node& node(const QString& id) const;
    Node& node(const QString& id);
    const Member& member(const QString& id) const;
    const Load& load(const QString& id) const;
    int degree(const QString& id) const;
    static double distance(QPointF a, QPointF b);
    static Projection project(QPointF p, QPointF a, QPointF b);
    static bool overlap(QPointF a, QPointF b, QPointF c, QPointF d);
    double length(const QString& id) const;
    QPointF pointAt(const QString& id, double t) const;
    QPointF position(const Load& load) const;
    Resultant resultant(const Load& load) const;
    bool hasSymbols() const;
    Expression lengthScale() const;
    QString distanceText(double coefficient) const;
    QString distanceInput(double coefficient) const;
    double distanceValue(const QString& text) const;
    void setLengthParameter(const QString& name);
    void adoptGeometryExpressions(const QStringList& expressions);
    void setMemberLength(const QString& id,const QString& expression);
    double evaluatedLengthScale(const QMap<QString,double>& values) const;
    QString addNode(QPointF p);
    QString ensureNode(QPointF p);
    QString addMember(QPointF a, QPointF b);
    static QVector<QPointF> structurePoints(const QString& type,QPointF origin,double width,double height,bool inverted=false);
    QVector<QString> addStructure(const QString& type,QPointF origin,double width,double height,bool hinged,bool supports,bool inverted=false,bool mergeExisting=false);
    QString split(const QString& memberId, QPointF p);
    void toggleHinge(const QString& id);
    void setSupport(const QString& id, const QString& type);
    void setSupportDirection(const QString& id, const QString& direction);
    void moveNode(const QString& id, QPointF p);
    void setMemberEndpoints(const QString& id, QPointF a, QPointF b);
    void moveMember(const QString& id, QPointF delta);
    QString addLoad(Load load);
    void updateLoad(const QString& id, Load load);
    Load relocatedLoad(const QString& id,const QString& memberId,double t) const;
    void moveLoad(const QString& id,const QString& memberId,double t);
    void remove(const Selection& selection);
    void validateLoad(const Load& load) const;
    void validate() const;
    QJsonObject toJson() const;
    static Model fromJson(const QJsonObject& object);
    static Model example(const QString& type = "portal");
};
