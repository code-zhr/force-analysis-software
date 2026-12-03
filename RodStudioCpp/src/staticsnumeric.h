#pragma once
#include <cmath>
#include <limits>

namespace StaticsNumeric {
// Geometry and solved forces enter as doubles. Cancellation in a local-axis
// dot/cross product can leave a few ulps even for an exactly axial force.
// Use a relative rounding bound, with no absolute force/moment cutoff: a
// genuine small load with small operands must keep its actual magnitude.
inline long double sumProducts(long double a,long double b){
    const auto value=a+b;
    const auto bound=8*std::numeric_limits<double>::epsilon()*(std::abs(a)+std::abs(b));
    return std::abs(value)<=bound?0:value;
}
}
