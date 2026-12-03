#pragma once
#include "Math/Color.h"
#include <array>

inline std::array<double, 4> ToCoreColor(FLinearColor Color)
{
    auto Encode = [](double V) { return V <= .0031308 ? V * 12.92 : 1.055 * FMath::Pow(V, 1.0 / 2.4) - .055; };
    return {Encode(Color.R), Encode(Color.G), Encode(Color.B), Color.A};
}
template<class T = double> inline FLinearColor FromCoreColor(const std::array<T, 4>& Color)
{
    auto Decode = [](double V) { return V <= .04045 ? V / 12.92 : FMath::Pow((V + .055) / 1.055, 2.4); };
    return FLinearColor(Decode(Color[0]), Decode(Color[1]), Decode(Color[2]), Color[3]);
}
