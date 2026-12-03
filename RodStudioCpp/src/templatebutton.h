#pragma once
#include <QPushButton>
#include <QPoint>

class TemplateButton:public QPushButton {
public:
    explicit TemplateButton(QString type,QWidget*parent=nullptr);
protected:
    void mousePressEvent(QMouseEvent*)override;
    void mouseMoveEvent(QMouseEvent*)override;
    void mouseReleaseEvent(QMouseEvent*)override;
private:
    QString type_;
    QPoint press_;
    bool dragged_=false;
};
