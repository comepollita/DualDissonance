#pragma once

#include <algorithm>
#include <cmath>

namespace dd::dsp
{

struct MixGains
{
    float dry;
    float down;
    float up;
    float norm;
};

// Static parameter-driven equal-power gain compensation.
// Keeps DRY permanently audible and prevents loudness jumps when adding DOWN / UP voices,
// with zero pumping and zero aggressive limiting (preserves full guitar pick dynamics).
inline MixGains computeNormalizedGains(double downMix01, double upMix01, double masterMix01) noexcept
{
    const double d = std::clamp(downMix01, 0.0, 1.0);
    const double u = std::clamp(upMix01, 0.0, 1.0);
    const double m = std::clamp(masterMix01, 0.0, 1.0);

    const double gDown = d * m;
    const double gUp   = u * m;
    const double norm  = 1.0 / std::sqrt(1.0 + gDown * gDown + gUp * gUp);

    return {
        static_cast<float>(norm),
        static_cast<float>(gDown * norm),
        static_cast<float>(gUp   * norm),
        static_cast<float>(norm)
    };
}

} // namespace dd::dsp
