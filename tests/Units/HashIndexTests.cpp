#include <array>
#include <cstdint>
#include <optional>

#include "CppUE5Parse/Core/HashIndex.h"
#include "Test.h"

using ue5parse::HashIndex;

TEST(hashIndexFindsNothingWhenItIsEmpty) {
    HashIndex index;
    CHECK(!index.find(0, [](std::uint32_t) { return true; }));
}

TEST(hashIndexKeepsKeysWithTheSameHashApart) {
    constexpr std::array<int, 4> keys{10, 20, 30, 40};
    constexpr std::uint64_t lastSlotHash = ~0ull;
    HashIndex index(keys.size());
    for (std::uint32_t i = 0; i < keys.size(); i++)
        CHECK(index.findOrAdd(lastSlotHash, i, [&](std::uint32_t other) { return keys[other] == keys[i]; }) == i);
    for (std::uint32_t i = 0; i < keys.size(); i++)
        CHECK(index.find(lastSlotHash, [&](std::uint32_t other) { return keys[other] == keys[i]; }) == std::optional(i));
    CHECK(!index.find(lastSlotHash, [](std::uint32_t) { return false; }));
}

TEST(hashIndexReturnsTheFirstValueOfAKeyAndLetsItChange) {
    HashIndex index(2);
    auto isSameKey = [](std::uint32_t) { return true; };
    index.findOrAdd(7, 1, isSameKey);
    std::uint32_t& kept = index.findOrAdd(7, 2, isSameKey);
    CHECK(kept == 1);
    kept = 3;
    CHECK(index.find(7, isSameKey) == std::optional(3u));
}
