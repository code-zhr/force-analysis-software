#pragma once
#include <QString>

// Presentation only. Never feed these rounded strings back into a solver or save.
class DisplayFormat {
public:
    static int decimals();
    static bool preferFractions();
    static void setOptions(int decimals,bool preferFractions);
    static QString number(double value);
    static QString coefficient(double value);
    static QString input(double value);
    static void load();
    static void save();
    static void initializeDecimalMode();
};
