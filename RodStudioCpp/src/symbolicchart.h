#pragma once
#include "symbolic.h"
#include "displayformat.h"
#include <QWidget>
#include <functional>
#include <optional>
class QLabel;
class QComboBox;
class QVBoxLayout;
class NumberEdit;
class QPushButton;

class SymbolicCurve final : public QWidget {
public:
    SymbolicCurve(SymbolicComponent component,bool moment,int index,QWidget*parent=nullptr,bool axial=false);
    const SymbolicComponent& component() const { return component_; }
    bool isMoment() const { return moment_; }
    QString ordinateText(double coefficient) const;
    QString valueText(double s,bool after=true) const;
    QString distanceText(double s) const { return axisScale_.isConstant()?DisplayFormat::number(axisScale_.constantValue()*s):(axisScale_*Expression(s)).text(); }
    void setDistanceScale(Expression scale) { axisScale_=std::move(scale);update(); }
    QRectF plotRect() const;
    void setCombinedResult(SymbolicResult result,bool referenceValues);
    void setReferenceValues(const QMap<QString,double>& values);
    bool isCombined() const { return combined_.has_value(); }
    std::function<void(double)> onInspect;
protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
private:
    SymbolicComponent component_;
    bool moment_,axial_;
    double maximum_,range_;
    std::optional<double> hover_;
    std::optional<SymbolicResult> combined_;
    bool referenceValues_=false;
    Expression axisScale_=Expression(1);
    void updateRange();
    bool compactAxis() const;
    QString tickText(double value) const;
};

class SymbolicChartPage final : public QWidget {
public:
    explicit SymbolicChartPage(bool moment,QWidget*parent=nullptr,bool axial=false);
    void setResult(SymbolicResult result);
    void clear();
    const std::optional<SymbolicResult>& result() const { return result_; }
    QList<SymbolicCurve*> curves() const { return curves_; }
    SymbolicCurve* combinedCurve() const { return combinedCurve_; }
    const QMap<QString,double>& referenceValues() const { return referenceValues_; }
    void setReferenceValues(const QMap<QString,double>& values);
    std::function<void(const QMap<QString,double>&)> onReferenceChanged;
private:
    bool moment_,axial_;
    std::optional<SymbolicResult> result_;
    QLabel *caption_,*readout_,*formula_,*referenceMessage_;
    QComboBox* selector_;
    QPushButton* adjust_;
    QVBoxLayout* plots_;
    QList<SymbolicCurve*> curves_;
    SymbolicCurve* combinedCurve_=nullptr;
    QWidget *combinedFrame_=nullptr,*referencePanel_=nullptr;
    QMap<QString,NumberEdit*> referenceFields_;
    QMap<QString,double> referenceValues_;
    bool usesReferences_=false;
    void inspect(double s);
    void selectComponent();
    void applyReferences();
    void updateCaption();
};
