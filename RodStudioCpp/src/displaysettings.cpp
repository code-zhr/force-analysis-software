#include "displaysettings.h"
#include "displayformat.h"
#include <QDialog>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QPushButton>

bool editDisplaySettings(QWidget*parent){
    QDialog dialog(parent);dialog.setObjectName("displaySettingsDialog");dialog.setWindowTitle("数字显示精度");dialog.setMinimumWidth(420);
    auto*layout=new QVBoxLayout(&dialog);auto*form=new QFormLayout;
    auto*places=new QSpinBox;places->setObjectName("decimalPlaces");places->setRange(0,12);places->setValue(DisplayFormat::decimals());form->addRow("最多保留小数位数",places);layout->addLayout(form);
    auto*fractions=new QCheckBox("符号系数优先显示简单分数（例如 a/2、F/3）");fractions->setObjectName("preferSimpleFractions");fractions->setChecked(DisplayFormat::preferFractions());layout->addWidget(fractions);
    auto*explanation=new QLabel("去掉无意义的末尾 0；极小数及舍入后会消失的非零符号系数使用科学计数法。此设置只改变标注和结果的显示，计算、保存及编辑输入保留原精度。");explanation->setWordWrap(true);layout->addWidget(explanation);
    auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText("应用");layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return false;
    DisplayFormat::setOptions(places->value(),fractions->isChecked());DisplayFormat::save();return true;
}
