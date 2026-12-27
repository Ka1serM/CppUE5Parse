#include "Engine/Source/Runtime/Core/Serialization/Archive.h"

#include <algorithm>
#include <optional>
#include <string>

#include "CppUE5Parse/Core/Text.h"
#include "Engine/Source/Runtime/Core/Internationalization/Text.h"
#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/ObjectPtr.h"

namespace ue5parse::runtime {

int32 FArchive::CustomVer(const FGuid& Key) const {
    const auto Found = std::ranges::lower_bound(CustomVersions, Key, {}, &FCustomVersion::key);
    if (Found == CustomVersions.end() || Found->key != Key)
        return -1;
    return Found->version;
}

//! A versioned package that lacks a custom version is at version -1, an unversioned one at its engine's version.
bool FArchive::CustomVerAtLeast(const FGuid& Key, int32 Version, EGame Since) const {
    const int32 Found = CustomVer(Key);
    if (Found >= 0)
        return Found >= Version;
    if (!bUnversioned)
        return Version < 0;
    return Game >= Since;
}

FArchive& FArchive::operator<<(FName& Value) {
    Value = FName();
    SetError(ErrorCode::InvalidData, "FArchive.FName");
    return *this;
}

FArchive& FArchive::operator<<(UObject*& Value) {
    Value = nullptr;
    SetError(ErrorCode::InvalidData, "FArchive.UObject");
    return *this;
}

FArchive& FArchive::operator<<(FObjectPtr& Value) {
    UObject* Object = nullptr;
    *this << Object;
    Value = Object;
    return *this;
}

FArchive& FArchive::operator<<(FSoftObjectPath&) {
    SetError(ErrorCode::InvalidData, "FArchive.FSoftObjectPath");
    return *this;
}

FArchive& FArchive::operator<<(FSoftObjectPtr&) {
    SetError(ErrorCode::InvalidData, "FArchive.FSoftObjectPtr");
    return *this;
}

FArchive& FArchive::operator<<(FWeakObjectPtr&) {
    SetError(ErrorCode::InvalidData, "FArchive.FWeakObjectPtr");
    return *this;
}

//! Unreal stores a name in memory data as a string.
FArchive& FMemoryReaderView::operator<<(FName& Value) {
    FString Name;
    *this << Name;
    Value = FName(Name.ToUtf8());
    return *this;
}

FString FArchive::ReadUtf8String() {
    int32 Count = ReadCount(1);
    if (Count == 0)
        return FString();
    std::string Bytes(static_cast<std::size_t>(Count), '\0');
    Serialize(Bytes.data(), Count);
    if (IsError())
        return FString();
    return FString(std::string_view(Bytes));
}

FArchive& operator<<(FArchive& Ar, FString& Value) {
    int32 SaveNum = 0;
    Ar << SaveNum;
    Value.Empty();
    if (Ar.IsError() || SaveNum == 0)
        return Ar;
    const bool bWide = SaveNum < 0;
    const int64 Count = bWide ? -static_cast<int64>(SaveNum) : static_cast<int64>(SaveNum);
    const int64 ByteCount = bWide ? Count * 2 : Count;
    if (Count > 0x7fffffff || ByteCount > Ar.GetRemaining()) {
        Ar.SetError(ErrorCode::ReadPastEnd, "FString");
        return Ar;
    }
    if (bWide) {
        std::u16string Text(static_cast<std::size_t>(Count), u'\0');
        Ar.Serialize(Text.data(), ByteCount);
        if (Ar.IsError())
            return Ar;
        if (!Text.empty() && Text.back() == u'\0')
            Text.pop_back();
        Value = FString(std::u16string_view(Text));
        return Ar;
    }
    std::string Bytes(static_cast<std::size_t>(Count), '\0');
    Ar.Serialize(Bytes.data(), ByteCount);
    if (Ar.IsError())
        return Ar;
    if (!Bytes.empty() && Bytes.back() == '\0')
        Bytes.pop_back();
    std::u16string Text;
    Text.reserve(Bytes.size());
    for (char Byte : Bytes)
        Text.push_back(static_cast<char16_t>(static_cast<uint8>(Byte)));
    Value = FString(std::u16string_view(Text));
    return Ar;
}

namespace {

enum class ETextHistoryType : int8 {
    None = -1,
    Base = 0,
    NamedFormat,
    OrderedFormat,
    ArgumentFormat,
    AsNumber,
    AsPercent,
    AsCurrency,
    AsDate,
    AsTime,
    AsDateTime,
    Transform,
    StringTableEntry,
    TextGenerator,
};

constexpr int32 MaxTextDepth = 32;

int DecodeBase64Digit(char16_t Digit) {
    if (Digit >= u'A' && Digit <= u'Z')
        return Digit - u'A';
    if (Digit >= u'a' && Digit <= u'z')
        return Digit - u'a' + 26;
    if (Digit >= u'0' && Digit <= u'9')
        return Digit - u'0' + 52;
    if (Digit == u'+')
        return 62;
    if (Digit == u'/')
        return 63;
    return -1;
}

}

std::optional<FString> DecryptEmbersOfTheUncrownedString(const FString& Stored) {
    constexpr std::u16string_view Suffix = u"ENCRYPTED";
    constexpr std::string_view Key = "BM8c/12uWU7Z78MbVza5A6MrCeoTIaS6nIbXjFQNlrs=";
    std::u16string_view Text = Stored.View();
    if (!Text.ends_with(Suffix))
        return Stored;
    Text.remove_suffix(Suffix.size());
    std::string Bytes;
    uint32 Bits = 0;
    int32 BitCount = 0;
    for (char16_t Digit : Text) {
        if (Digit == u'=')
            continue;
        const int Value = DecodeBase64Digit(Digit);
        if (Value < 0)
            return std::nullopt;
        Bits = (Bits << 6) | static_cast<uint32>(Value);
        BitCount += 6;
        if (BitCount < 8)
            continue;
        BitCount -= 8;
        Bytes.push_back(static_cast<char>((Bits >> BitCount) & 0xFF));
    }
    for (std::size_t i = 0; i < Bytes.size(); i++)
        Bytes[i] = static_cast<char>(Bytes[i] ^ Key[i % Key.size()]);
    std::u16string Decoded;
    for (std::size_t i = 0; i + 1 < Bytes.size(); i += 2)
        Decoded.push_back(static_cast<char16_t>(static_cast<uint8>(Bytes[i]) | (static_cast<uint8>(Bytes[i + 1]) << 8)));
    while (!Decoded.empty() && Decoded.back() == u'\0')
        Decoded.pop_back();
    return FString(std::u16string_view(Decoded));
}

FString SerializeCodeVein2String(FArchive& Ar, CodeVein2StringKey Key) {
    int32 SaveNum = 0;
    Ar << SaveNum;
    if (Ar.IsError() || SaveNum == 0)
        return FString();
    const bool bWide = SaveNum < 0;
    const int64 Count = bWide ? -static_cast<int64>(SaveNum) : static_cast<int64>(SaveNum);
    const int64 ByteCount = bWide ? Count * 2 : Count;
    if (ByteCount > Ar.GetRemaining()) {
        Ar.SetError(ErrorCode::ReadPastEnd, "CodeVein2String");
        return FString();
    }
    if (bWide) {
        std::u16string Text(static_cast<std::size_t>(Count), u'\0');
        Ar.Serialize(Text.data(), ByteCount);
        if (Ar.IsError())
            return FString();
        decryptCodeVein2String(std::span<char16_t>(Text), Key);
        Text.pop_back();
        return FString(std::u16string_view(Text));
    }
    std::string Bytes(static_cast<std::size_t>(Count), '\0');
    Ar.Serialize(Bytes.data(), ByteCount);
    if (Ar.IsError())
        return FString();
    decryptCodeVein2String(std::span<std::uint8_t>(reinterpret_cast<std::uint8_t*>(Bytes.data()), Bytes.size()), Key);
    Bytes.pop_back();
    return FString(std::string_view(Bytes));
}

namespace {

FText ReadText(FArchive& Ar, int32 Depth);

enum class EFormatArgumentType : uint8 { Int, UInt, Float, Double, Text, Gender };

template <typename T>
FString ReadNumber(FArchive& Ar) {
    T Value{};
    Ar << Value;
    return FString(std::to_string(Value));
}

FString ReadFormatArgumentValue(FArchive& Ar, int32 Depth) {
    uint8 Type = 0;
    Ar << Type;
    switch (static_cast<EFormatArgumentType>(Type)) {
    case EFormatArgumentType::Int:
        return ReadNumber<int64>(Ar);
    case EFormatArgumentType::UInt:
    case EFormatArgumentType::Gender:
        return ReadNumber<uint64>(Ar);
    case EFormatArgumentType::Float:
        return ReadNumber<float>(Ar);
    case EFormatArgumentType::Double:
        return ReadNumber<double>(Ar);
    case EFormatArgumentType::Text:
        return ReadText(Ar, Depth + 1).ToString();
    default:
        Ar.SetError(ErrorCode::InvalidData, "FFormatArgumentValue.Type");
        return FString();
    }
}

struct FFormatArgument {
    FString Name;
    FString Value;
};

FString ReadFormatArgumentDataValue(FArchive& Ar, int32 Depth);

FFormatArgument ReadFormatArgumentData(FArchive& Ar, int32 Depth) {
    FFormatArgument Argument;
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::K2NODE_VAR_REFERENCEGUIDS)
        Ar << Argument.Name;
    else
        Argument.Name = ReadText(Ar, Depth + 1).ToString();
    Argument.Value = ReadFormatArgumentDataValue(Ar, Depth);
    return Argument;
}

//! FFormatArgumentData stores no value for UInt.
FString ReadFormatArgumentDataValue(FArchive& Ar, int32 Depth) {
    uint8 Type = static_cast<uint8>(EFormatArgumentType::Text);
    if (Ar.CustomVerAtLeast(FEditorObjectVersion::GUID, FEditorObjectVersion::TextFormatArgumentDataIsVariant, EGame::GAME_UE4_13))
        Ar << Type;
    switch (static_cast<EFormatArgumentType>(Type)) {
    case EFormatArgumentType::Int:
        if (Ar.CustomVerAtLeast(FUE5ReleaseStreamObjectVersion::GUID, FUE5ReleaseStreamObjectVersion::TextFormatArgumentData64bitSupport, EGame::GAME_UE5_0))
            return ReadNumber<int64>(Ar);
        return ReadNumber<int32>(Ar);
    case EFormatArgumentType::UInt:
        return FString();
    case EFormatArgumentType::Float:
        return ReadNumber<float>(Ar);
    case EFormatArgumentType::Double:
        return ReadNumber<double>(Ar);
    case EFormatArgumentType::Text:
        return ReadText(Ar, Depth + 1).ToString();
    case EFormatArgumentType::Gender:
        return ReadNumber<uint8>(Ar);
    default:
        Ar.SetError(ErrorCode::InvalidData, "FFormatArgumentData.Type");
        return FString();
    }
}

void SkipNumberFormattingOptions(FArchive& Ar) {
    bool bHasFormatOptions = false;
    Ar << bHasFormatOptions;
    if (!bHasFormatOptions)
        return;
    if (Ar.CustomVerAtLeast(FEditorObjectVersion::GUID, FEditorObjectVersion::AddedAlwaysSignNumberFormattingOption, EGame::GAME_UE4_19)) {
        bool bAlwaysSign = false;
        Ar << bAlwaysSign;
    }
    bool bUseGrouping = false;
    int8 RoundingMode = 0;
    int32 Digits[4] = {};
    Ar << bUseGrouping << RoundingMode << Digits[0] << Digits[1] << Digits[2] << Digits[3];
}

FText ReadCultureInvariantText(FArchive& Ar) {
    if (!Ar.CustomVerAtLeast(FEditorObjectVersion::GUID, FEditorObjectVersion::CultureInvariantTextSerializationKeyStability, EGame::GAME_UE4_23))
        return FText();
    bool bHasCultureInvariantString = false;
    Ar << bHasCultureInvariantString;
    if (!bHasCultureInvariantString)
        return FText();
    FString String;
    Ar << String;
    return FText::AsCultureInvariant(std::move(String));
}

FText ReadBaseText(FArchive& Ar) {
    FString Namespace, Key, Source;
    Ar << Namespace << Key << Source;
    if (!Ar.IsFilterEditorOnly()
        && Ar.CustomVerAtLeast(FFortniteMainBranchObjectVersion::GUID, FFortniteMainBranchObjectVersion::AddDevNotesToFText, EGame::GAME_UE5_8)) {
        FString DevNotes;
        Ar << DevNotes;
    }
    if (Ar.GetGame() == EGame::GAME_EmbersofTheUncrowned) {
        std::optional<FString> Decrypted = DecryptEmbersOfTheUncrownedString(Source);
        if (!Decrypted) {
            Ar.SetError(ErrorCode::InvalidData, "FText.EncryptedSource");
            return FText();
        }
        Source = std::move(*Decrypted);
    }
    return FText::MakeLocalized(std::move(Source), std::move(Namespace), std::move(Key));
}

//! Before FTEXT_HISTORY an FText is its source string, then its namespace and key, then its flags.
FText ReadTextBeforeHistory(FArchive& Ar) {
    FString Source, Namespace, Key;
    Ar << Source;
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::ADDED_NAMESPACE_AND_KEY_DATA_TO_FTEXT)
        Ar << Namespace << Key;
    uint32 Flags = 0;
    Ar << Flags;
    FText Result = FText::MakeLocalized(std::move(Source), std::move(Namespace), std::move(Key));
    Result.SetFlags(Flags);
    return Result;
}

//! Zeus adds a history type that stores only a numeric localization key.
constexpr ETextHistoryType ZeusLocalizedHistory = static_cast<ETextHistoryType>(22);

FText ReadTextHistory(FArchive& Ar, ETextHistoryType History, int32 Depth) {
    switch (History) {
    case ETextHistoryType::Base:
        return ReadBaseText(Ar);
    case ETextHistoryType::NamedFormat:
    case ETextHistoryType::OrderedFormat:
    case ETextHistoryType::ArgumentFormat: {
        FString Formatted = ReadText(Ar, Depth + 1).ToString();
        const int32 Count = Ar.ReadCount(1);
        for (int32 i = 0; i < Count && !Ar.IsError(); i++) {
            FFormatArgument Argument;
            if (History == ETextHistoryType::ArgumentFormat) {
                Argument = ReadFormatArgumentData(Ar, Depth);
            } else {
                if (History == ETextHistoryType::NamedFormat)
                    Ar << Argument.Name;
                else
                    Argument.Name = FString(std::to_string(i));
                Argument.Value = ReadFormatArgumentValue(Ar, Depth);
            }
            Formatted = Formatted.Replace(FString("{") + Argument.Name + FString("}"), Argument.Value, ESearchCase::CaseSensitive);
        }
        return FText::FromString(std::move(Formatted));
    }
    case ETextHistoryType::AsNumber:
    case ETextHistoryType::AsPercent:
    case ETextHistoryType::AsCurrency: {
        if (History == ETextHistoryType::AsCurrency && Ar.UEVer() >= EUnrealEngineObjectUE4Version::ADDED_CURRENCY_CODE_TO_FTEXT) {
            FString CurrencyCode;
            Ar << CurrencyCode;
        }
        FString Value = ReadFormatArgumentValue(Ar, Depth);
        SkipNumberFormattingOptions(Ar);
        FString TargetCulture;
        Ar << TargetCulture;
        return FText::FromString(std::move(Value));
    }
    case ETextHistoryType::AsDate:
    case ETextHistoryType::AsTime:
    case ETextHistoryType::AsDateTime: {
        constexpr int8 CustomDateTimeStyle = 5;
        int64 Ticks = 0;
        int8 Style = 0;
        Ar << Ticks << Style;
        if (History == ETextHistoryType::AsDateTime) {
            int8 TimeStyle = 0;
            Ar << TimeStyle;
            if (Style == CustomDateTimeStyle) {
                FString CustomPattern;
                Ar << CustomPattern;
            }
        }
        FString TimeZone, TargetCulture;
        if (History != ETextHistoryType::AsDate || Ar.UEVer() >= EUnrealEngineObjectUE4Version::FTEXT_HISTORY_DATE_TIMEZONE)
            Ar << TimeZone;
        Ar << TargetCulture;
        return FText::FromString(FString(std::to_string(Ticks)));
    }
    case ETextHistoryType::Transform: {
        FText Source = ReadText(Ar, Depth + 1);
        uint8 TransformType = 0;
        Ar << TransformType;
        return FText::FromString(TransformType == 0 ? Source.ToString().ToLower() : Source.ToString().ToUpper());
    }
    case ETextHistoryType::StringTableEntry: {
        FName TableId;
        FString Key;
        Ar << TableId << Key;
        if (isDeltaForce(Ar.GetGame()))
            Ar.SkipBytes(4);
        return FText::FromStringTable(TableId, std::move(Key));
    }
    case ETextHistoryType::TextGenerator: {
        FName GeneratorTypeId;
        Ar << GeneratorTypeId;
        if (!GeneratorTypeId.isNone())
            Ar.SkipBytes(Ar.ReadCount(1));
        return FText();
    }
    default:
        if (History == ZeusLocalizedHistory && Ar.GetGame() == EGame::GAME_Zeus) {
            uint64 Key = 0;
            Ar << Key;
            return FText::MakeLocalized(FString(), FString(), FString(std::to_string(Key)));
        }
        return ReadCultureInvariantText(Ar);
    }
}

FText ReadText(FArchive& Ar, int32 Depth) {
    if (Depth > MaxTextDepth) {
        Ar.SetError(ErrorCode::InvalidData, "FText.Depth");
        return FText();
    }
    if (Ar.UEVer() < EUnrealEngineObjectUE4Version::FTEXT_HISTORY)
        return ReadTextBeforeHistory(Ar);
    uint32 Flags = 0;
    int8 History = 0;
    Ar << Flags << History;
    FText Result = ReadTextHistory(Ar, static_cast<ETextHistoryType>(History), Depth);
    if (Ar.GetGame() == EGame::GAME_Splitgate2 || Ar.GetGame() == EGame::GAME_Empulse)
        Ar.SkipBytes(4);
    Result.SetFlags(Flags);
    return Result;
}

}

FArchive& FArchive::operator<<(FText& Value) {
    Value = ReadText(*this, 0);
    return *this;
}

}
