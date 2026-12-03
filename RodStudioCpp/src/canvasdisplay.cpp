#include "canvasdisplay.h"
#include <QSettings>
#include <QMap>
#include <QDialog>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <functional>

const QVector<CanvasDisplayField>&canvasDisplayFields(){static const QVector<CanvasDisplayField> fields{
    {"memberIds",&CanvasDisplayOptions::memberIds},{"memberLengths",&CanvasDisplayOptions::memberLengths},{"nodeIds",&CanvasDisplayOptions::nodeIds},{"hingeText",&CanvasDisplayOptions::hingeText},
    {"loadIds",&CanvasDisplayOptions::loadIds},{"pointLoads",&CanvasDisplayOptions::pointLoads},{"pointValues",&CanvasDisplayOptions::pointValues},{"uniformLoads",&CanvasDisplayOptions::uniformLoads},{"uniformValues",&CanvasDisplayOptions::uniformValues},{"moments",&CanvasDisplayOptions::moments},{"momentValues",&CanvasDisplayOptions::momentValues},
    {"segmentLengths",&CanvasDisplayOptions::segmentLengths},{"totalLengths",&CanvasDisplayOptions::totalLengths},{"leaders",&CanvasDisplayOptions::leaders},{"selectedOnly",&CanvasDisplayOptions::selectedOnly}};return fields;}
bool CanvasDisplayOptions::loadVisible(const QString&type)const{return type=="point"?pointLoads:type=="uniform"?uniformLoads:moments;}
bool CanvasDisplayOptions::loadValueVisible(const QString&type)const{return type=="point"?pointValues:type=="uniform"?uniformValues:momentValues;}
bool CanvasDisplayOptions::operator==(const CanvasDisplayOptions&o)const{for(const auto&f:canvasDisplayFields())if(this->*(f.value)!=o.*(f.value))return false;return true;}
CanvasDisplayOptions CanvasDisplayOptions::preset(const QString&key){
    CanvasDisplayOptions o;if(key=="full")return o;
    if(key=="selected"){o.selectedOnly=true;o.leaders=false;return o;}
    o.memberLengths=false;o.nodeIds=false;o.hingeText=false;o.segmentLengths=false;o.totalLengths=false;o.leaders=false;
    if(key=="loads")o.memberIds=false;
    if(key=="dimensions"){o.memberIds=false;o.nodeIds=true;o.segmentLengths=true;o.totalLengths=true;o.loadIds=false;o.pointValues=o.uniformValues=o.momentValues=false;}
    return o;
}
QString CanvasDisplayOptions::presetKey()const{for(const auto&key:QStringList{"compact","loads","dimensions","full","selected"})if(*this==preset(key))return key;return "custom";}
CanvasDisplayOptions CanvasDisplayOptions::load(){auto o=preset("compact");QSettings s;s.beginGroup("canvasDisplay");for(const auto&f:canvasDisplayFields())o.*(f.value)=s.value(f.key,o.*(f.value)).toBool();return o;}
void CanvasDisplayOptions::save()const{QSettings s;s.beginGroup("canvasDisplay");for(const auto&f:canvasDisplayFields())s.setValue(f.key,this->*(f.value));}
std::optional<CanvasDisplayOptions> editCanvasDisplay(QWidget*parent,CanvasDisplayOptions options){
    QDialog dialog(parent);dialog.setObjectName("canvasDisplayDialog");dialog.setWindowTitle("图上显示内容");dialog.resize(590,630);auto*layout=new QVBoxLayout(&dialog);
    auto*description=new QLabel("选择现在需要查看的内容。显示筛选不改变模型，隐藏的荷载仍参与计算。");description->setWordWrap(true);layout->addWidget(description);
    auto*presets=new QComboBox;presets->setObjectName("displayDialogPreset");presets->addItem("简洁：杆号与荷载","compact");presets->addItem("仅荷载标注","loads");presets->addItem("尺寸与节点","dimensions");presets->addItem("全部标注","full");presets->addItem("仅选中对象标注","selected");presets->addItem("自定义","custom");presets->setCurrentIndex(presets->findData(options.presetKey()));layout->addWidget(presets);
    QMap<QString,QCheckBox*> fields;auto*geometry=new QGroupBox("结构与尺寸");auto*geo=new QGridLayout(geometry);
    auto add=[&](const char*key,const QString&text,QGridLayout*grid,int r,int c){auto*box=new QCheckBox(text);box->setObjectName("display_"+QString::fromLatin1(key));fields[key]=box;grid->addWidget(box,r,c);return box;};
    add("memberIds","杆件编号",geo,0,0);add("memberLengths","杆件长度",geo,0,1);add("nodeIds","节点编号",geo,1,0);add("hingeText","内铰文字说明",geo,1,1);add("segmentLengths","分段尺寸",geo,2,0);add("totalLengths","总长度",geo,2,1);layout->addWidget(geometry);
    auto*loads=new QGroupBox("荷载");auto*loadGrid=new QGridLayout(loads);add("pointLoads","集中力图形与标注",loadGrid,0,0);add("pointValues","显示 Fx / Fy 数值",loadGrid,0,1);add("uniformLoads","均布荷载图形与标注",loadGrid,1,0);add("uniformValues","显示 qx / qy 强度",loadGrid,1,1);add("moments","力偶图形与标注",loadGrid,2,0);add("momentValues","显示力偶矩",loadGrid,2,1);add("loadIds","荷载编号（P / Q / C）",loadGrid,3,0);layout->addWidget(loads);
    auto*range=new QGroupBox("标注范围");auto*rangeGrid=new QGridLayout(range);add("leaders","显示标注引线",rangeGrid,0,0);add("selectedOnly","仅显示选中对象的标注",rangeGrid,1,0);layout->addWidget(range);auto*hint=new QLabel("仅选中模式下，未选择对象时不显示标注。杆件、节点和支座图形保留；设置会在下次启动时记住。");hint->setWordWrap(true);layout->addWidget(hint);
    auto read=[&]{CanvasDisplayOptions o;for(const auto&f:canvasDisplayFields())o.*(f.value)=fields.value(f.key)->isChecked();return o;};
    auto syncEnabled=[&]{fields["pointValues"]->setEnabled(fields["pointLoads"]->isChecked());fields["uniformValues"]->setEnabled(fields["uniformLoads"]->isChecked());fields["momentValues"]->setEnabled(fields["moments"]->isChecked());};
    auto fill=[&](const CanvasDisplayOptions&o){for(const auto&f:canvasDisplayFields()){QSignalBlocker blocked(fields.value(f.key));fields.value(f.key)->setChecked(o.*(f.value));}syncEnabled();};fill(options);
    for(auto*box:fields)QObject::connect(box,&QCheckBox::toggled,&dialog,[&]{syncEnabled();QSignalBlocker blocked(presets);presets->setCurrentIndex(presets->findData(read().presetKey()));});
    QObject::connect(presets,&QComboBox::currentIndexChanged,&dialog,[&](int){const auto key=presets->currentData().toString();if(key!="custom")fill(CanvasDisplayOptions::preset(key));});
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText("应用显示");buttons->button(QDialogButtonBox::Cancel)->setText("取消");layout->addWidget(buttons);QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return {};
    return read();
}
