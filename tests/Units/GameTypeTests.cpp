#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "CppUE5Parse/GameTypes/AceCombat7/AceCombat7Decrypt.h"
#include "CppUE5Parse/GameTypes/ArenaBreakoutInfinite/ArenaBreakoutInfiniteAes.h"
#include "CppUE5Parse/GameTypes/FinalFantasy7Rebirth/FinalFantasy7RebirthMesh.h"
#include "CppUE5Parse/GameTypes/HonorOfKingsWorld/HonorOfKingsWorldTangents.h"
#include "CppUE5Parse/GameTypes/InZOI/InZOIPakInfo.h"
#include "CppUE5Parse/GameTypes/PropertyTypeGuesses.h"
#include "CppUE5Parse/GameTypes/RED/REDLocalizeText.h"
#include "CppUE5Parse/GameTypes/RocoKingdomWorld/RocoKingdomWorldMorphTarget.h"
#include "CppUE5Parse/GameTypes/SupermassiveGames/DarkPicturesMorphTarget.h"
#include "CppUE5Parse/Package/LegacyPackage.h"
#include "CppUE5Parse/Provider/FileProvider.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UnrealType.h"
#include "Engine/Source/Runtime/Engine/StaticParameterSet.h"
#include "Engine/Source/Runtime/RenderCore/ShaderCodeArchive.h"
#include "GameTypes/AceCombat8/LiveWorldData.h"
#include "GameTypes/ArenaBreakoutInfinite/MFLandscapeProxyMeshComponent.h"
#include "GameTypes/AshesOfCreation/AoCDBCReader.h"
#include "GameTypes/Brickadia/BrickStudGroup.h"
#include "GameTypes/Concord/PMTimelineEvent.h"
#include "GameTypes/DeadByDaylight/BhvrBarkNodeTemplate.h"
#include "GameTypes/DuneAwakening/DuneStructs.h"
#include "GameTypes/FinalFantasy7Rebirth/MemoryMappedAsset.h"
#include "GameTypes/GearsOfWarEDay/TCNamedParam.h"
#include "GameTypes/Lego2KDrive/LegoPartGeometry.h"
#include "GameTypes/LordOfMysteries/KGVariantValue.h"
#include "GameTypes/MarvelRivals/DecalChannels.h"
#include "GameTypes/MortalKombat1/MK1Structs.h"
#include "GameTypes/Nascar/IRMesh.h"
#include "GameTypes/OctopathTraveler/BinaryAsset.h"
#include "GameTypes/OuterWorlds2/PropertyDataWithObjects.h"
#include "GameTypes/Psychonauts2/P2Attribute.h"
#include "GameTypes/Solasta2/Solasta2Structs.h"
#include "GameTypes/StateOfDecay2/ItemsBitArray.h"
#include "GameTypes/Subnautica2/MercunaNavDataChunk.h"
#include "GameTypes/SupermassiveGames/ActorReference.h"
#include "GameTypes/TempestRising/OffsetCoords.h"
#include "GameTypes/TheLastCaretaker/VoyagePackedLocalTransform.h"
#include "GameTypes/UpinIpinUniverse/SUDSValue.h"
#include "Test.h"

namespace {

using ue5parse::ArenaBreakoutInfiniteFile;

std::vector<std::byte> pattern(std::size_t size, std::size_t multiplier, std::size_t offset) {
    std::vector<std::byte> bytes(size);
    for (std::size_t i = 0; i < size; i++)
        bytes[i] = static_cast<std::byte>(i * multiplier + offset);
    return bytes;
}

std::vector<std::byte> fromHex(std::string_view text) {
    std::vector<std::byte> bytes(text.size() / 2);
    for (std::size_t i = 0; i < bytes.size(); i++)
        bytes[i] = static_cast<std::byte>(std::stoi(std::string(text.substr(i * 2, 2)), nullptr, 16));
    return bytes;
}

void writeLittleEndian(std::vector<std::byte>& bytes, std::size_t offset, std::uint32_t value, std::size_t size) {
    for (std::size_t i = 0; i < size; i++)
        bytes[offset + i] = static_cast<std::byte>(value >> (i * 8));
}

void appendWords(std::vector<std::byte>& bytes, std::initializer_list<std::uint32_t> words) {
    for (std::uint32_t word : words)
        for (std::size_t i = 0; i < 4; i++)
            bytes.push_back(static_cast<std::byte>(word >> (i * 8)));
}

void appendHalves(std::vector<std::byte>& bytes, std::initializer_list<std::uint16_t> halves) {
    for (std::uint16_t half : halves) {
        bytes.push_back(static_cast<std::byte>(half));
        bytes.push_back(static_cast<std::byte>(half >> 8));
    }
}

bool deltaEquals(const ue5parse::DecodedMorphTargetDelta& delta, std::array<float, 3> position, std::array<float, 3> tangent, std::uint32_t index) {
    return delta.positionDelta == position && delta.tangentZDelta == tangent && delta.sourceIndex == index;
}

struct PackageVector {
    std::uint32_t magic;
    std::string_view expected;
};

//! Outputs of CUE4Parse ABIDecryption.AbiDecryptPackageSummary for 80 bytes of i * 11 + 5 with the magic and a 32 byte summary.
constexpr PackageVector packageVectors[] = {
    {0x03000337, "C1832A9EF9FFFFFF835CBBC0C0C5694EF69AA14E8C7681CB6C11055C2D7F431006B2B889D3278FB9BDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x03000338, "C1832A9EF9FFFFFFFAA73A8D26722D02BCA826810E8CF7FBB3A273E077C7F1DE7BD1BDEBCF103975BDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x03000339, "C1832A9EF9FFFFFF0F9A280F42CB4CAB5DC210335E91DA6378F0B595D1CF3778B62AC82519A97ACEBDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x0300033A, "C1832A9EF9FFFFFF28B25F72F6ED31AE709BEC5256824DEAD022CAE6DCDABCAA7F227174734BE695BDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x04000337, "C1832A9EF9FFFFFF835CBBC0C0C5694EF69AA14E8C7681CB6C11055C2D7F431006B2B889D3278FB9BDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x04000338, "C1832A9EF9FFFFFF98A43B3BB819778E7757DA87B3184D4BA1479A20D038F95C04108E2A7D422428BDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x04000339, "C1832A9EF9FFFFFF1FAB93D5B75BF1695C89EE5707B8572C2A4B0DACF4EC3C5EA48AB15B6E99928CBDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x0400033A, "C1832A9EF9FFFFFFBBE1DBDB3AAB1788713027294BCD5212B62A3ED6DE556D8C3154F21E3565DBCBBDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x0400033B, "C1832A9EF9FFFFFF52F14287AC0E916D351CC433D5A7090FC358CF18E419768462932C29C163CBCFBDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x0400033C, "C1832A9EF9FFFFFF738CC07F17B45691834AF672BECF1178DD7E6EDC6C84AAAFB962A1F6A5D70F7FBDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x00010003, "C1832A9EF9FFFFFFF5EAB7C1D60B77183F366125A271BBA334E490D1FBE5D94A75A3BF06398C82DBBDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x00010006, "C1832A9EF9FFFFFFEE7C4A905D79E2B9F84C859D0A9613EF091235D4620A0D914F08CC3BF6FA87D2BDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x00010009, "C1832A9EF9FFFFFF13C164055CA963E4F894A17881E5D43623C6A1C8960DB38B4678B3DCE723928EBDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
    {0x00010011, "C1832A9EF9FFFFFF6214C33DF0347A4825B113F2D77042095BAB4E75B400E1BFB7F34D28E936AE00BDC8D3DEE9F4FF0A15202B36414C57626D78838E99A4AFBAC5D0DBE6F1FC0"
                 "7121D28333E49545F6A"},
};

//! A test RSA key and the PKCS #1 v1.5 type 1 block of 200 bytes of i * 3 + 1 that its private key encrypts.
constexpr std::string_view inZOIPublicKey = "-----BEGIN PUBLIC KEY-----\n"
                                            "MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAxJumMnt9/9sNT/IqgRsl\n"
                                            "ncxlbersYThtGRXyy77GuLkDQhb+bcRfyuOBSDk2zby2mZVBGnVeeqgO/l6l/07V\n"
                                            "Fk6twcvCWrfLg/jFg3qXjMHTA1eC08JviynzBSu/FDkQrhEjLdtBD0bX9NAvrSQc\n"
                                            "194AQITwLI19FYyBNx1ayBtBhNLyOK3x7EJg+TkhDfPWyO4I7leFWcH6pCpCCnNr\n"
                                            "3I32zf/KPHzFjgjwFoJuSDZapYbbUTDUOcqDfDcoJVLQ6Soa5lQd9bdxSuGRFqnj\n"
                                            "x+UVP2qK/BdPCsKQ+ayQ+w0XuC+GhVxOZ+IlXDhFhVJksPymWwQc7VmUOsd5ya5f\n"
                                            "HwIDAQAB\n"
                                            "-----END PUBLIC KEY-----\n";
constexpr std::string_view inZOISignedFooter =
    "7F0EE5A8950D23A7438C999819E2D99B8B02F27725BA7CDF7D3730D600FA8C0ED627D63303775F3B588040EF905C81889FD2E5BDAE549C09806416DD20ED900C1F0E81D96A9348EE3CB9FB6870"
    "BF7CC00D1024783BBC0AB627EA90964CC2EAAF7491FFA6FC9AED25EC64BBA60106C7A94F35F762AEFC3D9C2E43B01CE86F19963B75E1309F2D4E7125AF9D3817A1B7CA9ED6582F93361B3F766C"
    "6FF1A0FF5C950779D510612C9DB9222A3FBA6E78CABBD5C9218787CFB8B56874ABF53CD3876A62DBB80D6CA69A576F0E0E6C29EB01E440A30A545EC89B7CBE24590F0D580A51B5D1B22CEC47DA"
    "9AE46ED26A9B8D6971D3EAFE417A49D3519F5FE31BB5E80F0E";

}

TEST(arenaBreakoutInfinitePackageSummaryMatchesCue4Parse) {
    for (const PackageVector& vector : packageVectors) {
        std::vector<std::byte> file = pattern(80, 11, 5);
        writeLittleEndian(file, 0, vector.magic, 4);
        writeLittleEndian(file, 6, 32, 2);
        CHECK(ue5parse::getArenaBreakoutInfiniteSummarySize(std::span<const std::byte, 8>(file.data(), 8)) == 40);
        REQUIRE(ue5parse::decryptArenaBreakoutInfinitePackage(file).has_value());
        CHECK(file == fromHex(vector.expected));
    }
}

TEST(arenaBreakoutInfiniteIniMatchesCue4Parse) {
    std::vector<std::byte> file = pattern(56, 5, 9);
    file[0] = std::byte{0x1B};
    file[2] = std::byte{0x55};
    file[3] = std::byte{0x41};
    writeLittleEndian(file, 4, 37, 4);
    CHECK(ue5parse::getArenaBreakoutInfiniteIniSize(std::span<const std::byte, 8>(file.data(), 8), file.size()) == 37);
    auto decrypted = ue5parse::decryptArenaBreakoutInfiniteIni(file, false);
    REQUIRE(decrypted.has_value());
    CHECK(*decrypted == fromHex("4AEB15D6C42ACA714746A7A161F6A8B1E7944CF5967DBB33D738A207D9DC8C3954BD4D8C7D"));
}

TEST(arenaBreakoutMobileIniMatchesCue4Parse) {
    constexpr std::pair<std::uint8_t, std::string_view> vectors[] = {
        {0x45, "2D486774283FD35D67E39A6D0CDFE135AF5805D2318DEA4C71D550A08A8C03AC8B22FDA569"},
        {0x46, "9564549A3E34D818278E73B263975F233815000661D05FB8B0C11BD6C4C85104CA92C97409"},
    };
    for (const auto& [version, expected] : vectors) {
        std::vector<std::byte> file = pattern(56, 5, 9);
        file[0] = std::byte{0x1B};
        file[2] = std::byte{0x55};
        file[3] = std::byte{version};
        writeLittleEndian(file, 4, 37, 4);
        auto decrypted = ue5parse::decryptArenaBreakoutInfiniteIni(file, true);
        REQUIRE(decrypted.has_value());
        CHECK(*decrypted == fromHex(expected));
        CHECK(!ue5parse::decryptArenaBreakoutInfiniteIni(file, false));
    }
    std::vector<std::byte> file = pattern(56, 5, 9);
    file[0] = std::byte{0x1B};
    file[2] = std::byte{0x55};
    file[3] = std::byte{0x41};
    CHECK(!ue5parse::decryptArenaBreakoutInfiniteIni(file, true));
}

TEST(arenaBreakoutMobileLuaMatchesCue4Parse) {
    std::vector<std::byte> file = fromHex("1B55414D016F0000000000006B6767000000000000000000000000000000006E872F114B0209148102AC6F6E6D866D73676DE3F46D7EFAFA7360"
                                          "5678676DB3E46D79296F776E836B861F021E010A7C6877656E74656F706E816E6F6F80826E738081821780848185303A2B38");
    REQUIRE(ue5parse::decryptArenaBreakoutInfiniteLua(file, true).has_value());
    CHECK(file
          == fromHex("1B4C7561540019930D0A1A0A04080878560000000000000000000000287740018740612E6C75618102AC0001028638010203C501020CC405060723010203AE01020830010"
                     "2068304867072696E7413070000000000000001810100008082010280818278808481855F454E56"));
}

TEST(arenaBreakoutMobileIndexInfoMatchesCue4Parse) {
    //! CUE4Parse swaps the two halves of the stored bytes before it decrypts them; these inputs are i * 7 + 3 after the swap.
    constexpr std::pair<std::uint8_t, std::string_view> vectors[] = {
        {0x87, "45F1D767837594BAA4A18DE550B0AC5B"},
        {0x88, "834E01A39D401C5B3A31AA21782130A2"},
        {0x89, "8F63016F94EEF2F0A980FD79841F07FF"},
        {0x8A, "DA174644E6A587AD8270F22300B6A4CD"},
    };
    for (const auto& [tag, expected] : vectors) {
        std::array<std::byte, 16> stored{};
        for (std::size_t i = 0; i < stored.size(); i++)
            stored[i] = static_cast<std::byte>(((i + 8) % 16) * 7 + 3);
        auto info = ue5parse::decryptArenaBreakoutMobileIndexInfo(stored, tag);
        REQUIRE(info.has_value());
        std::vector<std::byte> plain(16);
        std::memcpy(plain.data(), &info->offset, 8);
        std::memcpy(plain.data() + 8, &info->size, 8);
        CHECK(plain == fromHex(expected));
    }
    CHECK(!ue5parse::decryptArenaBreakoutMobileIndexInfo(std::array<std::byte, 16>{}, 0x8B));
}

TEST(arenaBreakoutInfiniteIndexInfoMatchesCue4Parse) {
    CHECK(static_cast<std::uint64_t>(ue5parse::decodeArenaBreakoutInfiniteIndexInfo(0x0123456789ABCDEF, 0xD3A512)) == 0x77609FAC1F01F6B2);
    CHECK(static_cast<std::uint64_t>(ue5parse::decodeArenaBreakoutInfiniteIndexInfo(0xFEDCBA9876543210, 0xB640093C)) == 0x889F6053566DA563);
}

TEST(arenaBreakoutInfiniteLuaMatchesCue4Parse) {
    std::vector<std::byte> file =
        fromHex("1B55414D0104070A0D101316191C1F2225282B2E3134373A3D404346494C4F52808080112233826D7D422025726501816B070C11161B20252A808080808080");
    REQUIRE(ue5parse::decryptArenaBreakoutInfiniteLua(file, false).has_value());
    CHECK(file == fromHex("1B4C7561546C19930D0A1A0A717477785600000000000000000000002877403A808080794A5B824C1234565201020381036F6366706E4F4A60808080808080"));
}

TEST(arenaBreakoutInfiniteFileKindFollowsExtension) {
    CHECK(ue5parse::getArenaBreakoutInfiniteFile("Game/Config/DefaultGame.INI") == ArenaBreakoutInfiniteFile::Ini);
    CHECK(ue5parse::getArenaBreakoutInfiniteFile("Game/Script/Main.lua") == ArenaBreakoutInfiniteFile::Lua);
    CHECK(ue5parse::getArenaBreakoutInfiniteFile("Game/Maps/Level.umap") == ArenaBreakoutInfiniteFile::Package);
    CHECK(ue5parse::getArenaBreakoutInfiniteFile("Game/Mesh.uexp") == ArenaBreakoutInfiniteFile::Other);
}

TEST(inZOIPakInfoDecryptsSignedFooter) {
    std::vector<std::byte> tail(300, std::byte{0xAA});
    for (std::size_t i = 0; i < 7; i++)
        tail[37 + i] = static_cast<std::byte>(0x10 + i);
    std::vector<std::byte> signature = fromHex(inZOISignedFooter);
    std::memcpy(tail.data() + 44, signature.data(), signature.size());
    REQUIRE(ue5parse::decryptInZOIPakInfo(tail, std::as_bytes(std::span(inZOIPublicKey))).has_value());
    for (std::size_t i = 0; i < 37; i++)
        CHECK(tail[i] == std::byte{0xAA});
    CHECK(std::memcmp(tail.data() + 44, signature.data(), 49) == 0);
    for (std::size_t i = 0; i < 7; i++)
        CHECK(tail[93 + i] == static_cast<std::byte>(0x10 + i));
    for (std::size_t i = 0; i < 200; i++)
        CHECK(tail[100 + i] == static_cast<std::byte>(i * 3 + 1));
}

TEST(inZOIPakInfoNeedsPublicKey) {
    std::vector<std::byte> tail(300, std::byte{0x01});
    CHECK(!ue5parse::decryptInZOIPakInfo(tail, {}).has_value());
    std::vector<std::byte> clear(300, std::byte{0});
    CHECK(ue5parse::decryptInZOIPakInfo(clear, {}).has_value());
}

TEST(finalFantasy7RebirthIndexBufferUnpacksBatches) {
    std::vector<std::byte> data(28);
    appendWords(data, {1, 3, 0, 2, 0});
    appendWords(data, {4, 10, 11, 12, 13});
    appendWords(data, {2, 0 | (1 << 10) | (2 << 20), 1 | (2 << 10) | (3 << 20)});
    appendWords(data, {0, 0, 0, 0, 0});
    appendWords(data, {1, 0});
    appendWords(data, {1, 0, 0, 0, 0, 0, 0, 1, 1});
    data.resize(data.size() + 96 - 32);
    auto decoded = ue5parse::decodeFinalFantasy7RebirthIndexBuffer(data);
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->has_value());
    CHECK((*decoded)->sectionTriangleCounts == std::vector<std::uint32_t>{1});
    CHECK((*decoded)->indices == (std::vector<std::uint32_t>{11, 12, 13}));
}

TEST(finalFantasy7RebirthTangentsUnpackOctahedralNormal) {
    auto tangents = ue5parse::decodeFinalFantasy7RebirthTangents(0x3FFu | 1u << 31);
    CHECK(tangents.tangentZ == (std::array<float, 4>{1.0f, 0.0f, 0.0f, 1.0f}));
    CHECK(tangents.tangentX == (std::array<float, 4>{0.0f, 1.0f, 0.0f, 0.0f}));
}

TEST(qTangentKeepsBinormalSignInW) {
    auto identity = ue5parse::decodeQTangent({0.0f, 0.0f, 0.0f, -1.0f});
    CHECK(identity.tangentX == (std::array<float, 4>{1.0f, 0.0f, 0.0f, 0.0f}));
    CHECK(identity.tangentZ == (std::array<float, 4>{0.0f, 0.0f, 1.0f, -1.0f}));
    auto turned = ue5parse::decodeQTangent({0.0f, 0.0f, 0.5f, 0.5f});
    CHECK(std::abs(turned.tangentX[0]) < 1e-6f);
    CHECK(std::abs(turned.tangentX[1] - 1.0f) < 1e-6f);
    CHECK(turned.tangentZ[3] == 1.0f);
}

TEST(redLocalizeTextPairsKeyAndTextLines) {
    std::string_view text = "\xEF\xBB\xBFkey1\r\nfirst\nkey2\rsecond\r\nlonely";
    auto entries = ue5parse::decodeREDLocalizeText(std::as_bytes(std::span(text)));
    using Entry = std::pair<std::string, std::string>;
    CHECK(entries == (std::vector<Entry>{{"key1", "first"}, {"key2", "second"}}));
}

TEST(finalFantasy7RebirthIndexBufferWithoutBatchesKeepsStockBuffer) {
    std::vector<std::byte> data(28);
    appendWords(data, {0});
    auto decoded = ue5parse::decodeFinalFantasy7RebirthIndexBuffer(data);
    REQUIRE(decoded.has_value());
    CHECK(!decoded->has_value());
}

namespace {

namespace rt = ue5parse::runtime;

class NamePatchArchive : public rt::FMemoryReaderView {
public:
    using FMemoryReaderView::FMemoryReaderView;
    using FMemoryReaderView::operator<<;

    rt::FArchive& operator<<(rt::FName& Value) override {
        rt::FString Text;
        *this << Text;
        Value = Text.ToUtf8() == "RowName" ? rt::FName("RowName") : rt::FName();
        return *this;
    }
};

void appendFrozenPointer(std::vector<std::byte>& bytes, std::uint32_t target) {
    const std::uint64_t packed = (static_cast<std::uint64_t>(target - bytes.size()) << 1) | 1;
    appendWords(bytes, {static_cast<std::uint32_t>(packed), static_cast<std::uint32_t>(packed >> 32)});
}

}

TEST(finalFantasy7RebirthFrozenReaderFollowsPointersAndNames) {
    std::vector<std::byte> frozen;
    appendFrozenPointer(frozen, 80);
    appendWords(frozen, {2, 2});
    appendFrozenPointer(frozen, 88);
    appendWords(frozen, {3, 3});
    appendWords(frozen, {0, 0});
    appendFrozenPointer(frozen, 96);
    appendWords(frozen, {2, 2});
    appendFrozenPointer(frozen, 112);
    appendWords(frozen, {2, 32, 0xFFFFFFFF, 0});
    appendWords(frozen, {7, 9});
    appendWords(frozen, {0x00690048, 0, 0x11, 0x22, 0x33, 0x44});
    appendWords(frozen, {1});
    REQUIRE(frozen.size() == 116);
    std::vector<std::byte> patches;
    appendWords(patches, {0, 0, 1, 8});
    for (char c : std::string_view("RowName\0", 8))
        patches.push_back(static_cast<std::byte>(c));
    appendWords(patches, {1, 32});
    NamePatchArchive archive(patches);
    archive.SetGame(ue5parse::EGame::GAME_UE4_26);
    rt::FMemoryImageObject image = rt::FMemoryImageResult::LoadPatchesFromArchive(archive, frozen);
    REQUIRE(!archive.IsError());
    rt::FMemoryMappedImageReader reader(image);
    rt::TArray<std::int32_t> values = reader.ReadRawArray<std::int32_t>();
    REQUIRE(values.Num() == 2);
    CHECK(values[0] == 7);
    CHECK(values[1] == 9);
    CHECK(reader.ReadString().ToUtf8() == "Hi");
    CHECK(reader.ReadName() == rt::FName("RowName"));
    CHECK(reader.Tell() == 40);
    rt::TArray<std::int32_t> sparse = reader.ReadSparseArray<std::int32_t>([&reader] { return reader.Read<std::int32_t>(); }, 8);
    REQUIRE(sparse.Num() == 1);
    CHECK(sparse[0] == 0x11);
    CHECK(reader.Tell() == 80);
    CHECK(!reader.IsError());
}

TEST(finalFantasy7RebirthFrozenReaderRejectsMismatchedStringSize) {
    std::vector<std::byte> frozen;
    appendFrozenPointer(frozen, 16);
    appendWords(frozen, {3, 4});
    appendWords(frozen, {0x00690048, 0});
    std::vector<std::byte> patches;
    appendWords(patches, {0, 0, 0});
    NamePatchArchive patchArchive(patches);
    patchArchive.SetGame(ue5parse::EGame::GAME_UE4_26);
    rt::FMemoryImageObject image = rt::FMemoryImageResult::LoadPatchesFromArchive(patchArchive, frozen);
    rt::FMemoryMappedImageReader reader(image);
    CHECK(reader.ReadString().ToUtf8().empty());
    CHECK(reader.IsError());
}

TEST(propertyTypeGuessesAreGatedByGame) {
    using ue5parse::EGame;
    std::optional<ue5parse::GuessedMapTypes> map = ue5parse::guessMapPropertyTypes(EGame::GAME_DaysGone, "ScalarMap");
    REQUIRE(map.has_value());
    CHECK(map->keyType == "NameProperty");
    CHECK(map->valueType == "IntProperty");
    CHECK(!ue5parse::guessMapPropertyTypes(EGame::GAME_UE4_20, "ScalarMap").has_value());
    map = ue5parse::guessMapPropertyTypes(EGame::GAME_StateOfDecay2, "ComponentMap");
    REQUIRE(map.has_value());
    CHECK(map->keyType == "UInt32Property");
    CHECK(ue5parse::guessSetInnerType(EGame::GAME_HonorofKingsWorld, "LogicState") == "EnumProperty");
    CHECK(ue5parse::guessSetInnerType(EGame::GAME_UE5_1, "LogicState").empty());
    CHECK(ue5parse::guessSetStructType(EGame::GAME_Avowed, "QuestIDs") == "Guid");
    CHECK(ue5parse::guessSetStructType(EGame::GAME_Farlight84, "Anything") == "SoftObjectPath");
    CHECK(ue5parse::guessSetStructType(EGame::GAME_UE4_27, "AnimSequenceInstances") == "Guid");
    CHECK(ue5parse::guessSetStructType(EGame::GAME_DuneAwakening, "AnimSequenceInstances").empty());
    CHECK(ue5parse::guessSetStructType(EGame::GAME_DuneAwakening, "m_Placeables") == "StringEnumValue");
    CHECK(ue5parse::guessArrayStructType(EGame::GAME_DaysGone, "VertexData", 8) == "Vector2D");
    CHECK(ue5parse::guessArrayStructType(EGame::GAME_DaysGone, "VertexData", 12) == "Vector");
    CHECK(ue5parse::guessArrayStructType(EGame::GAME_DaysGone, "Keys", 27) == "RichCurveKey");
    CHECK(ue5parse::guessArrayStructType(EGame::GAME_DaysGone, "Keys", 28).empty());
    CHECK(ue5parse::guessArrayStructType(EGame::GAME_UE4_11, "Colors", 16).empty());
}

namespace {

std::uint32_t fnv1a(std::span<const std::byte> bytes) {
    std::uint32_t hash = 2166136261u;
    for (std::byte value : bytes)
        hash = (hash ^ static_cast<std::uint32_t>(value)) * 16777619u;
    return hash;
}

}

//! The checksums come from a Python port of CUE4Parse ACE7Decrypt and ACE7XORKey.
TEST(aceCombat7DecryptsHeaderAndExportsAsOneStream) {
    std::vector<std::byte> key(ue5parse::aceCombat7KeySize);
    for (std::size_t i = 0; i < key.size(); i++)
        key[i] = static_cast<std::byte>((i * 7 + 3) ^ (i >> 10));
    const ue5parse::AceCombat7Stream stream = ue5parse::getAceCombat7Stream("SK_TestAsset_Long_Name_For_Overflow_Check");
    CHECK(stream.row == 67);
    CHECK(stream.column == 858);
    CHECK(ue5parse::getAceCombat7FileName("Game/Content/Meshes/SK_Test.uasset") == "SK_Test");
    std::vector<std::byte> header = pattern(300, 13, 1);
    std::vector<std::byte> exports = pattern(200, 5, 9);
    ue5parse::decryptAceCombat7Header(std::span(header).first(2), 0, stream, key);
    ue5parse::decryptAceCombat7Header(std::span(header).subspan(2, 100), 2, stream, key);
    ue5parse::decryptAceCombat7Header(std::span(header).subspan(102), 102, stream, key);
    ue5parse::decryptAceCombat7Exports(std::span(exports).first(198), 0, header.size(), exports.size(), stream, key);
    ue5parse::decryptAceCombat7Exports(std::span(exports).subspan(198), 198, header.size(), exports.size(), stream, key);
    CHECK(fnv1a(header) == 0xda4aa0c9u);
    CHECK(fnv1a(exports) == 0x5473b5e2u);
}

TEST(darkPicturesMorphTargetDeltasApplyHalfScales) {
    std::vector<std::byte> data;
    appendWords(data, {1, 2});
    data.push_back(std::byte{3});
    data.push_back(std::byte{5});
    appendWords(data, {2});
    appendHalves(data, {0x3C00, 0x4000, 0x3800, 0x4000, 0x3C00, 0, 0, 0});
    appendHalves(data, {0x3800, 0x3800, 0x3800, 0x3800, 0x4000, 0x4000, 0x4000, 0x3C00});
    appendWords(data, {100});
    data.push_back(std::byte{0xFF});
    auto decoded = ue5parse::decodeDarkPicturesMorphTargetDeltas(data, true);
    REQUIRE(decoded.has_value());
    CHECK(decoded->bytesRead == data.size() - 1);
    REQUIRE(decoded->deltas.size() == 2);
    CHECK(deltaEquals(decoded->deltas[0], {2, 4, 1}, {1, 0, 0}, 103));
    CHECK(deltaEquals(decoded->deltas[1], {0.25f, 0.25f, 0.25f}, {2, 2, 2}, 105));
}

TEST(darkPicturesMorphTargetDeltasOfLittleHopeHaveNoScale) {
    std::vector<std::byte> data;
    appendWords(data, {1, 1});
    data.push_back(std::byte{7});
    appendWords(data, {1});
    appendHalves(data, {0x3C00, 0xC000, 0x0001, 0x3800, 0, 0xBC00});
    appendWords(data, {10});
    auto decoded = ue5parse::decodeDarkPicturesMorphTargetDeltas(data, false);
    REQUIRE(decoded.has_value());
    CHECK(decoded->bytesRead == data.size());
    REQUIRE(decoded->deltas.size() == 1);
    CHECK(deltaEquals(decoded->deltas[0], {1, -2, 0x1p-24f}, {0.5f, 0, -1}, 17));
}

TEST(darkPicturesMorphTargetDeltasNeedAnIndexForEachVertex) {
    std::vector<std::byte> data;
    appendWords(data, {1, 0, 1});
    appendHalves(data, {0, 0, 0, 0, 0, 0});
    appendWords(data, {0});
    CHECK(!ue5parse::decodeDarkPicturesMorphTargetDeltas(data, false).has_value());
}

TEST(rocoKingdomWorldMorphTargetDeltaUnpacksBits) {
    const std::uint64_t packed = 0x7Full | (0x81ull << 8) | (0x3Full << 24) | (0x7ull << 38) | (12345ull << 45);
    CHECK(deltaEquals(ue5parse::decodeRocoKingdomWorldMorphTargetDelta(packed), {127 / 127.5f, -127 / 127.5f, 0}, {63 / 63.5f, 0, 7 / 63.5f}, 12345));
}

namespace {

void appendString(std::vector<std::byte>& bytes, std::string_view text) {
    appendWords(bytes, {static_cast<std::uint32_t>(text.size() + 1)});
    for (char c : text)
        bytes.push_back(static_cast<std::byte>(c));
    bytes.push_back(std::byte{0});
}

void appendData(std::vector<std::byte>& bytes, const std::vector<std::byte>& data) {
    appendWords(bytes, {static_cast<std::uint32_t>(data.size())});
    bytes.insert(bytes.end(), data.begin(), data.end());
}

ue5parse::MountedGame emptyOuterWorlds2() {
    ue5parse::MountOptions options;
    options.game = ue5parse::EGame::GAME_OuterWorlds2;
    auto mounted = ue5parse::mount(std::move(options));
    UE5PARSE_CHECK(mounted.has_value());
    return std::move(*mounted);
}

template <class T>
const T* findOW2Value(const rt::FInstancedStruct& Value, const char* Name) {
    const rt::UScriptStruct* Struct = Value.GetScriptStruct();
    const rt::FProperty* Property = Struct == nullptr ? nullptr : Struct->FindPropertyByName(rt::FName(Name));
    return Property == nullptr ? nullptr : Property->ContainerPtrToValuePtr<T>(Value.GetMemory());
}

}

TEST(outerWorlds2PropertyDataReadsTaggedListWithNamesAsStrings) {
    ue5parse::FileProvider provider(emptyOuterWorlds2());
    rt::FRuntime runtime(provider);
    std::vector<std::byte> data;
    appendString(data, "Count");
    appendString(data, "IntProperty");
    appendWords(data, {4, 0});
    data.push_back(std::byte{0});
    appendWords(data, {7});
    appendString(data, "None");
    std::vector<std::byte> bytes;
    appendWords(bytes, {0});
    appendData(bytes, data);
    appendWords(bytes, {0, 0});
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_OuterWorlds2);
    rt::FPropertyDataWithObjects Value;
    CHECK(Value.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    const auto* Count = findOW2Value<std::int32_t>(Value.Properties, "Count");
    REQUIRE(Count != nullptr);
    CHECK(*Count == 7);
}

TEST(outerWorlds2PropertyTagsReadBoolsAndKnownArrays) {
    ue5parse::FileProvider provider(emptyOuterWorlds2());
    rt::FRuntime runtime(provider);
    std::vector<std::byte> enabled;
    appendWords(enabled, {0});
    enabled.push_back(std::byte{1});
    std::vector<std::byte> waves;
    appendWords(waves, {0});
    appendString(waves, "IntProperty");
    appendWords(waves, {12, 2, 3, 5});
    std::vector<std::byte> bytes;
    appendWords(bytes, {2});
    appendString(bytes, "Enabled");
    appendWords(bytes, {0});
    appendString(bytes, "BoolProperty");
    appendWords(bytes, {0});
    appendData(bytes, enabled);
    appendWords(bytes, {0, 0});
    appendString(bytes, "WaveIndexes");
    appendWords(bytes, {0});
    appendString(bytes, "ArrayProperty");
    appendWords(bytes, {0});
    appendData(bytes, waves);
    appendWords(bytes, {0, 0});
    rt::FMemoryReaderView Outer(bytes);
    Outer.SetGame(ue5parse::EGame::GAME_OuterWorlds2);
    rt::FPropertyDataObjectContainer Objects;
    rt::FOW2ObjectsArchive Ar(bytes, Outer, Objects, false);
    rt::FInstancedStruct Value;
    rt::SerializeOW2PropertyTags(Ar, Value);
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    const auto* Enabled = findOW2Value<bool>(Value, "Enabled");
    REQUIRE(Enabled != nullptr);
    CHECK(*Enabled);
    const auto* Waves = findOW2Value<rt::TArray<std::int32_t>>(Value, "WaveIndexes");
    REQUIRE(Waves != nullptr);
    REQUIRE(Waves->Num() == 2);
    CHECK((*Waves)[0] == 3);
    CHECK((*Waves)[1] == 5);
}

TEST(subnautica2SpatialLayerReadsThreeByteCells) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {1, 0x12345678, 0x9});
    bytes.push_back(std::byte{1});
    bytes.push_back(std::byte{0});
    bytes.push_back(std::byte{1});
    rt::FMemoryReaderView Ar(bytes);
    rt::FUWEWorldPopSpatialLayer Layer;
    Ar.SetGame(ue5parse::EGame::GAME_UE5_4);
    CHECK(!Layer.Serialize(Ar));
    Ar.SetGame(ue5parse::EGame::GAME_Subnautica2);
    CHECK(Layer.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    const rt::FUWEWorldPopSpatialCell* Cell = Layer.CellMap.Find(0x912345678ll);
    REQUIRE(Cell != nullptr);
    CHECK(Cell->IsEmpty);
    CHECK(!Cell->IsPlayableSpace);
    CHECK(Cell->IsLandscapeCell);
}

TEST(psychonauts2AttributeReadsOnlyTheValueOfItsType) {
    std::vector<std::byte> bytes;
    bytes.push_back(std::byte{3});
    appendWords(bytes, {std::bit_cast<std::uint32_t>(1.5f)});
    for (char c : std::string_view("A1B2C3D4E5F6G"))
        bytes.push_back(static_cast<std::byte>(c));
    rt::FMemoryReaderView Ar(bytes);
    rt::FP2Attribute Attribute;
    rt::FLinecode Linecode;
    Ar.SetGame(ue5parse::EGame::GAME_UE4_24);
    CHECK(!Attribute.Serialize(Ar));
    CHECK(!Linecode.Serialize(Ar));
    Ar.SetGame(ue5parse::EGame::GAME_Psychonauts2);
    CHECK(Attribute.Serialize(Ar));
    CHECK(Linecode.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Attribute.Type == rt::EAttribute::Float);
    CHECK(Attribute.FloatValue == 1.5f);
    CHECK(Linecode.Value.ToUtf8() == "A1B2C3D4E5F6G");
}

TEST(theLastCaretakerTransformUnpacksHalfFloats) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {std::bit_cast<std::uint32_t>(1.0f), std::bit_cast<std::uint32_t>(2.0f), std::bit_cast<std::uint32_t>(3.0f)});
    appendHalves(bytes, {0, 0x55A0, 0, 0x3C00, 0x4000, 0xBC00});
    rt::FMemoryReaderView Ar(bytes);
    rt::FVoyagePackedLocalTransform Transform;
    CHECK(Transform.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Transform.Location.Z == 3.0f);
    CHECK(std::abs(Transform.Rotation.Z - 0.70710677f) < 1e-4f);
    CHECK(std::abs(Transform.Rotation.W - 0.70710677f) < 1e-4f);
    CHECK(Transform.Scale.X == 1.0f);
    CHECK(Transform.Scale.Y == 2.0f);
    CHECK(Transform.Scale.Z == -1.0f);
}

namespace {

class StringNameArchive : public rt::FMemoryReaderView {
public:
    using rt::FMemoryReaderView::FMemoryReaderView;
    using rt::FMemoryReaderView::operator<<;

    rt::FArchive& operator<<(rt::FName& Value) override {
        rt::FString Text;
        *this << Text;
        Value = rt::FName(Text.ToUtf8());
        return *this;
    }
};

}

TEST(gearsofWarEDayNamedParamReadsKeyAndValue) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {1});
    appendString(bytes, "Param");
    appendString(bytes, "Key");
    appendWords(bytes, {std::bit_cast<std::uint32_t>(2.5f), 0});
    StringNameArchive Ar(bytes);
    rt::FTCPresentationCueNamedParam_Float Param;
    Ar.SetGame(ue5parse::EGame::GAME_UE5_6);
    CHECK(!Param.Serialize(Ar));
    Ar.SetGame(ue5parse::EGame::GAME_GearsofWarEDay);
    CHECK(Param.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Param.bHasDefaultValue);
    CHECK(Param.ParamName == rt::FName("Param"));
    CHECK(Param.Key == rt::FName("Key"));
    CHECK(Param.Value == 2.5f);
}

TEST(nascarMeshBufferFlipsTangentSignBits) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {2, 0, 1, 0, std::bit_cast<std::uint32_t>(1.0f)});
    appendWords(bytes, {1, 2});
    bytes.insert(bytes.end(), {std::byte{1}, std::byte{2}});
    appendWords(bytes, {1, 2});
    bytes.insert(bytes.end(), {std::byte{0x00}, std::byte{0xff}});
    appendWords(bytes, {1, 0, 2, 1, 1});
    bytes.push_back(std::byte{7});
    StringNameArchive Ar(bytes);
    rt::FIRMeshBuffer Buffer;
    Buffer.Serialize(Ar);
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Buffer.NumCoords == 2);
    CHECK(Buffer.bIsSkeletalMesh);
    CHECK(Buffer.GetPositionStride() == 20);
    REQUIRE(Buffer.TangentData.Num() == 2);
    CHECK(Buffer.TangentData[0] == 0x80);
    CHECK(Buffer.TangentData[1] == 0x7f);
    CHECK(Buffer.IndexStride == 2);
    REQUIRE(Buffer.IndexData.Num() == 1);
    CHECK(Buffer.IndexData[0] == 7);
}

TEST(aceCombat8DescriptionsNest) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {1, 1});
    appendString(bytes, "Outer");
    bytes.push_back(std::byte{2});
    appendWords(bytes, {3, 1, 1});
    appendString(bytes, "Inner");
    bytes.push_back(std::byte{0});
    appendWords(bytes, {4, 0});
    StringNameArchive Ar(bytes);
    std::vector<rt::FACE8Description> Descriptions;
    rt::SerializeACE8Descriptions(Ar, Descriptions);
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    REQUIRE(Descriptions.size() == 1);
    CHECK(Descriptions[0].Name == rt::FName("Outer"));
    CHECK(Descriptions[0].Type == 2);
    CHECK(Descriptions[0].UnitCount == 3);
    REQUIRE(Descriptions[0].Inner.size() == 1);
    CHECK(Descriptions[0].Inner[0].Name == rt::FName("Inner"));
    CHECK(Descriptions[0].Inner[0].UnitCount == 4);
}

TEST(aceCombat8DescriptionsNeedMatchingCapacity) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {1, 2});
    appendString(bytes, "Outer");
    appendWords(bytes, {0, 0, 0});
    StringNameArchive Ar(bytes);
    std::vector<rt::FACE8Description> Descriptions;
    rt::SerializeACE8Descriptions(Ar, Descriptions);
    CHECK(Ar.IsError());
}

TEST(sudsValueSkipsFourBytesBeforeNames) {
    std::vector<std::byte> bytes;
    bytes.push_back(std::byte{5});
    appendWords(bytes, {0});
    appendString(bytes, "Speaker");
    bytes.push_back(std::byte{1});
    appendWords(bytes, {42});
    rt::FMemoryReaderView Ar(bytes);
    rt::FSUDSValue Name;
    rt::FSUDSValue Int;
    CHECK(Name.Serialize(Ar));
    CHECK(Int.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Name.Type == rt::ESUDSValueType::Name);
    CHECK(Name.NameValue.ToUtf8() == "Speaker");
    CHECK(Int.IntValue == 42);
}

TEST(concordFloatMappingReadsConstantAndRejectsUnknownTypes) {
    std::vector<std::byte> bytes;
    bytes.push_back(std::byte{2});
    appendWords(bytes, {std::bit_cast<std::uint32_t>(0.25f)});
    bytes.push_back(std::byte{0});
    bytes.push_back(std::byte{3});
    rt::FMemoryReaderView Ar(bytes);
    rt::FPMFloatMapping Constant;
    rt::FPMFloatMapping Empty;
    rt::FPMFloatMapping Unknown;
    CHECK(Constant.Serialize(Ar));
    CHECK(Constant.mConstant == 0.25f);
    CHECK(Empty.Serialize(Ar));
    CHECK(!Ar.IsError());
    Unknown.Serialize(Ar);
    CHECK(Ar.IsError());
}

TEST(lego2KDrivePartLODGeometrySkipsUVsWithoutTheFlag) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {1, 0, 1});
    appendWords(bytes, {12, 1, std::bit_cast<std::uint32_t>(1.0f), std::bit_cast<std::uint32_t>(2.0f), std::bit_cast<std::uint32_t>(3.0f)});
    appendWords(bytes, {16, 0});
    appendWords(bytes, {2, 3});
    appendHalves(bytes, {0, 1, 2});
    rt::FMemoryReaderView Ar(bytes);
    rt::FLegoPartLODGeometry Geometry;
    Ar.SetGame(ue5parse::EGame::GAME_UE4_26);
    CHECK(!Geometry.Serialize(Ar));
    Ar.SetGame(ue5parse::EGame::GAME_Lego2KDrive);
    CHECK(Geometry.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Geometry.bUsingFallback);
    CHECK(!Geometry.bHasUVs);
    CHECK(Geometry.bGeneratedTangents);
    REQUIRE(Geometry.Positions.Num() == 1);
    CHECK(Geometry.Positions[0].Y == 2.0f);
    CHECK(Geometry.UVs.Num() == 0);
    REQUIRE(Geometry.Indices.Num() == 3);
    CHECK(Geometry.Indices[2] == 2);
}

TEST(mortalKombat1CompressedFloatTrackReadsBulkKeysAndBuffer) {
    std::vector<std::byte> bytes;
    bytes.push_back(std::byte{2});
    appendWords(bytes, {4, 2, 10, 20});
    appendWords(bytes, {1, 3});
    bytes.push_back(std::byte{7});
    bytes.push_back(std::byte{8});
    bytes.push_back(std::byte{9});
    rt::FMemoryReaderView Ar(bytes);
    rt::FCompressedFloatTrackData Track;
    Ar.SetGame(ue5parse::EGame::GAME_UE4_27);
    CHECK(!Track.Serialize(Ar));
    Ar.SetGame(ue5parse::EGame::GAME_MortalKombat1);
    CHECK(Track.Serialize(Ar));
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Track.Format == 2);
    REQUIRE(Track.Keys.Num() == 2);
    CHECK(Track.Keys[1] == 20);
    REQUIRE(Track.DataBuffer.Num() == 3);
    CHECK(Track.DataBuffer[2] == 9);
}

TEST(ashesOfCreationCacheDBReadsRawPropertiesBeforeSuperProperties) {
    ue5parse::FileProvider provider(emptyOuterWorlds2());
    rt::FRuntime runtime(provider);
    std::vector<std::byte> record;
    record.push_back(std::byte{1});
    appendWords(record, {0, 10, 3});
    record.push_back(std::byte{1});
    appendWords(record, {0x11, 0x22, 0x33, 0x44});
    std::vector<std::byte> bytes;
    appendWords(bytes, {0, 0, 0, 0, 0, 0});
    appendWords(bytes, {0, 0, 0, 0});
    appendWords(bytes, {static_cast<std::uint32_t>(60 + record.size()), 0, 0, 0, 0});
    REQUIRE(bytes.size() == 60);
    bytes.insert(bytes.end(), record.begin(), record.end());
    appendString(bytes, "Speed");
    appendString(bytes, "BlendParameter");
    rt::FAoCDBCReader Ar(bytes);
    REQUIRE(!Ar.IsError());
    CHECK(Ar.GetChunks().Num() == 0);
    const rt::UScriptStruct* Struct = rt::FStaticSwitchParameter::StaticStruct();
    rt::FStaticSwitchParameter Value;
    Ar.Seek(60);
    Struct->SerializeRawProperties(Ar, &Value);
    REQUIRE(!Ar.IsError());
    CHECK(Ar.Tell() == static_cast<std::int64_t>(60 + record.size()));
    CHECK(Value.Value);
    CHECK(Value.ParameterInfo.Name.getText() == "Speed");
    CHECK(Value.ParameterInfo.Association == rt::BlendParameter);
    CHECK(Value.ParameterInfo.Index == 3);
    CHECK(Value.bOverride);
    CHECK(Value.ExpressionGUID.a == 0x11);
    CHECK(Value.ExpressionGUID.d == 0x44);
    rt::FString Category;
    rt::TArray<rt::FAoCFile> Files;
    CHECK(!Ar.TryReadChunk(0, Category, Files));
}

TEST(marvelRivalsShaderArchiveKeepsHashPrefix) {
    std::vector<std::byte> bytes;
    auto put = [&](auto value) {
        std::size_t at = bytes.size();
        bytes.resize(at + sizeof(value));
        std::memcpy(bytes.data() + at, &value, sizeof(value));
    };
    put(std::int32_t{1});
    for (std::uint8_t i = 0; i < 20; i++)
        put(static_cast<std::uint8_t>(0x10 + i));
    put(std::int32_t{1});
    for (std::uint8_t i = 0; i < 28; i++)
        put(static_cast<std::uint8_t>(0x40 + i));
    put(std::uint32_t{0xDEADBEEF});
    put(std::int32_t{1});
    for (std::uint32_t value : {0u, 1u, 0u, 0u})
        put(value);
    put(std::int32_t{1});
    put(std::uint64_t{0x100});
    put(std::uint32_t{0x20});
    put(std::uint32_t{0x30});
    put(std::uint8_t{5});
    put(std::int32_t{0});
    put(std::int32_t{1});
    put(std::uint32_t{0});
    ue5parse::runtime::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_MarvelRivals);
    ue5parse::runtime::FSerializedShaderArchive Archive;
    Archive.Serialize(Ar);
    REQUIRE(!Ar.IsError());
    CHECK(Ar.AtEnd());
    REQUIRE(Archive.ShaderHashes.Num() == 1);
    const auto& Hash = std::get<ue5parse::runtime::FSHAHash>(Archive.ShaderHashes[0]);
    CHECK(Hash.Hash[0] == 0x40);
    CHECK(Hash.Hash[19] == 0x53);
    CHECK(Archive.ShaderEntries.Num() == 1);
    CHECK(Archive.ShaderEntries[0].Offset == 0x100);
    CHECK(Archive.ShaderIndices.Num() == 1);
}

namespace {

std::vector<std::byte> floatWords(std::initializer_list<float> values) {
    std::vector<std::byte> bytes;
    for (float value : values)
        appendWords(bytes, {std::bit_cast<std::uint32_t>(value)});
    return bytes;
}

}

TEST(rawPropertyRangesSkipAndReverseProperties) {
    ue5parse::FileProvider provider(emptyOuterWorlds2());
    rt::FRuntime runtime(provider);
    const rt::UScriptStruct* Struct = rt::FOffsetCoords::StaticStruct();
    const std::vector<std::byte> bytes = floatWords({1.5f, 2.5f});
    rt::FMemoryReaderView reverse(bytes);
    rt::FOffsetCoords Reversed;
    constexpr rt::FRawPropertyRange Both[] = {{0, 2}};
    Struct->SerializeRawProperties(reverse, &Reversed, Both, rt::RAW_Reverse | rt::RAW_RawValues);
    REQUIRE(!reverse.IsError());
    CHECK(Reversed.Y == 1.5f);
    CHECK(Reversed.X == 2.5f);
    rt::FMemoryReaderView skip(bytes);
    rt::FOffsetCoords Skipped;
    constexpr rt::FRawPropertyRange Second[] = {{1, 1}};
    Struct->SerializeRawProperties(skip, &Skipped, Second, rt::RAW_RawValues);
    CHECK(Skipped.X == 0.0f);
    CHECK(Skipped.Y == 1.5f);
    CHECK(skip.Tell() == 4);
    rt::FMemoryReaderView all(bytes);
    rt::FOffsetCoords Full;
    constexpr rt::FRawPropertyRange AllButLast[] = {{0, -2}};
    Struct->SerializeRawProperties(all, &Full, AllButLast);
    CHECK(Full.X == 1.5f);
    CHECK(Full.Y == 0.0f);
    CHECK(all.Tell() == 4);
}

TEST(stateOfDecay2ItemsBitArrayReadsWholeBytes) {
    std::vector<std::byte> bytes = {std::byte{10}, std::byte{0}, std::byte{0xAB}, std::byte{0x03}, std::byte{0xFF}};
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_StateOfDecay2);
    rt::FItemsBitArray Value;
    CHECK(Value.Serialize(Ar));
    REQUIRE(!Ar.IsError());
    CHECK(Value.NumBits == 10);
    REQUIRE(Value.Data.Num() == 2);
    CHECK(Value.Data[1] == 0x03);
    CHECK(Ar.Tell() == 4);
    rt::FMemoryReaderView Other(bytes);
    CHECK(!Value.Serialize(Other));
}

TEST(brickadiaStudGroupReadsVectorAndBytes) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {1, 2, 0xFFFFFFFF});
    appendWords(bytes, {0x04030201});
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_Brickadia);
    rt::FBrickStudGroup Value;
    CHECK(Value.Serialize(Ar));
    REQUIRE(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Value.Offset.Z == -1);
    CHECK(Value.NumX == 1);
    CHECK(Value.Type == 4);
}

TEST(solasta2HexCellReadsOneValue) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {0x11223344, 0x55667788});
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_Solasta2);
    rt::FHexCell Value;
    CHECK(Value.Serialize(Ar));
    CHECK(Value.Value == 0x5566778811223344ull);
}

TEST(duneBotBorderCrossingConfigReadsByteAndFloats) {
    std::vector<std::byte> bytes = {std::byte{1}};
    const std::vector<std::byte> floats = floatWords({0.5f, 4.0f});
    bytes.insert(bytes.end(), floats.begin(), floats.end());
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_DuneAwakening);
    rt::FBotAutoBorderCrossingConfig Value;
    CHECK(Value.Serialize(Ar));
    REQUIRE(!Ar.IsError());
    CHECK(Ar.AtEnd());
}

TEST(supermassiveActorReferenceReadsPathAndBytes) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {1});
    appendString(bytes, "Actor");
    bytes.push_back(std::byte{2});
    bytes.push_back(std::byte{3});
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_TheQuarry);
    rt::FActorReference Value;
    CHECK(Value.Serialize(Ar));
    REQUIRE(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Value.bIsAlias);
    CHECK(Value.Type == 2);
    CHECK(Value.SelectedType == 3);
}

TEST(octopathTravelerBinaryAssetDecodesMessagePack) {
    const std::vector<std::uint8_t> bytes = {0x82, 0xA1, 'a', 0x94, 0x01, 0xFF, 0xA1, 'x', 0xC3, 0xA1, 'b', 0xD2, 0x00, 0x01, 0x00, 0x00};
    const std::optional<std::string> json = rt::UBinaryAsset::DecodeMessagePack(bytes);
    REQUIRE(json.has_value());
    CHECK(*json == R"({"a":[1,-1,"x",true],"b":65536})");
    const std::vector<std::uint8_t> nilMember = {0x81, 0xA1, 'a', 0xC0};
    CHECK(!rt::UBinaryAsset::DecodeMessagePack(nilMember).has_value());
    const std::vector<std::uint8_t> trailing = {0x01, 0x02};
    CHECK(!rt::UBinaryAsset::DecodeMessagePack(trailing).has_value());
    const std::vector<std::uint8_t> binary = {0xC4, 0x01, 0x00};
    CHECK(!rt::UBinaryAsset::DecodeMessagePack(binary).has_value());
}

TEST(arenaBreakoutInfiniteLandscapeProxyTileReadsBoundsAndBulkIndices) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {3, 0xFFFFFFFE});
    const std::vector<std::byte> bounds = floatWords({-1.0f, -2.0f, -3.0f, 4.0f, 5.0f, 6.0f});
    bytes.insert(bytes.end(), bounds.begin(), bounds.end());
    bytes.push_back(std::byte{1});
    appendWords(bytes, {4, 3, 0, 1, 2});
    for (std::uint32_t edge = 0; edge < 4; edge++)
        appendWords(bytes, {4, 1, edge + 10});
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_ArenaBreakoutInfinite);
    Ar.SetUEVer(ue5parse::getPackageFileVersion(ue5parse::EGame::GAME_ArenaBreakoutInfinite));
    rt::FMFLandscapeProxyMeshTile Tile;
    Ar << Tile;
    REQUIRE(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Tile.Coordinates.X == 3);
    CHECK(Tile.Coordinates.Y == -2);
    CHECK(Tile.Bounds.Max.Z == 6.0);
    CHECK(Tile.Bounds.IsValid == 1);
    REQUIRE(Tile.TriangleIndices.Num() == 3);
    CHECK(Tile.TriangleIndices[2] == 2);
    CHECK(Tile.EdgeVertexIndices[3][0] == 13);
}

TEST(deadByDaylightBarkNodeTemplateWithoutNodeReadsOnlyTheFlag) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {0, 0xAABBCCDD});
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_DeadByDaylight);
    rt::FBhvrBarkNodeTemplate Value;
    CHECK(Value.Serialize(Ar));
    REQUIRE(!Ar.IsError());
    CHECK(Ar.Tell() == 4);
    CHECK(!Value.Node.IsValid());
    rt::FMemoryReaderView Other(bytes);
    CHECK(!Value.Serialize(Other));
}

TEST(marvelRivalsDecalChannelsReadNothing) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {1});
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_MarvelRivals);
    rt::FDecalChannels Value;
    CHECK(Value.Serialize(Ar));
    CHECK(Ar.Tell() == 0);
    rt::FMemoryReaderView Other(bytes);
    CHECK(!Value.Serialize(Other));
}

TEST(lordOfMysteriesVariantValueIsGatedByGame) {
    std::vector<std::byte> bytes;
    appendWords(bytes, {1});
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(ue5parse::EGame::GAME_UE5_4);
    rt::FKGVariantValue Value;
    CHECK(!Value.Serialize(Ar));
    CHECK(Ar.Tell() == 0);
}
