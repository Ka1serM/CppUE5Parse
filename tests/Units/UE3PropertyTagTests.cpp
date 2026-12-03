#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

#include "Engine/Source/Runtime/Core/Serialization/Archive.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/PropertyTag.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Test.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;

class Writer {
public:
    template <typename T>
    void put(T value) {
        std::size_t at = bytes.size();
        bytes.resize(at + sizeof(T));
        std::memcpy(bytes.data() + at, &value, sizeof(T));
    }

    void string(std::string_view text) {
        put<std::int32_t>(static_cast<std::int32_t>(text.size() + 1));
        for (char c : text)
            put(c);
        put('\0');
    }

    std::vector<std::byte> bytes;
};

class NameArchive : public rt::FMemoryReaderView {
public:
    using rt::FMemoryReaderView::FMemoryReaderView;
    using rt::FMemoryReaderView::operator<<;

    rt::FArchive& operator<<(rt::FName& Value) override {
        rt::FString Text;
        *this << Text;
        Value = rt::MakeName(Text);
        return *this;
    }
};

struct ReadTag {
    rt::FPropertyTag tag;
    std::int64_t end = 0;
    bool error = false;
};

ReadTag readTag(const std::vector<std::byte>& bytes, std::int32_t version) {
    NameArchive ar(bytes);
    ar.SetGame(EGame::GAME_UE3_0);
    ar.SetUEVer(ue5parse::FPackageFileVersion{0, 0, version});
    ReadTag result;
    ar << result.tag;
    result.end = ar.Tell();
    result.error = ar.IsError();
    return result;
}

std::vector<std::byte> writeTag(std::string_view type, std::int32_t size) {
    Writer out;
    out.string("Value");
    out.string(type);
    out.put(size);
    out.put<std::int32_t>(0);
    return out.bytes;
}

}

TEST(ue3BoolTagsStoreTheirValueByVersion) {
    std::vector<std::byte> old = writeTag("BoolProperty", 0);
    Writer oldValue;
    oldValue.put<std::int32_t>(1);
    old.insert(old.end(), oldValue.bytes.begin(), oldValue.bytes.end());
    ReadTag oldTag = readTag(old, 600);
    CHECK(!oldTag.error);
    CHECK(oldTag.tag.BoolVal == 1);
    CHECK(oldTag.end == static_cast<std::int64_t>(old.size()));

    std::vector<std::byte> optimized = writeTag("BoolProperty", 0);
    optimized.push_back(std::byte{1});
    ReadTag optimizedTag = readTag(optimized, 845);
    CHECK(!optimizedTag.error);
    CHECK(optimizedTag.tag.BoolVal == 1);
    CHECK(optimizedTag.end == static_cast<std::int64_t>(optimized.size()));
}

TEST(ue3ByteTagsStoreTheirEnumSinceVersion633) {
    std::vector<std::byte> old = writeTag("ByteProperty", 1);
    ReadTag oldTag = readTag(old, 600);
    CHECK(!oldTag.error);
    CHECK(oldTag.end == static_cast<std::int64_t>(old.size()));

    std::vector<std::byte> withEnum = writeTag("ByteProperty", 1);
    Writer enumName;
    enumName.string("ETestEnum");
    withEnum.insert(withEnum.end(), enumName.bytes.begin(), enumName.bytes.end());
    ReadTag enumTag = readTag(withEnum, 845);
    CHECK(!enumTag.error);
    CHECK(enumTag.end == static_cast<std::int64_t>(withEnum.size()));
}
