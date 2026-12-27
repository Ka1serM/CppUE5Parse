#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoComponentCluster.h"
#include "Test.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;

class ByteWriter {
public:
    template <class T>
    ByteWriter& write(T value) {
        const std::size_t offset = bytes.size();
        bytes.resize(offset + sizeof(T));
        std::memcpy(bytes.data() + offset, &value, sizeof(T));
        return *this;
    }
    ByteWriter& writeString(const char* text) {
        const std::size_t size = std::strlen(text) + 1;
        write(static_cast<std::int32_t>(size));
        const std::size_t offset = bytes.size();
        bytes.resize(offset + size);
        std::memcpy(bytes.data() + offset, text, size);
        return *this;
    }
    ByteWriter& pad(std::size_t count) {
        bytes.resize(bytes.size() + count);
        return *this;
    }

    std::vector<std::byte> bytes;
};

std::vector<std::byte> makeHashItems(std::int32_t elementSize) {
    ByteWriter writer;
    writer.write(elementSize).write(std::int32_t(2));
    for (std::int32_t item = 1; item <= 2; item++) {
        const std::size_t start = writer.bytes.size();
        writer.write(std::int64_t(item)).write(std::int64_t(-item)).write(std::int64_t(7)).write(std::int32_t(3)).pad(4).write(item * 10);
        if (elementSize > 40)
            writer.write(1.0f).write(2.0f).write(3.0f).write(4.0f).write(5.0f).write(6.0f);
        if (elementSize > 64)
            writer.write(0.5f).write(1.5f);
        writer.pad(start + std::size_t(elementSize) - writer.bytes.size());
    }
    return writer.bytes;
}

}

TEST(spatialHashItemsHaveTheSizeOfTheirEngine) {
    const struct {
        EGame game;
        std::int32_t size;
    } layouts[] = {{EGame::GAME_UE5_6, 40}, {EGame::GAME_UE5_8, 64}, {EGame::GAME_UE5_9, 64}, {EGame::GAME_UE6_0, 72}};
    for (const auto& layout : layouts) {
        const std::vector<std::byte> bytes = makeHashItems(layout.size);
        rt::FMemoryReaderView Ar(bytes);
        Ar.SetGame(layout.game);
        rt::TArray<rt::FCompressedSpatialHashItem> Items;
        rt::BulkSerialize(Ar, Items);
        CHECK(!Ar.IsError());
        CHECK(Ar.AtEnd());
        REQUIRE(Items.Num() == 2);
        CHECK(Items[1].Coord.X == 2);
        CHECK(Items[1].Coord.Y == -2);
        CHECK(Items[1].Level == 3);
        CHECK(Items[1].NumInstances == 20);
        CHECK(Items[1].ExplicitBoundsMax.Z == (layout.size > 40 ? 6.0f : 0.0f));
        CHECK(Items[1].MinMaxInstanceScale.Y == (layout.size > 64 ? 1.5f : 0.0f));
    }
}

TEST(spatialHashItemsOfAnotherEngineFail) {
    const std::vector<std::byte> bytes = makeHashItems(64);
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(EGame::GAME_UE6_0);
    rt::TArray<rt::FCompressedSpatialHashItem> Items;
    rt::BulkSerialize(Ar, Items);
    CHECK(Ar.IsError());
}

TEST(fastGeoClusterReadsTheComponentListsOfItsEngine) {
    const struct {
        EGame game;
        std::size_t lists;
    } layouts[] = {{EGame::GAME_SilverPalace, 2}, {EGame::GAME_WutheringWaves, 1}, {EGame::GAME_Splitgate2, 3}, {EGame::GAME_UE5_6, 4},
                   {EGame::GAME_UE5_7, 5},        {EGame::GAME_UE5_8, 9},          {EGame::GAME_UE6_0, 9}};
    for (const auto& layout : layouts) {
        ByteWriter writer;
        writer.writeString("Cluster").write(std::int32_t(5)).pad(layout.lists * sizeof(std::int32_t));
        rt::FMemoryReaderView Ar(writer.bytes);
        Ar.SetGame(layout.game);
        rt::FFastGeoComponentCluster Cluster;
        Ar << Cluster;
        CHECK(!Ar.IsError());
        CHECK(Ar.AtEnd());
        CHECK(Cluster.Name == rt::FString("Cluster"));
        CHECK(Cluster.ComponentClusterIndex == 5);
    }
}
