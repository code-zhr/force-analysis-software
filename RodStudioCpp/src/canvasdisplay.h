#pragma once
#include <QString>
#include <QVector>
#include <optional>
class QWidget;

struct CanvasDisplayOptions {
    bool memberIds=true,memberLengths=true,nodeIds=true,hingeText=true;
    bool loadIds=true,pointLoads=true,pointValues=true,uniformLoads=true,uniformValues=true,moments=true,momentValues=true;
    bool segmentLengths=true,totalLengths=true,leaders=true,selectedOnly=false;
    bool loadVisible(const QString&type)const;
    bool loadValueVisible(const QString&type)const;
    static CanvasDisplayOptions preset(const QString&key);
    static CanvasDisplayOptions load();
    void save()const;
    QString presetKey()const;
    bool operator==(const CanvasDisplayOptions&)const;
};
struct CanvasDisplayField {const char*key;bool CanvasDisplayOptions::*value;};
const QVector<CanvasDisplayField>& canvasDisplayFields();
std::optional<CanvasDisplayOptions> editCanvasDisplay(QWidget*,CanvasDisplayOptions);
