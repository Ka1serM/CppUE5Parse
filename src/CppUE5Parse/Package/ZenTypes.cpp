#include "CppUE5Parse/Package/ZenTypes.h"

#include <city.h>

#include "CppUE5Parse/Core/Text.h"

namespace ue5parse {

namespace {

constexpr std::size_t maxNameLength = 1024;

struct NameEntryHeader {
    std::uint8_t high;
    std::uint8_t low;

    bool isWide() const { return (high & 0x80) != 0; }
    std::size_t getByteCount() const {
        std::size_t length = (std::size_t(high & 0x7F) << 8) | low;
        return isWide() ? length * 2 : length;
    }
};

FName makeNameEntry(std::span<const std::byte> bytes, bool wide, Arena& storage) {
    std::string_view text = StringView(bytes, wide).toUtf8(storage);
    return FName(text, hashName(text), 0);
}

}

FPackageId FPackageId::fromName(std::string_view packageName) {
    //! Lowercase UTF-16 as TCHAR on the Windows cooker; non-ASCII bytes widen as Latin-1.
    char16_t wide[maxNameLength];
    std::size_t length = packageName.size() < maxNameLength ? packageName.size() : maxNameLength;
    for (std::size_t i = 0; i < length; i++) {
        unsigned char c = static_cast<unsigned char>(packageName[i]);
        wide[i] = static_cast<char16_t>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    return FPackageId{CityHash64(reinterpret_cast<const char*>(wide), length * sizeof(char16_t))};
}

Result<std::vector<FName>> readNameBatch(ByteReader& reader, Arena& storage) {
    std::vector<FName> names;
    std::uint32_t count = reader.read<std::uint32_t>();
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    if (count == 0)
        return names;
    std::uint32_t stringBytes = reader.read<std::uint32_t>();
    reader.skip(8);
    if (!reader.hasFailed() && count > reader.getRemaining() / 10)
        return fail(ErrorCode::ReadPastEnd, "readNameBatch.count");
    reader.skip(std::size_t(count) * 8);
    std::span<const std::byte> headers = reader.readBytes(std::size_t(count) * 2);
    std::span<const std::byte> strings = reader.readBytes(stringBytes);
    if (reader.hasFailed())
        return std::unexpected(reader.getError());

    names.reserve(count);
    std::size_t position = 0;
    for (std::uint32_t i = 0; i < count; i++) {
        const NameEntryHeader header{static_cast<std::uint8_t>(headers[i * 2]), static_cast<std::uint8_t>(headers[i * 2 + 1])};
        const std::size_t bytes = header.getByteCount();
        if (bytes > strings.size() - position)
            return fail(ErrorCode::InvalidData, "readNameBatch.strings");
        names.push_back(makeNameEntry(strings.subspan(position, bytes), header.isWide(), storage));
        position += bytes;
    }
    return names;
}

Result<std::vector<FName>> readUE4NameBatch(std::span<const std::byte> bytes, std::size_t hashesSize, Arena& storage) {
    //! The first hash is the version of the hash algorithm.
    const std::size_t count = hashesSize < 8 ? 0 : hashesSize / 8 - 1;
    if (count > bytes.size() / sizeof(NameEntryHeader))
        return fail(ErrorCode::ReadPastEnd, "readUE4NameBatch.count");
    std::vector<FName> names;
    names.reserve(count);
    ByteReader reader{bytes};
    for (std::size_t i = 0; i < count; i++) {
        const NameEntryHeader header = reader.read<NameEntryHeader>();
        if (header.isWide())
            reader.align(2);
        const std::span<const std::byte> text = reader.readBytes(header.getByteCount());
        if (reader.hasFailed())
            return std::unexpected(reader.getError());
        names.push_back(makeNameEntry(text, header.isWide(), storage));
    }
    return names;
}

FName makeName(std::span<const FName> names, std::uint32_t index, std::uint32_t number) {
    if (index >= names.size())
        return FName();
    const FName& base = names[index];
    return FName(base.getText(), base.getHash(), number);
}

}
