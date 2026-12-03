#pragma once
#include "shear.h"
#include "symbolic.h"
#include "dimensions.h"
#include <QDialog>
#include <QWidget>
#include <optional>
class NumberEdit;
class QLabel;
class QTableWidget;
class QComboBox;
class QTabWidget;
class MomentChart;
class QFormLayout;
class QStackedWidget;
class QPushButton;
class SymbolicChartPage;

class ShearChart final : public QWidget {
public:
    explicit ShearChart(QWidget* parent=nullptr,bool axial=false);
    void setResult(ShearResult result,bool preview=false);
    void clear();
    const std::optional<ShearResult>& result() const { return result_; }
protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
private:
    std::optional<ShearResult> result_;
    std::optional<double> hover_;
    bool preview_=false;
    bool axial_=false;
    QRectF plotRect() const;
};

class ShearDialog final : public QDialog {
public:
    explicit ShearDialog(const Model& model,const QString& memberId={},QWidget* parent=nullptr,bool startWithMoment=false,bool startWithAxial=false);
private:
    Model model_;
    QString coordinateError_;
    NumberEdit *ax_,*ay_,*bx_,*by_;
    QComboBox* members_;
    QComboBox*numberMode_;
    QVector<DimensionChain> chainRanges_;
    QLabel* queryInfo_;
    QLabel *message_,*summary_,*sign_;
    ShearChart* chart_;
    ShearChart* axialChart_;
    MomentChart* momentChart_;
    QStackedWidget *shearViews_,*momentViews_;
    QStackedWidget* axialViews_;
    SymbolicChartPage *symbolShear_,*symbolMoment_;
    SymbolicChartPage* symbolAxial_;
    QPushButton* showSymbols_;
    QTabWidget* tabs_;
    QTableWidget *stations_,*momentStations_,*reactions_;
    QTableWidget* axialStations_;
    QTableWidget* formulas_;
    NumberEdit* section_;
    QLabel* sectionValue_;
    QFormLayout* parameterLayout_;
    QMap<QString,NumberEdit*> parameters_;
    std::optional<SymbolicResult> symbolic_;
    bool startWithMoment_;
    bool startWithAxial_;
    int initialTab() const { return startWithAxial_?7:startWithMoment_?1:0; }
    void fillMember();
    void clearResult();
    void calculate();
    void updateSign();
    void showSymbolic();
    void updateSection();
    void previewParameters();
    void clearPreview();
    void showSymbolicCharts();
    void displayNumeric(MomentResult result);
    void refreshFormatting();
    void describePath(const QVector<DiagramSpan>&spans,const QVector<DiagramBoundary>&boundaries,const Expression&scale=Expression(1));
};
