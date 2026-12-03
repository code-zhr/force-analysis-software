#pragma once
#include "moment.h"
#include <QWidget>
#include <optional>

class MomentChart final : public QWidget {
public:
    explicit MomentChart(QWidget* parent=nullptr);
    void setResult(MomentResult result,bool preview=false);
    void clear();
    const std::optional<MomentResult>& result() const { return result_; }
protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
private:
    std::optional<MomentResult> result_;
    std::optional<double> hover_;
    bool preview_=false;
    QRectF plotRect() const;
};
