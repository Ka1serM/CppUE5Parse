#pragma once

#include <array>

#include "CppUE5Parse/GameTypes/DecodedTangents.h"

namespace ue5parse {

//! Honor of Kings: World, Splitgate 2 and Empulse save the tangent basis as a quaternion whose W sign is the binormal sign.
DecodedTangents decodeQTangent(std::array<float, 4> quaternion);

}
