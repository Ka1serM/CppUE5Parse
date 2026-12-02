#pragma once

#include <cstddef>
#include <span>

namespace ue5parse {

//! Sleepless Wilds writes 0x14 as the second byte of the Oodle block header where Oodle expects 0x0C.
inline void fixSleeplessWildsOodleHeader(std::span<std::byte> block) {
    if (block.size() >= 2 && block[0] == std::byte{0x8C} && block[1] == std::byte{0x14})
        block[1] = std::byte{0x0C};
}

}
