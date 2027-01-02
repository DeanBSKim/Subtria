#pragma once

#include "dsp/Parameters.h"

#include <array>
#include <cstddef>

namespace subtria::dsp
{

// Read-only factory preset registry targeting the common preamp engine.
// Future presets (e.g., Grain, Wood) are added purely as data entries here.
struct FactoryPreset
{
    const char* id = "";
    const char* name = "";
    ToneParameters tone{};
};

inline constexpr std::size_t kInitPresetIndex = 0u;
inline constexpr std::size_t kSilkPresetIndex = 1u;

inline constexpr std::array<FactoryPreset, 2> kFactoryPresets{{
    FactoryPreset{
        "init",
        "Init",
        ToneParameters{} // All neutral defaults
    },
    FactoryPreset{
        "silk",
        "Silk",
        ToneParameters{
            /*drive=*/0.32f,
            /*blend=*/0.45f,
            /*punch=*/0.30f,
            /*harmonics=*/0.55f,
            /*touch=*/0.65f,
            /*lowProtectHz=*/140.0f,
            /*bassDb=*/1.5f,
            /*contourDb=*/-1.5f,
            /*trebleDb=*/2.0f,
            /*midFreqHz=*/420.0f,
            /*midQ=*/1.1f,
            /*presetLevelDb=*/0.0f
        }
    }
}};

inline const FactoryPreset* findFactoryPresetById(const char* id) noexcept
{
    if (id == nullptr)
        return nullptr;

    for (const auto& preset : kFactoryPresets)
    {
        const char* a = preset.id;
        const char* b = id;
        while (*a != '\0' && *a == *b)
        {
            ++a;
            ++b;
        }
        if (*a == '\0' && *b == '\0')
            return &preset;
    }
    return nullptr;
}

} // namespace subtria::dsp
