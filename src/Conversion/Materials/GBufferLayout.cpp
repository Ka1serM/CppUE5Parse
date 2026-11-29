#include "Conversion/Materials/GBufferLayout.h"

#include <algorithm>
#include <iterator>

namespace ue5parse::conversion {
namespace {

constexpr GBufferChannel sceneColor{0, 0};
constexpr GBufferChannel gbufferA{1, 0};
constexpr GBufferChannel metallic{2, 0};
constexpr GBufferChannel specular{2, 1};
constexpr GBufferChannel gbufferC{3, 0};
constexpr GBufferChannel gbufferDRoughness{4, 0};
constexpr GBufferChannel gbufferBRoughness{2, 2};
constexpr GBufferChannel lightingModel{1, 3};
constexpr GBufferChannel shadingModel{2, 3};

//! SUBSURFACE and PREINTEGRATED_SKIN.
constexpr std::uint32_t subsurface42[] = {2, 3};
//! 4.5 adds SUBSURFACE_PROFILE.
constexpr std::uint32_t subsurface45[] = {2, 3, 5};
//! 4.7 adds TWOSIDED_FOLIAGE.
constexpr std::uint32_t subsurface47[] = {2, 3, 5, 6};

constexpr GBufferLayout releases[] = {
    //! 4.0 has no sRGB GBufferC and writes the base color as sqrt(BaseColor); GBufferA.a holds LightingModelId / 3.
    {EGame::GAME_UE4_0, sceneColor, gbufferA, gbufferC, BaseColorEncoding::Gamma2, metallic, specular, gbufferDRoughness, lightingModel, 3.0f, {}},
    {EGame::GAME_UE4_1, sceneColor, gbufferA, gbufferC, BaseColorEncoding::Linear, metallic, specular, gbufferDRoughness, lightingModel, 3.0f, {}},
    //! From 4.2 to 4.7 GBufferB.r holds the opacity of a subsurface material instead of its metallic.
    {EGame::GAME_UE4_2, sceneColor, gbufferA, gbufferC, BaseColorEncoding::Linear, metallic, specular, gbufferDRoughness, lightingModel, 3.0f, subsurface42},
    //! 4.3 moves the shading model to GBufferB.a as ShadingModelID / 255.
    {EGame::GAME_UE4_3, sceneColor, gbufferA, gbufferC, BaseColorEncoding::Linear, metallic, specular, gbufferDRoughness, shadingModel, 255.0f, subsurface42},
    {EGame::GAME_UE4_5, sceneColor, gbufferA, gbufferC, BaseColorEncoding::Linear, metallic, specular, gbufferDRoughness, shadingModel, 255.0f, subsurface45},
    {EGame::GAME_UE4_7, sceneColor, gbufferA, gbufferC, BaseColorEncoding::Linear, metallic, specular, gbufferDRoughness, shadingModel, 255.0f, subsurface47},
    //! From 4.8 to 5.9 the base pass without Substrate writes the same legacy GBuffer, with the roughness in GBufferB.b.
    {EGame::GAME_UE4_8, sceneColor, gbufferA, gbufferC, BaseColorEncoding::Linear, metallic, specular, gbufferBRoughness, shadingModel, 255.0f, {}},
};

}

std::uint32_t GBufferLayout::targetCount() const {
    return 1 + std::max({sceneColor.target, normal.target, baseColor.target, metallic.target, specular.target, roughness.target, shadingModel.target});
}

const GBufferLayout& getGBufferLayout(const EGame game) {
    const auto newer = std::ranges::upper_bound(releases, game, {}, &GBufferLayout::game);
    return *std::prev(newer);
}

}
