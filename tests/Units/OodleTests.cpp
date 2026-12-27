#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "CppUE5Parse/Compress/Decompressor.h"
#include "Test.h"

using namespace ue5parse;

namespace {

using Bytes = std::vector<std::uint8_t>;

void append(Bytes& out, std::span<const std::uint8_t> bytes) {
    out.insert(out.end(), bytes.begin(), bytes.end());
}

void repeat(Bytes& out, std::size_t offset, std::size_t length) {
    for (std::size_t i = 0; i < length; i++)
        out.push_back(out[out.size() - offset]);
}

Bytes makeLiterals(std::size_t count) {
    Bytes bytes(count);
    std::uint32_t state = 1;
    for (std::uint8_t& byte : bytes) {
        state = state * 1103515245u + 12345u;
        byte = static_cast<std::uint8_t>(state >> 16);
    }
    return bytes;
}

void appendQuantum(Bytes& stream, std::span<const std::uint8_t> tokens) {
    const std::size_t size = tokens.size() - 1;
    stream.push_back(static_cast<std::uint8_t>(size >> 8));
    stream.push_back(static_cast<std::uint8_t>(size));
    append(stream, tokens);
}

bool decodes(const Bytes& stream, const Bytes& expected) {
    const Codecs codecs;
    std::vector<std::byte> output(expected.size());
    const Result<void> decoded = codecs.find("Oodle")->decompress(std::as_bytes(std::span(stream)), output);
    return decoded && std::ranges::equal(output, std::as_bytes(std::span(expected)));
}

}

TEST(oodleReadsEveryLengthFormOfLzb16) {
    const Bytes literals = makeLiterals(300);
    Bytes raw = literals;
    Bytes tokens{0x0F, 0xC1, 300 - 15 - 256};
    append(tokens, literals);

    tokens.back() = literals.back();
    tokens[0] = 0x3F;
    append(tokens, std::array<std::uint8_t, 2>{0x2C, 0x01});
    repeat(raw, 300, 7);

    append(tokens, std::array<std::uint8_t, 2>{0xF0, 0x84 | 0x10});
    repeat(raw, 4, 6);

    append(tokens, std::array<std::uint8_t, 4>{0xF1, 0xAA, 0xF9, 0x0C});
    raw.push_back(0xAA);
    repeat(raw, 1, 31);

    append(tokens, std::array<std::uint8_t, 4>{0xF0, 0x05, 0x10, 0x00});
    repeat(raw, 16, 24);

    append(tokens, std::array<std::uint8_t, 6>{0xF0, 0x7F, 0x08, 0x00, 0xC1, 0x89});
    repeat(raw, 8, 146 + 0x189);

    append(tokens, std::array<std::uint8_t, 3>{0x09, 0x55, 0x66});
    append(raw, std::array<std::uint8_t, 2>{0x55, 0x66});

    Bytes stream{0x8C, 0x02};
    appendQuantum(stream, tokens);
    CHECK(decodes(stream, raw));

    stream.pop_back();
    CHECK(!decodes(stream, raw));
}

TEST(oodleReadsStoredAndFilledLzb16Quanta) {
    constexpr std::size_t quantumSize = 0x4000;
    Bytes raw = makeLiterals(quantumSize);
    Bytes stream{0x8C, 0x02, 0xBF, 0xFF};
    append(stream, raw);
    append(stream, std::array<std::uint8_t, 3>{0x7F, 0xFF, 0x11});
    raw.resize(2 * quantumSize, 0x11);
    appendQuantum(stream, std::array<std::uint8_t, 4>{0x01, 0x22, 0x00, 0x00});
    CHECK(!decodes(stream, raw));
    stream.resize(stream.size() - 6);
    CHECK(decodes(stream, raw));

    Bytes uncompressed{0xCC, 0x02};
    append(uncompressed, raw);
    CHECK(decodes(uncompressed, raw));
}
