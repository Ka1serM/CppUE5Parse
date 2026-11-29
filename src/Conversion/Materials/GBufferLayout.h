#pragma once

#include <cstdint>
#include <span>

#include "CppUE5Parse/Core/Versions.h"

namespace ue5parse::conversion {

struct GBufferChannel {
    std::uint32_t target = 0;
    std::uint32_t component = 0;
};

enum class BaseColorEncoding : std::uint8_t { Linear, Gamma2 };

struct GBufferLayout {
    EGame game;
    GBufferChannel sceneColor;
    GBufferChannel normal;
    GBufferChannel baseColor;
    BaseColorEncoding baseColorEncoding;
    GBufferChannel metallic;
    GBufferChannel specular;
    GBufferChannel roughness;
    GBufferChannel shadingModel;
    float shadingModelScale;
    //! The shading models for which the metallic channel holds the subsurface opacity.
    std::span<const std::uint32_t> subsurfaceModels;

    std::uint32_t targetCount() const;
};

const GBufferLayout& getGBufferLayout(EGame game);

}
