#pragma once

#include <array>
#include <cstddef>
#include <span>

namespace ue5parse {

std::array<std::byte, 32> hashBlake2b256(std::span<const std::byte> data);

}
