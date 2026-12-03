#include "numberedit.h"
#include "expression.h"
#include "model.h"
#include <QDoubleValidator>
#include <QLocale>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {
double roundValue(double value) { return QString::number(value, 'f', 7).toDouble(); }
QString displayValue(double value) {
    auto text = QString::number(value, 'f', 7);
    while (text.endsWith('0')) text.chop(1);
    if (text.endsWith('.')) text.chop(1);
    return text == "-0" ? QStringLiteral("0") : text;
}
}

NumberEdit::NumberEdit(double initial, double minimum, double maximum, QWidget* parent)
    : QLineEdit(parent), validator_(new QDoubleValidator(this)),
      minimum_(roundValue(minimum)), maximum_(roundValue(maximum)) {
    auto locale = QLocale::c();
    locale.setNumberOptions(QLocale::RejectGroupSeparator);
    validator_->setLocale(locale);
    validator_->setNotation(QDoubleValidator::StandardNotation);
    validator_->setRange(minimum_, maximum_, 7);
    setValidator(validator_);
    setProperty("numberInput", true);
    setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    setTextMargins(2, 0, 2, 0);
    setMinimumWidth(130);
    setMinimumHeight(42);
    setInputMethodHints(Qt::ImhFormattedNumbersOnly);
    setValue(initial);
}

double NumberEdit::value() const {
    if(geometry_){Model model;model.setLengthParameter(lengthParameter_);model.numericCoordinates=numericCoordinates_;model.lengthReference=lengthReference_;const double number=model.distanceValue(text());if(number<minimum_||number>maximum_)throw std::invalid_argument("坐标或距离系数超出输入范围。");return number;}
    if(expressions_){const auto number=Expression::parse(text()).constantValue();if(number<minimum_||number>maximum_)throw std::invalid_argument("数值超出输入范围。");return number;}
    bool ok = false;
    const double number = validator_->locale().toDouble(text(), &ok);
    if (!ok || !hasAcceptableInput() || !std::isfinite(number))
        throw std::invalid_argument("invalid numeric input");
    return number;
}
void NumberEdit::enableExpressions(const QString& initial){
    expressions_=true;geometry_=false;setValidator(nullptr);setInputMethodHints(Qt::ImhNone);setMaxLength(512);
    setPlaceholderText("如 F、-q 或 q*a^2");setText(initial);setCursorPosition(0);
}
void NumberEdit::enableGeometry(const QString&parameter,bool numeric,double reference){
    const double prior=value();lengthParameter_=parameter;enableExpressions(text());geometry_=true;
    numericCoordinates_=numeric;lengthReference_=reference;
    setPlaceholderText(numeric?"输入实际米数":QString("如 %1、2*%1、4*%1").arg(parameter));setValue(prior);
}
QString NumberEdit::expressionError()const{
    if(!expressions_)return {};
    if(geometry_){try{value();}catch(const std::exception&e){return QString::fromUtf8(e.what());}return {};}
    try{auto e=Expression::parse(text());if(e.variables().contains("s"))return "s 保留为内力图的局部距离，请改用其他参数名。";
        if(e.isConstant()&&(e.constantValue()<minimum_||e.constantValue()>maximum_))return "数值须在 ±10⁹ 范围内。";
    }catch(const std::exception&e){return QString::fromUtf8(e.what());}return {};
}

void NumberEdit::setValue(double number) {
    if (!std::isfinite(number)) throw std::invalid_argument("non-finite number");
    const auto rounded=std::clamp(roundValue(number),minimum_,maximum_);
    if(geometry_){Model model;model.setLengthParameter(lengthParameter_);model.numericCoordinates=numericCoordinates_;model.lengthReference=lengthReference_;setText(model.distanceInput(std::clamp(number,minimum_,maximum_)));}
    else setText(displayValue(rounded));
    setCursorPosition(0);
}

void NumberEdit::setRange(double minimum, double maximum) {
    bool ok = false;
    double previous=0;try{previous=value();ok=true;}catch(const std::exception&){}
    minimum_ = roundValue(minimum);
    maximum_ = std::max(minimum_, roundValue(maximum));
    validator_->setRange(minimum_, maximum_, 7);
    setValue(ok ? previous : minimum_);
}

void NumberEdit::setMaximum(double maximum) { setRange(minimum_, maximum); }

QList<NumberEdit*> NumberEdit::findAll(QWidget* parent) {
    QList<NumberEdit*> fields;
    // Use ordinary C++ type checks: this class adds no signals or properties
    // that require generated Qt meta-object code.
    for (auto* editor : parent->findChildren<QLineEdit*>())
        if (auto* field = dynamic_cast<NumberEdit*>(editor)) fields.push_back(field);
    return fields;
}
