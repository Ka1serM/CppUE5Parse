#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ue5parse {

//! Arc System Works localized text is UTF-8 lines that alternate between a key and its text.
std::vector<std::pair<std::string, std::string>> decodeREDLocalizeText(std::span<const std::byte> bytes);

}
