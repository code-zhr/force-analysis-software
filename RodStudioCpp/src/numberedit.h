#pragma once

#include <QLineEdit>
#include <QList>

class QDoubleValidator;

// A single, visible text editor. There is no spin-box frame or nested editor.
class NumberEdit final : public QLineEdit {
public:
    explicit NumberEdit(double value, double minimum, double maximum, QWidget* parent = nullptr);
    double value() const;
    void setValue(double value);
    void setRange(double minimum, double maximum);
    void setMaximum(double maximum);
    double minimum() const { return minimum_; }
    double maximum() const { return maximum_; }
    static QList<NumberEdit*> findAll(QWidget* parent);
    void enableExpressions(const QString& initial);
    void enableGeometry(const QString& parameter,bool numeric=false,double reference=1);
    bool acceptsExpressions() const { return expressions_; }
    QString expressionError() const;
private:
    QDoubleValidator* validator_;
    double minimum_, maximum_;
    bool expressions_=false;
    bool geometry_=false;
    QString lengthParameter_;
    bool numericCoordinates_=false;
    double lengthReference_=1;
};
