#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "CppUE5Parse/Core/Result.h"

namespace ue5parse {

//! Delta Force keeps the entries of an empty string table in a .ustbin file, a series of zlib chunks with the table header of UE 4.
Result<std::vector<std::byte>> decompressDeltaForceStringTable(std::span<const std::byte> file);

}
