#include "CppUE5Parse/GameTypes/CinderCity/CinderCityArchive.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <optional>

#include <libdeflate.h>

#include "CppUE5Parse/Core/ByteReader.h"
#include "CppUE5Parse/Crypto/Blake2b.h"

namespace ue5parse {

namespace {

constexpr std::size_t headerSize = 48;
constexpr std::size_t saltSize = 16;
constexpr std::string_view magic = "CFZXC201";
constexpr std::string_view password = "e4ef6426d041bcc87f0087101c33b10b107c044301510c69fd76f6a7c00b1cde";

constexpr std::uint32_t endSignature = 0x06054B50;
constexpr std::uint32_t zip64EndSignature = 0x06064B50;
constexpr std::uint32_t zip64LocatorSignature = 0x07064B50;
constexpr std::uint32_t entrySignature = 0x02014B50;
constexpr std::uint32_t localSignature = 0x04034B50;
constexpr std::size_t endSize = 22;
constexpr std::size_t zip64EndSize = 56;
constexpr std::size_t zip64LocatorSize = 20;
constexpr std::size_t entrySize = 46;
constexpr std::size_t localSize = 30;
constexpr std::size_t maxCommentSize = 0xFFFF;
constexpr std::uint16_t zip64ExtraId = 1;
constexpr std::uint32_t inZip64 = 0xFFFFFFFF;
constexpr std::uint16_t storedMethod = 0;
constexpr std::uint16_t deflateMethod = 8;
//! Deflate makes data at most 1032 times larger.
constexpr std::uint64_t maxDeflateRatio = 1032;

std::optional<std::size_t> findEnd(std::span<const std::byte> tail) {
    for (std::size_t offset = tail.size() - endSize + 1; offset-- > 0;) {
        std::uint32_t signature;
        std::memcpy(&signature, tail.data() + offset, sizeof(signature));
        if (signature == endSignature)
            return offset;
    }
    return std::nullopt;
}

//! The zip64 field stores only the values that do not fit in the entry, always in this order.
void readZip64Extra(std::span<const std::byte> extra, CinderCityFile& file) {
    ByteReader reader{extra};
    while (reader.getRemaining() >= 4) {
        const std::uint16_t id = reader.read<std::uint16_t>();
        ByteReader field{reader.readBytes(reader.read<std::uint16_t>())};
        if (id != zip64ExtraId)
            continue;
        for (std::uint64_t* value : {&file.size, &file.compressedSize, &file.headerOffset})
            if (*value == inZip64)
                *value = field.read<std::uint64_t>();
    }
}

bool isSafePath(std::string_view path) {
    if (path.empty() || path.front() == '/' || path.back() == '/' || path.contains(':'))
        return false;
    while (!path.empty()) {
        const std::size_t end = std::min(path.find('/'), path.size());
        if (path.substr(0, end) == "..")
            return false;
        path.remove_prefix(std::min(end + 1, path.size()));
    }
    return true;
}

}

CinderCityArchive::CinderCityArchive(std::unique_ptr<FileSource> source, XChaCha20 cipher, const Decompressor& deflate)
    : source(std::move(source)), cipher(cipher), deflate(&deflate) {}

std::uint64_t CinderCityArchive::getSize() const {
    return source->getSize() - headerSize;
}

Result<void> CinderCityArchive::readDecrypted(std::uint64_t offset, std::span<std::byte> output) const {
    if (offset > getSize() || output.size() > getSize() - offset)
        return fail(ErrorCode::ReadPastEnd, "CinderCityArchive.read", offset);
    Result<void> read = source->read(offset + headerSize, output);
    if (!read)
        return read;
    cipher.apply(offset, output);
    return {};
}

Result<CinderCityArchive::DirectoryRange> CinderCityArchive::readZip64Directory(std::uint64_t endOffset) const {
    if (endOffset < zip64LocatorSize)
        return fail(ErrorCode::InvalidData, "CinderCityArchive.zip64Locator");
    std::array<std::byte, zip64LocatorSize> locatorBytes;
    Result<void> read = readDecrypted(endOffset - zip64LocatorSize, locatorBytes);
    if (!read)
        return std::unexpected(read.error());
    ByteReader locator{locatorBytes};
    if (locator.read<std::uint32_t>() != zip64LocatorSignature)
        return fail(ErrorCode::InvalidData, "CinderCityArchive.zip64Locator");
    locator.skip(4);
    std::array<std::byte, zip64EndSize> endBytes;
    read = readDecrypted(locator.read<std::uint64_t>(), endBytes);
    if (!read)
        return std::unexpected(read.error());
    ByteReader end{endBytes};
    if (end.read<std::uint32_t>() != zip64EndSignature)
        return fail(ErrorCode::InvalidData, "CinderCityArchive.zip64End");
    end.seek(32);
    DirectoryRange range;
    range.entryCount = end.read<std::uint64_t>();
    range.size = end.read<std::uint64_t>();
    range.offset = end.read<std::uint64_t>();
    return range;
}

Result<CinderCityArchive::DirectoryRange> CinderCityArchive::findDirectory() const {
    if (getSize() < endSize)
        return fail(ErrorCode::InvalidData, "CinderCityArchive.size");
    std::vector<std::byte> tail(std::min<std::uint64_t>(getSize(), endSize + maxCommentSize));
    const std::uint64_t tailOffset = getSize() - tail.size();
    Result<void> read = readDecrypted(tailOffset, tail);
    if (!read)
        return std::unexpected(read.error());
    const std::optional<std::size_t> end = findEnd(tail);
    if (!end)
        return fail(ErrorCode::InvalidData, "CinderCityArchive.end");
    ByteReader reader{tail};
    reader.seek(*end + 10);
    DirectoryRange range;
    range.entryCount = reader.read<std::uint16_t>();
    range.size = reader.read<std::uint32_t>();
    range.offset = reader.read<std::uint32_t>();
    if (range.entryCount == std::numeric_limits<std::uint16_t>::max() || range.size == inZip64 || range.offset == inZip64)
        return readZip64Directory(tailOffset + *end);
    return range;
}

Result<void> CinderCityArchive::readDirectory(Arena& storage) {
    const Result<DirectoryRange> range = findDirectory();
    if (!range)
        return std::unexpected(range.error());
    if (range->size > getSize() || range->entryCount > range->size / entrySize)
        return fail(ErrorCode::InvalidData, "CinderCityArchive.directorySize");
    std::vector<std::byte> bytes(range->size);
    Result<void> read = readDecrypted(range->offset, bytes);
    if (!read)
        return read;

    ByteReader reader{bytes};
    files.reserve(range->entryCount);
    std::string path;
    for (std::uint64_t i = 0; i < range->entryCount; i++) {
        if (reader.read<std::uint32_t>() != entrySignature)
            return fail(ErrorCode::InvalidData, "CinderCityArchive.entry", i);
        reader.skip(6);
        const std::uint16_t method = reader.read<std::uint16_t>();
        reader.skip(4);
        CinderCityFile file;
        file.compressed = method == deflateMethod;
        file.crc = reader.read<std::uint32_t>();
        file.compressedSize = reader.read<std::uint32_t>();
        file.size = reader.read<std::uint32_t>();
        const std::uint16_t nameSize = reader.read<std::uint16_t>();
        const std::uint16_t extraSize = reader.read<std::uint16_t>();
        const std::uint16_t commentSize = reader.read<std::uint16_t>();
        reader.skip(8);
        file.headerOffset = reader.read<std::uint32_t>();
        const std::span<const std::byte> name = reader.readBytes(nameSize);
        readZip64Extra(reader.readBytes(extraSize), file);
        reader.skip(commentSize);
        if (reader.hasFailed())
            return std::unexpected(reader.getError());
        path.assign(reinterpret_cast<const char*>(name.data()), name.size());
        std::ranges::replace(path, '\\', '/');
        if (!isSafePath(path))
            continue;
        if (method != storedMethod && method != deflateMethod)
            return fail(ErrorCode::UnknownCompression, "CinderCityArchive.method", i);
        if (file.compressedSize > getSize() || (file.compressed ? file.size / maxDeflateRatio > file.compressedSize : file.size != file.compressedSize))
            return fail(ErrorCode::InvalidData, "CinderCityArchive.fileSize", i);
        file.path = storage.copy(path);
        files.push_back(file);
    }
    return {};
}

std::string CinderCityArchive::getMountPoint() const {
    const std::string_view name = source->getName();
    const std::string_view stem = name.substr(0, name.rfind('.'));
    if (stem == "WorldMapMeta")
        return "Data/WorldMapMeta/";
    if (stem == "ConfigDataValheim")
        return "DataValheim/Config/";
    return std::string(stem).append("/");
}

//! The name and extra fields of the local header can have other sizes than those of the directory entry.
Result<std::uint64_t> CinderCityArchive::findData(const CinderCityFile& file) const {
    std::array<std::byte, localSize> bytes;
    Result<void> read = readDecrypted(file.headerOffset, bytes);
    if (!read)
        return std::unexpected(read.error());
    ByteReader reader{bytes};
    if (reader.read<std::uint32_t>() != localSignature)
        return fail(ErrorCode::InvalidData, "CinderCityArchive.localHeader");
    reader.seek(26);
    const std::uint16_t nameSize = reader.read<std::uint16_t>();
    const std::uint16_t extraSize = reader.read<std::uint16_t>();
    return file.headerOffset + localSize + nameSize + extraSize;
}

Result<void> CinderCityArchive::read(std::uint32_t file, std::uint64_t offset, std::span<std::byte> output, std::stop_token stop) const {
    const CinderCityFile& entry = files[file];
    if (offset > entry.size || output.size() > entry.size - offset)
        return fail(ErrorCode::ReadPastEnd, "CinderCityArchive.read");
    if (stop.stop_requested())
        return fail(ErrorCode::Cancelled, "CinderCityArchive.read");
    const Result<std::uint64_t> data = findData(entry);
    if (!data)
        return std::unexpected(data.error());
    if (!entry.compressed) {
        Result<void> read = readDecrypted(*data + offset, output);
        if (!read)
            return read;
        if (output.size() == entry.size && libdeflate_crc32(0, output.data(), output.size()) != entry.crc)
            return fail(ErrorCode::InvalidData, "CinderCityArchive.crc");
        return {};
    }
    std::vector<std::byte> input(entry.compressedSize + deflate->getInputSlack());
    Result<void> read = readDecrypted(*data, std::span(input).first(entry.compressedSize));
    if (!read)
        return read;
    std::vector<std::byte> decompressed(entry.size + deflate->getOutputSlack());
    Result<void> done = deflate->decompress(std::span(input).first(entry.compressedSize), std::span(decompressed).first(entry.size));
    if (!done)
        return done;
    if (libdeflate_crc32(0, decompressed.data(), entry.size) != entry.crc)
        return fail(ErrorCode::InvalidData, "CinderCityArchive.crc");
    std::ranges::copy(std::span(decompressed).subspan(offset, output.size()), output.begin());
    return {};
}

Result<std::unique_ptr<CinderCityArchive>> openCinderCityArchive(std::unique_ptr<FileSource> source, const Decompressor& deflate, Arena& storage) {
    std::array<std::byte, headerSize> header;
    Result<void> read = source->read(0, header);
    if (!read)
        return std::unexpected(read.error());
    if (std::memcmp(header.data(), magic.data(), magic.size()) != 0)
        return fail(ErrorCode::InvalidData, "openCinderCityArchive.magic");
    const std::span<const std::byte, headerSize> headerBytes(header);
    std::array<std::byte, password.size() + saltSize> secret;
    const auto saltStart = std::ranges::copy(std::as_bytes(std::span(password)), secret.begin()).out;
    std::ranges::copy(headerBytes.subspan<magic.size(), saltSize>(), saltStart);
    const XChaCha20 cipher(hashBlake2b256(secret), headerBytes.last<24>());
    auto archive = std::make_unique<CinderCityArchive>(std::move(source), cipher, deflate);
    Result<void> directory = archive->readDirectory(storage);
    if (!directory)
        return std::unexpected(directory.error());
    return archive;
}

}
