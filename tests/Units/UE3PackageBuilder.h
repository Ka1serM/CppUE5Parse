#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "CppUE5Parse/Core/Versions.h"
#include "CppUE5Parse/Provider/FileProvider.h"
#include "CppUE5Parse/IO/FileSource.h"

namespace ue3test {

class Writer {
public:
    template <typename T>
    void put(T value) {
        std::size_t at = bytes.size();
        bytes.resize(at + sizeof(T));
        std::memcpy(bytes.data() + at, &value, sizeof(T));
    }

    void zeros(std::size_t count) { bytes.resize(bytes.size() + count); }

    void append(std::span<const std::byte> data) { bytes.insert(bytes.end(), data.begin(), data.end()); }

    void string(std::string_view text) {
        put<std::int32_t>(static_cast<std::int32_t>(text.size() + 1));
        for (char c : text)
            put(c);
        put('\0');
    }

    template <typename T>
    void patch(std::size_t at, T value) {
        std::memcpy(bytes.data() + at, &value, sizeof(T));
    }

    std::size_t size() const { return bytes.size(); }

    std::vector<std::byte> bytes;
};

class MemorySource final : public ue5parse::FileSource {
public:
    MemorySource(std::string name, std::vector<std::byte> bytes) : name(std::move(name)), bytes(std::move(bytes)) {}

    std::string_view getName() const noexcept override { return name; }
    std::uint64_t getSize() const noexcept override { return bytes.size(); }
    ue5parse::Result<void> read(std::uint64_t offset, std::span<std::byte> buffer) const noexcept override {
        if (offset > bytes.size() || buffer.size() > bytes.size() - offset)
            return ue5parse::fail(ue5parse::ErrorCode::ReadPastEnd, "MemorySource.read", offset);
        std::memcpy(buffer.data(), bytes.data() + offset, buffer.size());
        return {};
    }

private:
    std::string name;
    std::vector<std::byte> bytes;
};

//! A cooked UE3 package of the stock layout with the names, imports and exports that a test adds.
class PackageBuilder {
public:
    explicit PackageBuilder(std::int32_t version = 845) : version(version) { name("None"); }

    std::int32_t getVersion() const { return version; }

    std::int32_t name(std::string_view text) {
        for (std::size_t index = 0; index < names.size(); index++)
            if (names[index] == text)
                return static_cast<std::int32_t>(index);
        names.emplace_back(text);
        return static_cast<std::int32_t>(names.size() - 1);
    }

    void putName(Writer& out, std::string_view text) {
        out.put(name(text));
        out.put<std::int32_t>(0);
    }

    std::int32_t addImport(std::string_view classPackage, std::string_view className, std::int32_t outer, std::string_view objectName) {
        imports.push_back({name(classPackage), name(className), outer, name(objectName)});
        return -static_cast<std::int32_t>(imports.size());
    }

    std::int32_t addClass(std::string_view package, std::string_view className) {
        std::int32_t outer = findImport(package);
        if (outer == 0)
            outer = addImport("Core", "Package", 0, package);
        return addImport("Core", "Class", outer, className);
    }

    std::int32_t addExport(std::int32_t classIndex, std::int32_t outer, std::string_view objectName, std::uint64_t flags = 0) {
        exports.push_back({classIndex, outer, name(objectName), flags, {}});
        return static_cast<std::int32_t>(exports.size());
    }

    void setExportData(std::int32_t exportIndex, std::vector<std::byte> data) { exports[static_cast<std::size_t>(exportIndex - 1)].data = std::move(data); }

    std::vector<std::byte> build() const {
        Writer out;
        out.put<std::uint32_t>(0x9E2A83C1);
        out.put<std::int32_t>(version);
        const std::size_t totalHeaderSizeAt = out.size();
        out.put<std::int32_t>(0);
        out.string("None");
        out.put<std::uint32_t>(0x8);
        out.put<std::int32_t>(static_cast<std::int32_t>(names.size()));
        const std::size_t nameOffsetAt = out.size();
        out.put<std::int32_t>(0);
        out.put<std::int32_t>(static_cast<std::int32_t>(exports.size()));
        const std::size_t exportOffsetAt = out.size();
        out.put<std::int32_t>(0);
        out.put<std::int32_t>(static_cast<std::int32_t>(imports.size()));
        const std::size_t importOffsetAt = out.size();
        out.put<std::int32_t>(0);
        if (version >= 415)
            out.zeros(4);
        if (version >= 623)
            out.zeros(12);
        if (version >= 584)
            out.zeros(4);
        out.zeros(16);
        out.put<std::int32_t>(1);
        out.zeros(version > 322 ? 12 : 8);
        out.zeros(8);
        out.put<std::uint32_t>(0);
        out.put<std::int32_t>(0);
        out.zeros(4);
        if (version >= 516) {
            out.put<std::int32_t>(1);
            out.string("Extra");
        }
        if (version >= 767) {
            out.put<std::int32_t>(1);
            out.zeros(20);
            out.put<std::int32_t>(1);
            out.zeros(4);
        }
        out.patch(nameOffsetAt, static_cast<std::int32_t>(out.size()));
        for (const std::string& text : names) {
            out.string(text);
            out.put<std::uint64_t>(0);
        }
        out.patch(importOffsetAt, static_cast<std::int32_t>(out.size()));
        for (const Import& entry : imports) {
            out.put(entry.classPackage);
            out.put<std::int32_t>(0);
            out.put(entry.className);
            out.put<std::int32_t>(0);
            out.put(entry.outer);
            out.put(entry.objectName);
            out.put<std::int32_t>(0);
        }
        out.patch(exportOffsetAt, static_cast<std::int32_t>(out.size()));
        std::vector<std::size_t> serialOffsets;
        for (const Export& entry : exports) {
            out.put(entry.classIndex);
            out.put<std::int32_t>(0);
            out.put(entry.outer);
            out.put(entry.objectName);
            out.put<std::int32_t>(0);
            out.put<std::int32_t>(0);
            out.put(entry.flags);
            out.put(static_cast<std::int32_t>(entry.data.size()));
            serialOffsets.push_back(out.size());
            out.put<std::int32_t>(0);
            if (version >= 178 && version < 543)
                out.put<std::int32_t>(0);
            out.zeros(4);
            out.put<std::int32_t>(0);
            out.zeros(16);
            out.zeros(4);
        }
        out.patch(totalHeaderSizeAt, static_cast<std::int32_t>(out.size()));
        for (std::size_t index = 0; index < exports.size(); index++) {
            out.patch(serialOffsets[index], static_cast<std::int32_t>(out.size()));
            out.append(exports[index].data);
        }
        return out.bytes;
    }

private:
    struct Import {
        std::int32_t classPackage;
        std::int32_t className;
        std::int32_t outer;
        std::int32_t objectName;
    };

    struct Export {
        std::int32_t classIndex;
        std::int32_t outer;
        std::int32_t objectName;
        std::uint64_t flags;
        std::vector<std::byte> data;
    };

    std::int32_t findImport(std::string_view objectName) const {
        for (std::size_t index = 0; index < imports.size(); index++)
            if (names[static_cast<std::size_t>(imports[index].objectName)] == objectName)
                return -static_cast<std::int32_t>(index + 1);
        return 0;
    }

    std::int32_t version;
    std::vector<std::string> names;
    std::vector<Import> imports;
    std::vector<Export> exports;
};

//! Writes the object header and the tagged properties of a UE3 object.
class ObjectWriter {
public:
    explicit ObjectWriter(PackageBuilder& package) : package(package) { out.put<std::int32_t>(-1); }

    void intProperty(std::string_view name, std::int32_t value) {
        tag(name, "IntProperty", sizeof(value));
        out.put(value);
    }

    void floatProperty(std::string_view name, float value) {
        tag(name, "FloatProperty", sizeof(value));
        out.put(value);
    }

    void nameProperty(std::string_view name, std::string_view value) {
        tag(name, "NameProperty", 8);
        package.putName(out, value);
    }

    void objectProperty(std::string_view name, std::int32_t value) {
        tag(name, "ObjectProperty", sizeof(value));
        out.put(value);
    }

    void enumProperty(std::string_view name, std::string_view enumName, std::string_view value) {
        tag(name, "ByteProperty", 8);
        package.putName(out, enumName);
        package.putName(out, value);
    }

    void boolProperty(std::string_view name, bool value) {
        tag(name, "BoolProperty", 0);
        out.put<std::uint8_t>(value ? 1 : 0);
    }

    void structProperty(std::string_view name, std::string_view structName, std::span<const std::byte> value) {
        tag(name, "StructProperty", static_cast<std::int32_t>(value.size()));
        package.putName(out, structName);
        out.append(value);
    }

    Writer& end() {
        package.putName(out, "None");
        return out;
    }

private:
    void tag(std::string_view name, std::string_view type, std::int32_t size) {
        package.putName(out, name);
        package.putName(out, type);
        out.put(size);
        out.put<std::int32_t>(0);
    }

    PackageBuilder& package;
    Writer out;
};

//! The UE3 header of bulk data whose payload follows it in the export.
inline void putInlineBulkData(Writer& out, std::uint32_t flags, std::span<const std::byte> payload, std::int32_t elementCount) {
    out.put(flags);
    out.put(elementCount);
    out.put(static_cast<std::int32_t>(payload.size()));
    out.put<std::int32_t>(0);
    out.append(payload);
}

inline std::uint32_t adler32(std::span<const std::byte> data) {
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (std::byte value : data) {
        a = (a + static_cast<std::uint8_t>(value)) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

//! A Zlib stream with one stored block, as UE3 SerializeCompressed writes it with one block.
inline std::vector<std::byte> writeCompressedBlocks(std::span<const std::byte> data) {
    Writer zlib;
    zlib.put<std::uint8_t>(0x78);
    zlib.put<std::uint8_t>(0x01);
    zlib.put<std::uint8_t>(0x01);
    zlib.put(static_cast<std::uint16_t>(data.size()));
    zlib.put(static_cast<std::uint16_t>(~data.size()));
    zlib.append(data);
    std::uint32_t checksum = adler32(data);
    for (int shift = 24; shift >= 0; shift -= 8)
        zlib.put(static_cast<std::uint8_t>(checksum >> shift));
    Writer out;
    out.put<std::uint32_t>(0x9E2A83C1);
    out.put<std::uint32_t>(131072);
    out.put(static_cast<std::uint32_t>(zlib.size()));
    out.put(static_cast<std::uint32_t>(data.size()));
    out.put(static_cast<std::uint32_t>(zlib.size()));
    out.put(static_cast<std::uint32_t>(data.size()));
    out.append(zlib.bytes);
    return out.bytes;
}

inline std::unique_ptr<ue5parse::FileProvider> mountFiles(ue5parse::EGame game, std::vector<std::pair<std::string, std::vector<std::byte>>> files) {
    ue5parse::MountOptions options;
    options.game = game;
    for (auto& [fileName, bytes] : files)
        options.archives.push_back(std::make_unique<MemorySource>(fileName, std::move(bytes)));
    auto mounted = ue5parse::mount(std::move(options));
    if (!mounted)
        return nullptr;
    return std::make_unique<ue5parse::FileProvider>(std::move(*mounted));
}

}
