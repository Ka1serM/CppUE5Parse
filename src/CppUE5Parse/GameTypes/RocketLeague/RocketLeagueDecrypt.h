#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "CppUE5Parse/Core/Result.h"

namespace ue5parse {

//! Decrypts the name, import and export tables of a Rocket League package in place with the key whose result has a valid checksum.
Result<void> decryptRocketLeaguePackage(std::span<std::byte> data, std::int64_t checksumOffset, std::int64_t checksumSize);

}
