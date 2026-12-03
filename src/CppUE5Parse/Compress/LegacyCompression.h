#pragma once

#include <cstddef>
#include <span>

#include "CppUE5Parse/Compress/Decompressor.h"
#include "CppUE5Parse/Core/Result.h"

namespace ue5parse {

//! Reads the block table that the UE3 FArchive::SerializeCompressed writes and fills the start of output.
Result<void> decompressLegacyBlocks(std::span<const std::byte> input, std::span<std::byte> output, const Decompressor& decompressor);

}
