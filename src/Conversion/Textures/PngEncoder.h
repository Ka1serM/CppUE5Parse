#pragma once

#include <cstddef>
#include <vector>

#include "Conversion/Error.h"
#include "Conversion/Textures/TextureDecoder.h"

namespace ue5parse::conversion {

ConversionResult<std::vector<std::byte>> encodePng(const DecodedImage& image, int slice);

}
