#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

namespace dd::dsp
{

struct SyncDivision
{
    const char* label;
    double beatsPerCycle; // Duration of 1 full LFO cycle in quarter-note beats
};

// 18 rhythmic divisions ordered from slowest to fastest so turning RATE clockwise speeds up.
inline constexpr std::array<SyncDivision, 18> kSyncDivisions {{
    { "1/1.",  6.0            },
    { "1/1",   4.0            },
    { "1/2.",  3.0            },
    { "1/1T",  8.0 / 3.0      },
    { "1/2",   2.0            },
    { "1/4.",  1.5            },
    { "1/2T",  4.0 / 3.0      },
    { "1/4",   1.0            },
    { "1/8.",  0.75           },
    { "1/4T",  2.0 / 3.0      },
    { "1/8",   0.5            },
    { "1/16.", 0.375          },
    { "1/8T",  1.0 / 3.0      },
    { "1/16",  0.25           },
    { "1/32.", 0.1875         },
    { "1/16T", 1.0 / 6.0      },
    { "1/32",  0.125          },
    { "1/32T", 1.0 / 12.0     },
}};

inline constexpr int kDefaultSyncIndex = 7; // "1/4"

inline const SyncDivision& getSyncDivision(int index) noexcept
{
    const auto clamped = std::clamp(index, 0, static_cast<int>(kSyncDivisions.size()) - 1);
    return kSyncDivisions[static_cast<std::size_t>(clamped)];
}

inline double syncBeatsToHz(double bpm, double beatsPerCycle) noexcept
{
    const double safeBpm = std::clamp(bpm, 20.0, 400.0);
    const double safeBeats = std::max(beatsPerCycle, 1.0e-4);
    return (safeBpm / 60.0) / safeBeats;
}

inline double syncIndexToHz(double bpm, int index) noexcept
{
    return syncBeatsToHz(bpm, getSyncDivision(index).beatsPerCycle);
}

} // namespace dd::dsp
