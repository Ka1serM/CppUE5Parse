#include "CppUE5Parse/GameTypes/HonorOfKingsWorld/HonorOfKingsWorldTangents.h"

#include <cmath>

namespace ue5parse {

DecodedTangents decodeQTangent(std::array<float, 4> quaternion) {
    float orientation = quaternion[3] < 0.0f ? -1.0f : 1.0f;
    quaternion[3] = std::abs(quaternion[3]);
    float length = std::sqrt(quaternion[0] * quaternion[0] + quaternion[1] * quaternion[1] + quaternion[2] * quaternion[2] + quaternion[3] * quaternion[3]);
    if (length > 1e-8f)
        for (float& component : quaternion)
            component /= length;
    auto [x, y, z, w] = quaternion;
    DecodedTangents tangents;
    tangents.tangentX = {1.0f - 2.0f * (y * y + z * z), 2.0f * (x * y + w * z), 2.0f * (x * z - w * y), 0.0f};
    tangents.tangentZ = {2.0f * (x * z + w * y), 2.0f * (y * z - w * x), 1.0f - 2.0f * (x * x + y * y), orientation};
    return tangents;
}

}
