#include "displayformat.h"
#include <QSettings>
#include <algorithm>
#include <cmath>
#include <array>
#include <charconv>

namespace {
int places=6;
bool fractions=true;
}
int DisplayFormat::decimals(){return places;}
bool DisplayFormat::preferFractions(){return fractions;}
void DisplayFormat::setOptions(int value,bool prefer){places=std::clamp(value,0,12);fractions=prefer;}
QString DisplayFormat::number(double value){
    if(!std::isfinite(value))return QString::number(value);
    if(value==0)return "0";
    if(std::abs(value)<1e-6)return QString::number(value,'g',std::max(1,places+1));
    if(std::abs(value)>=1e12)return QString::number(value,'g',std::max(1,places+1));
    auto text=QString::number(value,'f',places);
    if(text.contains('.')){while(text.endsWith('0'))text.chop(1);if(text.endsWith('.'))text.chop(1);}
    // Preserve genuine tiny nonzero quantities instead of claiming they vanish.
    if(text=="0"||text=="-0")return "0";
    return text;
}
QString DisplayFormat::coefficient(double value){
    const auto text=number(value);if(value==0||text!="0")return text;
    auto scientific=QString::number(value,'e',places);const int at=scientific.indexOf('e');auto mantissa=scientific.left(at);
    if(mantissa.contains('.')){while(mantissa.endsWith('0'))mantissa.chop(1);if(mantissa.endsWith('.'))mantissa.chop(1);}
    return mantissa+scientific.mid(at);
}
QString DisplayFormat::input(double value){
    std::array<char,128> buffer{};const auto converted=std::to_chars(buffer.data(),buffer.data()+buffer.size(),value,std::chars_format::general);
    return converted.ec==std::errc()?QString::fromLatin1(buffer.data(),int(converted.ptr-buffer.data())):QString::number(value,'g',17);
}
void DisplayFormat::load(){QSettings settings;setOptions(settings.value("display/decimals",6).toInt(),settings.value("display/fractions",true).toBool());}
void DisplayFormat::save(){QSettings settings;settings.setValue("display/decimals",places);settings.setValue("display/fractions",fractions);}
void DisplayFormat::initializeDecimalMode(){QSettings settings;if(!settings.value("display/decimalDefaultV0160",false).toBool()){setOptions(decimals(),false);save();settings.setValue("display/decimalDefaultV0160",true);}}
