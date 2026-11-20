#include "Conversion/Shaders/EngineShaderParameterLayouts.h"

#include <algorithm>
#include <iterator>

namespace ue5parse::conversion {
namespace {

#include "Conversion/Shaders/EngineShaderParameterLayouts.inc"

}

const EngineShaderParameterLayouts* getEngineShaderParameterLayouts(const EGame game) {
    const auto newer = std::ranges::upper_bound(Releases, game, {}, &EngineShaderParameterLayouts::game);
    if (newer == std::begin(Releases))
        return nullptr;
    return &*std::prev(newer);
}

std::span<const ShaderResourceGap> getShaderResourceGaps(const EGame game) {
    //! THE FINALS inserts 14 resources before the translucent pass's lighting volumes and 12 before the opaque pass's eye adaptation.
    static constexpr ShaderResourceGap theFinals[] = {{"TranslucentBasePass", "TranslucencyLightingVolumeAmbientInner", 14},
                                                      {"OpaqueBasePass", "EyeAdaptationBuffer", 12}};
    if (game == EGame::GAME_TheFinals)
        return theFinals;
    return {};
}

}
