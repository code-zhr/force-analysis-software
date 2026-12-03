#pragma once
#include <QString>
#include <QStringList>
#include <QMap>
#include <QSet>
#include <map>

// A polynomial/Laurent polynomial in named parameters, including the optional
// positive common geometry scale. Reference geometry coefficients stay numeric.
// Coefficients come from the numeric geometry equilibrium solve.
class Expression {
public:
    struct Monomial {
        std::map<QString,int> powers;
        bool operator<(const Monomial& other) const { return powers<other.powers; }
        bool operator==(const Monomial& other) const { return powers==other.powers; }
    };
    using Terms=std::map<Monomial,long double>;
    Expression(double constant=0);
    static Expression parse(const QString& text);
    static Expression variable(const QString& name);
    static Expression term(const Monomial& monomial,long double coefficient=1);
    bool isZero() const { return terms_.empty(); }
    bool isConstant() const;
    double constantValue() const;
    double evaluate(const QMap<QString,double>& values) const;
    double referenceSign() const;
    QStringList variables() const;
    QString text() const;
    // Full precision for editable fields and internal expression reconstruction.
    QString inputText() const;
    const Terms& terms() const { return terms_; }
    Expression power(int exponent) const;
    Expression substituted(const QString& name,double value) const;
    Expression renamedVariable(const QString& oldName,const QString& newName) const;
    Expression operator-() const;
    friend Expression operator+(const Expression& a,const Expression& b);
    friend Expression operator-(const Expression& a,const Expression& b){return a+(-b);}
    friend Expression operator*(const Expression& a,const Expression& b);
    friend Expression operator/(const Expression& a,const Expression& b);
private:
    Terms terms_;
    QSet<QString> nonzero_;
    void add(const Monomial& monomial,long double coefficient);
    QString render(bool display) const;
};
