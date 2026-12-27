#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Engine/Plugins/Experimental/Animation/RelativeIKOp/Source/RelativeBodyAnimInfo/RelativeBodyAnimAttributes.h"
#include "Test.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;

template <std::size_t Size>
std::array<std::byte, Size * 4> toBytes(const std::array<std::uint32_t, Size>& words) {
    std::array<std::byte, Size * 4> bytes;
    std::memcpy(bytes.data(), words.data(), bytes.size());
    return bytes;
}

}

TEST(relativeBodyFrameDataReadsTheCompactLayout) {
    const auto bytes = toBytes(std::array<std::uint32_t, 4>{1, 0x3F800000, 0x40000000, 0x40400000});
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(EGame::GAME_UE6_0);
    Ar.SetUnversioned(true);
    rt::FRelativeBodyFrameData Data;
    CHECK(Data.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    REQUIRE(Data.LocalPairPts.Num() == 1);
    CHECK(Data.LocalPairPts[0].Z == 3.0f);
}

TEST(relativeBodyGraphDataReadsTheCompactLayout) {
    std::array<std::byte, 29> bytes{};
    bytes[0] = std::byte(42);
    bytes[8] = std::byte(1);
    bytes[12] = std::byte(2);
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(EGame::GAME_UE6_0);
    Ar.SetUnversioned(true);
    rt::FRelativeBodyGraphData Data;
    CHECK(Data.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Data.UID == 42);
    CHECK(Data.Nodes.Num() == 0);
    REQUIRE(Data.Edges.Num() == 1);
    CHECK(Data.Edges[0].ConstraintType == rt::ERelativeBodyNodeConstraintType::InPlane);
}

TEST(relativeBodyDataWithoutItsVersionIsTagged) {
    const std::array<std::byte, 4> bytes{};
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(EGame::GAME_UE5_9);
    Ar.SetUnversioned(false);
    rt::FRelativeBodyFrameData Frame;
    rt::FRelativeBodyGraphData Graph;
    CHECK(!Frame.Serialize(Ar));
    CHECK(!Graph.Serialize(Ar));
    CHECK(Ar.Tell() == 0);
}
