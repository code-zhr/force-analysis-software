#include "expression.h"
#include "displayformat.h"
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
[[noreturn]] void fail(const QString& message){throw std::invalid_argument(message.toUtf8().constData());}
constexpr int maxTerms=256,maxPower=64;
QString coefficient(long double value,bool display){
    if(value==0)return "0";
    return display?DisplayFormat::coefficient(double(value)):DisplayFormat::input(double(value));
}
QPair<long long,long long> fraction(long double value,long long maxDenominator){
    // Only recognize a close, simple rational; retain small genuine values.
    if(value<1e-9L||value>1e9L)return {0,0};
    long double x=value;long long h0=0,h1=1,k0=1,k1=0;
    for(int i=0;i<24;++i){
        const auto whole=std::floor(x);
        if(whole>1000000000)return {0,0};
        const auto a=static_cast<long long>(whole);
        if(a&&((h1>(1000000000000LL-h0)/a)||(k1>(maxDenominator-k0)/a)))break;
        const auto h=a*h1+h0,k=a*k1+k0;
        if(k<=0||k>maxDenominator)break;
        if(std::abs(value-static_cast<long double>(h)/k)<=2e-13L*value)return {h,k};
        const auto rest=x-whole;if(rest==0)break;
        h0=h1;h1=h;k0=k1;k1=k;x=1/rest;
    }
    return {0,0};
}
class Parser {
public:
    explicit Parser(QString text):text_(std::move(text)){
        text_.replace(QChar(0x00d7),'*');text_.replace(QChar(0x00f7),'/');text_.replace(QChar(0x2212),'-');
        text_.replace(QChar(0x00b2),"^2");text_.replace(QChar(0x00b3),"^3");text_.replace("**","^");
        if(text_.size()>512)fail("表达式最多 512 个字符。");
    }
    Expression parse(){auto result=sum();spaces();if(pos_!=text_.size())error("无法识别的符号");return result;}
private:
    QString text_;int pos_=0,depth_=0;
    void spaces(){while(pos_<text_.size()&&text_[pos_].isSpace())++pos_;}
    QChar peek(){spaces();return pos_<text_.size()?text_[pos_]:QChar();}
    bool take(QChar c){if(peek()==c){++pos_;return true;}return false;}
    [[noreturn]] void error(const QString& message){fail(message+QString("（第 %1 个字符附近）。").arg(pos_+1));}
    static bool letter(QChar c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';}
    static bool digit(QChar c){return c>='0'&&c<='9';}
    Expression sum(){auto value=product();while(true){if(take('+'))value=value+product();else if(take('-'))value=value-product();else return value;}}
    Expression product(){
        auto value=unary();while(true){if(take('*'))value=value*unary();else if(take('/'))value=value/unary();
            else if(peek()=='('||letter(peek()))value=value*unary();else return value;}
    }
    Expression unary(){if(++depth_>40)error("括号或正负号嵌套过深");Expression value;
        if(take('+'))value=unary();else if(take('-'))value=-unary();else value=power();--depth_;return value;}
    Expression power(){
        auto value=primary();if(take('^')){
            bool bracket=take('('),negative=take('-');if(!negative)take('+');spaces();const int begin=pos_;
            while(digit(peek()))++pos_;
            if(begin==pos_)error("指数须为整数");
            bool ok=false;const auto exponent=text_.mid(begin,pos_-begin).trimmed().toInt(&ok);
            if(!ok||exponent>8)error("输入指数须在 -8 到 8 之间");
            if(bracket&&!take(')'))error("指数缺少右括号");
            value=value.power(negative?-exponent:exponent);
        }return value;
    }
    Expression primary(){
        if(take('(')){auto value=sum();if(!take(')'))error("缺少右括号");return value;}
        spaces();const int begin=pos_;
        if(letter(peek())){
            ++pos_;while(pos_<text_.size()&&(letter(text_[pos_])||digit(text_[pos_])))++pos_;
            auto name=text_.mid(begin,pos_-begin);
            if(name.size()>24||QStringList{"nan","inf","infinity"}.contains(name.toLower()))error("参数名称无效");
            if(peek()=='('&&QStringList{"sqrt","sin","cos","tan","exp","log","ln","abs"}.contains(name))error("暂不支持函数，请使用加减乘除和整数次幂");
            return Expression::variable(name);
        }
        if(digit(peek())||peek()=='.'){
            while(pos_<text_.size()&&(digit(text_[pos_])||text_[pos_]=='.'))++pos_;
            if(pos_<text_.size()&&(text_[pos_]=='e'||text_[pos_]=='E')){
                const int saved=pos_++;if(pos_<text_.size()&&(text_[pos_]=='+'||text_[pos_]=='-'))++pos_;
                const int first=pos_;while(pos_<text_.size()&&digit(text_[pos_]))++pos_;if(first==pos_)pos_=saved;
            }
            bool ok=false;double number=text_.mid(begin,pos_-begin).toDouble(&ok);if(!ok||!std::isfinite(number))error("数值无效");return Expression(number);
        }error("请输入数值、参数或括号");
    }
};
}
Expression::Expression(double value){if(!std::isfinite(value))fail("表达式含非有限数值。");if(value!=0)terms_[{}]=value;}
Expression Expression::parse(const QString& text){if(text.trimmed().isEmpty())fail("表达式不能为空。");return Parser(text).parse();}
Expression Expression::variable(const QString& name){Monomial m;m.powers[name]=1;return term(m);}
Expression Expression::term(const Monomial& monomial,long double value){Expression e;e.add(monomial,value);return e;}
void Expression::add(const Monomial&m,long double value){
    if(value==0)return;
    if(!std::isfinite(value)||std::abs(value)>1e200L)fail("表达式系数过大。");
    const auto prior=terms_.find(m);const long double before=prior==terms_.end()?0:prior->second;
    const long double sum=before+value;
    if(!std::isfinite(sum))fail("表达式系数超出范围。");
    // Relative cancellation never truncates a small term added to zero.
    if(sum==0||(before!=0&&std::abs(sum)<2e-15L*(std::abs(before)+std::abs(value))))terms_.erase(m);
    else terms_[m]=sum;
    if(terms_.size()>maxTerms)fail("表达式展开后过长，请减少乘方或参数项数。");
}
bool Expression::isConstant()const{return nonzero_.isEmpty()&&(terms_.empty()||(terms_.size()==1&&terms_.begin()->first.powers.empty()));}
double Expression::constantValue()const{if(!isConstant())fail("表达式含未知量，尚不能作为数值使用。");return terms_.empty()?0:double(terms_.begin()->second);}
QStringList Expression::variables()const{QSet<QString> names=nonzero_;for(const auto&t:terms_)for(const auto&p:t.first.powers)names.insert(p.first);auto out=names.values();out.sort();return out;}
double Expression::evaluate(const QMap<QString,double>& values)const{
    for(const auto&name:nonzero_)if(!values.contains(name)||!std::isfinite(values[name])||values[name]==0)fail("分母参数 "+name+" 须赋值且不能为 0。");
    long double result=0;
    for(const auto&t:terms_){long double term=t.second;for(const auto&p:t.first.powers){
        if(!values.contains(p.first)||!std::isfinite(values[p.first]))fail("请为参数 "+p.first+" 输入有效数值。");
        if(values[p.first]==0&&p.second<0)fail("参数 "+p.first+" 位于分母，不能代入 0。");
        term*=std::pow(static_cast<long double>(values[p.first]),p.second);
    }result+=term;}
    if(!std::isfinite(double(result)))fail("代入结果超出有限数值范围。");
    return double(result);
}
double Expression::referenceSign()const{if(isZero())return 0;return terms_.begin()->second<0?-1:1;}
Expression operator+(const Expression&a,const Expression&b){Expression out=a;out.nonzero_.unite(b.nonzero_);for(const auto&t:b.terms_)out.add(t.first,t.second);return out;}
Expression Expression::operator-()const{Expression out;out.nonzero_=nonzero_;for(const auto&t:terms_)out.add(t.first,-t.second);return out;}
Expression operator*(const Expression&a,const Expression&b){Expression out;
    out.nonzero_=a.nonzero_;out.nonzero_.unite(b.nonzero_);
    for(const auto&x:a.terms_)for(const auto&y:b.terms_){auto mono=x.first;for(const auto&p:y.first.powers){auto&exponent=mono.powers[p.first];exponent+=p.second;if(std::abs(exponent)>maxPower)fail("展开后的指数过大。");if(exponent==0)mono.powers.erase(p.first);}out.add(mono,x.second*y.second);}
    return out;
}
Expression operator/(const Expression&a,const Expression&b){
    if(b.terms_.size()!=1)fail(b.isZero()?"表达式不能除以 0。":"分母请使用单项式，例如 2、a 或 2*a；暂不支持 a+b 这样的分母。");
    const auto&t=*b.terms_.begin();Expression::Monomial inverse;for(const auto&p:t.first.powers)inverse.powers[p.first]=-p.second;
    auto result=a*Expression::term(inverse,1/t.second);result.nonzero_.unite(b.nonzero_);for(const auto&p:t.first.powers)result.nonzero_.insert(p.first);return result;
}
Expression Expression::power(int exponent)const{
    if(exponent==0){if(isZero())fail("0 的 0 次方未定义。");Expression result(1);result.nonzero_=nonzero_;return result;}
    if(exponent<0)return Expression(1)/power(-exponent);
    Expression out(1),base=*this;while(exponent){if(exponent&1)out=out*base;exponent/=2;if(exponent)base=base*base;}return out;
}
QString Expression::text()const{return render(true);}
QString Expression::inputText()const{return render(false);}
QString Expression::render(bool display)const{
    if(terms_.empty())return "0";
    QString out;
    for(const auto&t:terms_){
        const bool negative=t.second<0;const auto value=std::abs(t.second);
        auto rational=(!display||DisplayFormat::preferFractions())?fraction(value,1000):QPair<long long,long long>{0,0};
        // Approximate rational recovery is for labels. Editable/internal text
        // only uses a fraction when it recreates the same stored double.
        if(!display&&rational.second&&double(value)!=double(rational.first)/double(rational.second))rational={0,0};
        QStringList numerator,denominator;
        if(rational.second){if(rational.first!=1||t.first.powers.empty())numerator<<QString::number(rational.first);if(rational.second!=1)denominator<<QString::number(rational.second);}
        else {const auto number=coefficient(value,display);if(number!="1"||t.first.powers.empty())numerator<<number;}
        for(const auto&p:t.first.powers){QString factor=p.first;const int exponent=std::abs(p.second);if(exponent!=1)factor+='^'+QString::number(exponent);(p.second>0?numerator:denominator)<<factor;}
        if(numerator.isEmpty())numerator<<"1";
        QString term=numerator.join('*');if(!denominator.isEmpty())term+='/'+(denominator.size()>1?'('+denominator.join('*')+')':denominator.first());
        out+=(out.isEmpty()?(negative?"-":""):(negative?" - ":" + "))+term;
    }return out;
}

Expression Expression::substituted(const QString&name,double value)const{
    if(!std::isfinite(value)||(nonzero_.contains(name)&&value==0))throw std::invalid_argument("参数替换违反非零条件。");
    Expression result;result.nonzero_=nonzero_;result.nonzero_.remove(name);
    for(const auto&entry:terms_){auto monomial=entry.first;auto coefficient=entry.second;const auto it=monomial.powers.find(name);
        if(it!=monomial.powers.end()){coefficient*=std::pow(static_cast<long double>(value),it->second);monomial.powers.erase(it);}
        result.add(monomial,coefficient);
    }
    return result;
}
Expression Expression::renamedVariable(const QString&oldName,const QString&newName)const{
    if(oldName==newName)return *this;
    Expression result;result.nonzero_=nonzero_;if(result.nonzero_.remove(oldName))result.nonzero_.insert(newName);
    for(const auto&entry:terms_){auto monomial=entry.first;auto it=monomial.powers.find(oldName);
        if(it!=monomial.powers.end()){const int power=it->second;monomial.powers.erase(it);monomial.powers[newName]+=power;if(monomial.powers[newName]==0)monomial.powers.erase(newName);}
        result.add(monomial,entry.second);
    }
    return result;
}
