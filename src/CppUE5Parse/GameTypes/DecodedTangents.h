#pragma once

#include <array>

namespace ue5parse {

struct DecodedTangents {
    std::array<float, 4> tangentX{};
    std::array<float, 4> tangentZ{};
};

}
