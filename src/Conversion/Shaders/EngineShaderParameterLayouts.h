#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "CppUE5Parse/Core/Versions.h"

namespace ue5parse::conversion {

struct ShaderParameterLayoutMember {
    std::string_view name;
    std::uint32_t offset = 0;
};

struct ShaderParameterBufferLayout {
    std::span<const ShaderParameterLayoutMember> members;
    std::span<const std::string_view> resources;
};

struct EngineUniformBuffer {
    std::string_view name;
    std::string_view structName;
    ShaderParameterBufferLayout layout;
};

struct EngineShaderParameterLayouts {
    EGame game;
    std::span<const EngineUniformBuffer> buffers;
    std::span<const ShaderParameterLayoutMember> primitiveRecord;
};

const EngineShaderParameterLayouts* getEngineShaderParameterLayouts(EGame game);

//! Resources a game added to an engine uniform buffer: `count` unnamed entries come before the resource named `before`.
struct ShaderResourceGap {
    std::string_view buffer;
    std::string_view before;
    std::uint32_t count = 0;
};

std::span<const ShaderResourceGap> getShaderResourceGaps(EGame game);

}
