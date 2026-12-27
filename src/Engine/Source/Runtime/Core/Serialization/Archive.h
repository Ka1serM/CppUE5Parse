#pragma once

#include <cstring>
#include <span>
#include <type_traits>

#include "CppUE5Parse/Core/ByteReader.h"
#include "CppUE5Parse/Core/FGuid.h"
#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/Core/Versions.h"
#include "Engine/Source/Runtime/Core/Containers/EnumAsByte.h"
#include "Engine/Source/Runtime/Core/Containers/Map.h"
#include "Engine/Source/Runtime/Core/Containers/UnrealString.h"
#include "Engine/Source/Runtime/Core/Math/UnrealMath.h"
#include "Engine/Source/Runtime/Core/UObject/NameTypes.h"

namespace ue5parse::runtime {

class UObject;
class FObjectPtr;
class FText;
struct FSoftObjectPath;
struct FSoftObjectPtr;
struct FWeakObjectPtr;
class FLinkerLoad;
class FUnknownProperties;
class FSerializedProperties;

using FGuid = ue5parse::FGuid;

class FArchive {
public:
    FArchive() = default;
    virtual ~FArchive() = default;
    FArchive(const FArchive&) = delete;
    FArchive& operator=(const FArchive&) = delete;

    virtual void Serialize(void* Data, int64 Length) = 0;
    virtual int64 Tell() const = 0;
    virtual int64 TotalSize() const = 0;
    virtual void Seek(int64 InPos) = 0;
    bool AtEnd() const { return Tell() >= TotalSize(); }
    int64 GetRemaining() const { return TotalSize() - Tell(); }

    virtual FArchive& operator<<(FName& Value);
    virtual FArchive& operator<<(UObject*& Value);
    virtual FArchive& operator<<(FObjectPtr& Value);
    virtual FArchive& operator<<(FSoftObjectPath& Value);
    virtual FArchive& operator<<(FSoftObjectPtr& Value);
    virtual FArchive& operator<<(FWeakObjectPtr& Value);
    virtual FArchive& operator<<(FText& Value);
    virtual FLinkerLoad* GetLinker() { return nullptr; }
    virtual FUnknownProperties* GetUnknownProperties() { return nullptr; }
    virtual FSerializedProperties* GetSerializedProperties() { return nullptr; }
    virtual std::span<const std::byte> ReadView(int64 Length) {
        SetError(ErrorCode::InvalidData, "FArchive.ReadView");
        return {};
    }

    bool UseUnversionedPropertySerialization() const { return bUnversionedProperties; }
    bool IsUnversioned() const { return bUnversioned; }
    bool IsFilterEditorOnly() const { return bFilterEditorOnly; }
    //! CUE4Parse raw mode: each property in order without a tag, own properties before the properties of the super struct.
    bool UseRawPropertySerialization() const { return bRawProperties; }
    EGame GetGame() const { return Game; }
    FPackageFileVersion UEVer() const { return PackageFileVersion; }
    int32 CustomVer(const FGuid& Key) const;
    bool CustomVerAtLeast(const FGuid& Key, int32 Version, EGame Since) const;
    virtual int64 GetCookedPosition() const { return Tell(); }
    virtual int64 GetExportChunkPosition() const { return -1; }

    void SetUEVer(FPackageFileVersion InVersion) { PackageFileVersion = InVersion; }
    void SetCustomVersions(std::span<const FCustomVersion> InCustomVersions) { CustomVersions = InCustomVersions; }
    void SetUseUnversionedPropertySerialization(bool bInUnversioned) { bUnversionedProperties = bInUnversioned; }
    void SetUnversioned(bool bInUnversioned) { bUnversioned = bInUnversioned; }
    void SetFilterEditorOnly(bool bInFilterEditorOnly) { bFilterEditorOnly = bInFilterEditorOnly; }
    void SetUseRawPropertySerialization(bool bInRawProperties) { bRawProperties = bInRawProperties; }
    void SetGame(EGame InGame) {
        Game = InGame;
        PackageFileVersion = getPackageFileVersion(InGame);
    }
    void CopyStateFrom(const FArchive& Other) {
        PackageFileVersion = Other.PackageFileVersion;
        CustomVersions = Other.CustomVersions;
        bUnversionedProperties = Other.bUnversionedProperties;
        bUnversioned = Other.bUnversioned;
        bFilterEditorOnly = Other.bFilterEditorOnly;
        bRawProperties = Other.bRawProperties;
        Game = Other.Game;
    }

    bool IsError() const { return bError; }
    void ClearError() {
        bError = false;
        ErrorInfo = Error{};
    }
    const Error& GetError() const { return ErrorInfo; }
    void SetError(ErrorCode Code, const char* Where) {
        if (bError)
            return;
        bError = true;
        ErrorInfo = Error{Code, Where, static_cast<uint64>(Tell())};
    }

    int32 ReadCount(int32 MinElementSize = 1) {
        int32 Count = 0;
        Serialize(&Count, sizeof(Count));
        if (IsError())
            return 0;
        if (Count < 0) {
            SetError(ErrorCode::InvalidData, "FArchive.ReadCount");
            return 0;
        }
        if (MinElementSize > 0 && static_cast<int64>(Count) > GetRemaining() / MinElementSize) {
            SetError(ErrorCode::ReadPastEnd, "FArchive.ReadCount");
            return 0;
        }
        return Count;
    }
    FString ReadUtf8String();
    void SkipBytes(int64 Count) {
        if (Count < 0 || Count > GetRemaining()) {
            SetError(ErrorCode::ReadPastEnd, "FArchive.SkipBytes");
            return;
        }
        Seek(Tell() + Count);
    }
    template <class T>
        requires std::is_trivially_copyable_v<T>
    T Read() {
        T Value{};
        Serialize(&Value, sizeof(T));
        return Value;
    }

private:
    FPackageFileVersion PackageFileVersion = getPackageFileVersion(EGame::GAME_UE5_LATEST);
    std::span<const FCustomVersion> CustomVersions;
    bool bUnversionedProperties = true;
    bool bUnversioned = true;
    bool bFilterEditorOnly = true;
    bool bRawProperties = false;
    EGame Game = EGame::GAME_UE5_LATEST;
    bool bError = false;
    Error ErrorInfo{};
};

class FMemoryReaderView : public FArchive {
public:
    explicit FMemoryReaderView(std::span<const std::byte> InBytes) : Bytes(InBytes) {}

    void Serialize(void* Data, int64 Length) override {
        if (Length == 0)
            return;
        if (IsError() || Length < 0 || static_cast<uint64>(Length) > Bytes.size() - Offset) {
            std::memset(Data, 0, Length > 0 ? static_cast<std::size_t>(Length) : 0);
            SetError(ErrorCode::ReadPastEnd, "FMemoryReaderView.Serialize");
            return;
        }
        std::memcpy(Data, Bytes.data() + Offset, static_cast<std::size_t>(Length));
        Offset += static_cast<std::size_t>(Length);
    }
    int64 Tell() const override { return static_cast<int64>(Offset); }
    int64 TotalSize() const override { return static_cast<int64>(Bytes.size()); }
    void Seek(int64 InPos) override {
        if (InPos < 0 || static_cast<uint64>(InPos) > Bytes.size()) {
            SetError(ErrorCode::ReadPastEnd, "FMemoryReaderView.Seek");
            return;
        }
        Offset = static_cast<std::size_t>(InPos);
    }
    std::span<const std::byte> ReadView(int64 Length) override {
        if (IsError() || Length < 0 || static_cast<uint64>(Length) > Bytes.size() - Offset) {
            SetError(ErrorCode::ReadPastEnd, "FMemoryReaderView.ReadView");
            return {};
        }
        std::span<const std::byte> View = Bytes.subspan(Offset, static_cast<std::size_t>(Length));
        Offset += static_cast<std::size_t>(Length);
        return View;
    }
    using FArchive::operator<<;
    FArchive& operator<<(FName& Value) override;

private:
    std::span<const std::byte> Bytes;
    std::size_t Offset = 0;
};

template <class T>
    requires(std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) || std::is_enum_v<T>
inline FArchive& operator<<(FArchive& Ar, T& Value) {
    Ar.Serialize(&Value, sizeof(T));
    return Ar;
}
inline FArchive& operator<<(FArchive& Ar, bool& Value) {
    uint32 Stored = 0;
    Ar.Serialize(&Stored, sizeof(Stored));
    if (Stored > 1)
        Ar.SetError(ErrorCode::InvalidData, "FArchive.bool");
    Value = Stored != 0;
    return Ar;
}
FArchive& operator<<(FArchive& Ar, FString& Value);
template <class TEnum>
FArchive& operator<<(FArchive& Ar, TEnumAsByte<TEnum>& Value) {
    uint8 Byte = Value.GetIntValue();
    Ar.Serialize(&Byte, 1);
    Value = TEnumAsByte<TEnum>(Byte);
    return Ar;
}
inline FArchive& operator<<(FArchive& Ar, FGuid& Value) {
    return Ar << Value.a << Value.b << Value.c << Value.d;
}

//! Packages saved before large world coordinates store the double types as floats.
template <class T>
FArchive& SerializeReal(FArchive& Ar, T& Value) {
    if constexpr (std::is_same_v<T, double>) {
        if (Ar.UEVer() < EUnrealEngineObjectUE5Version::LARGE_WORLD_COORDINATES) {
            float Stored = static_cast<float>(Value);
            Ar << Stored;
            Value = Stored;
            return Ar;
        }
    }
    return Ar << Value;
}
template <class T, class... TRest>
FArchive& SerializeReals(FArchive& Ar, T& Value, TRest&... Rest) {
    SerializeReal(Ar, Value);
    if constexpr (sizeof...(Rest) > 0)
        SerializeReals(Ar, Rest...);
    return Ar;
}

template <class T>
FArchive& operator<<(FArchive& Ar, TVector<T>& V) {
    return SerializeReals(Ar, V.X, V.Y, V.Z);
}
template <class T>
FArchive& operator<<(FArchive& Ar, TVector2<T>& V) {
    return SerializeReals(Ar, V.X, V.Y);
}
template <class T>
FArchive& operator<<(FArchive& Ar, TVector4<T>& V) {
    return SerializeReals(Ar, V.X, V.Y, V.Z, V.W);
}
//! UE3 stores a rotator as int32 Unreal rotation units, 65536 for 360 degrees.
template <class T>
FArchive& SerializeLegacyRotator(FArchive& Ar, TRotator<T>& R) {
    constexpr T DegreesPerUnit = T(360) / T(65536);
    for (T* Component : {&R.Pitch, &R.Yaw, &R.Roll}) {
        int32 Units = static_cast<int32>(*Component / DegreesPerUnit);
        Ar << Units;
        *Component = static_cast<T>(Units) * DegreesPerUnit;
    }
    return Ar;
}
template <class T>
FArchive& operator<<(FArchive& Ar, TRotator<T>& R) {
    if (Ar.GetGame() < EGame::GAME_UE4_0)
        return SerializeLegacyRotator(Ar, R);
    return SerializeReals(Ar, R.Pitch, R.Yaw, R.Roll);
}
template <class T>
FArchive& operator<<(FArchive& Ar, TQuat<T>& Q) {
    return SerializeReals(Ar, Q.X, Q.Y, Q.Z, Q.W);
}
template <class T>
FArchive& operator<<(FArchive& Ar, TTransform<T>& Transform) {
    return Ar << Transform.Rotation << Transform.Translation << Transform.Scale3D;
}
template <class T>
FArchive& operator<<(FArchive& Ar, TPlane<T>& P) {
    return SerializeReals(Ar, P.X, P.Y, P.Z, P.W);
}
template <class T>
FArchive& operator<<(FArchive& Ar, TMatrix<T>& M) {
    for (int32 i = 0; i < 4; i++)
        for (int32 j = 0; j < 4; j++)
            SerializeReal(Ar, M.M[i][j]);
    return Ar;
}
template <class T>
FArchive& operator<<(FArchive& Ar, TBox<T>& Box) {
    return Ar << Box.Min << Box.Max << Box.IsValid;
}
template <class T>
FArchive& operator<<(FArchive& Ar, TBox2<T>& Box) {
    uint8 Valid = 0;
    Ar << Box.Min << Box.Max << Valid;
    Box.bIsValid = Valid != 0;
    return Ar;
}
template <class T>
FArchive& operator<<(FArchive& Ar, TSphere<T>& Sphere) {
    Ar << Sphere.Center;
    return SerializeReal(Ar, Sphere.W);
}
template <class T>
FArchive& operator<<(FArchive& Ar, TBoxSphereBounds<T>& Bounds) {
    Ar << Bounds.Origin << Bounds.BoxExtent;
    return SerializeReal(Ar, Bounds.SphereRadius);
}
template <class T>
FArchive& operator<<(FArchive& Ar, TIntPoint<T>& P) {
    return Ar << P.X << P.Y;
}
template <class T>
FArchive& operator<<(FArchive& Ar, TIntVector2<T>& V) {
    return Ar << V.X << V.Y;
}
template <class T>
FArchive& operator<<(FArchive& Ar, TIntVector3<T>& V) {
    return Ar << V.X << V.Y << V.Z;
}
template <class T>
FArchive& operator<<(FArchive& Ar, TIntVector4<T>& V) {
    return Ar << V.X << V.Y << V.Z << V.W;
}
inline FArchive& operator<<(FArchive& Ar, FColor& C) {
    Ar.Serialize(&C, sizeof(FColor));
    return Ar;
}
inline FArchive& operator<<(FArchive& Ar, FLinearColor& C) {
    return Ar << C.R << C.G << C.B << C.A;
}

template <class T>
FArchive& operator<<(FArchive& Ar, TArray<T>& Array) {
    int32 Count = Ar.ReadCount(1);
    Array.Empty(Count);
    //! UE reads elements of one byte raw, so a bool array element is a single byte.
    if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) {
        if (Count > 0 && static_cast<int64>(Count) * static_cast<int64>(sizeof(T)) > Ar.GetRemaining()) {
            Ar.SetError(ErrorCode::ReadPastEnd, "FArchive.TArray");
            return Ar;
        }
        Array.AddUninitialized(Count);
        Ar.Serialize(Array.GetData(), static_cast<int64>(Count) * sizeof(T));
        return Ar;
    }
    for (int32 i = 0; i < Count && !Ar.IsError(); i++) {
        T& Element = Array[Array.AddDefaulted()];
        Ar << Element;
    }
    if (Ar.IsError())
        Array.Empty();
    return Ar;
}

template <class KeyType, class ValueType>
FArchive& operator<<(FArchive& Ar, TPair<KeyType, ValueType>& Pair) {
    return Ar << Pair.Key << Pair.Value;
}

template <class KeyType, class ValueType>
FArchive& operator<<(FArchive& Ar, TMap<KeyType, ValueType>& Map) {
    int32 Count = Ar.ReadCount(1);
    Map.Empty(Count);
    for (int32 i = 0; i < Count && !Ar.IsError(); i++) {
        KeyType Key{};
        Ar << Key;
        Ar << Map.Add(Key);
    }
    if (Ar.IsError())
        Map.Empty();
    return Ar;
}

template <class ElementType>
FArchive& operator<<(FArchive& Ar, TSet<ElementType>& Set) {
    int32 Count = Ar.ReadCount(1);
    Set.Empty(Count);
    for (int32 i = 0; i < Count && !Ar.IsError(); i++) {
        ElementType Element{};
        Ar << Element;
        Set.Add(std::move(Element));
    }
    if (Ar.IsError())
        Set.Empty();
    return Ar;
}

template <class T>
    requires std::is_trivially_copyable_v<T>
void BulkSerialize(FArchive& Ar, TArray<T>& Array) {
    int32 SerializedElementSize = 0;
    Ar << SerializedElementSize;
    if (!Ar.IsError() && SerializedElementSize != static_cast<int32>(sizeof(T))) {
        Ar.SetError(ErrorCode::InvalidData, "BulkSerialize.ElementSize");
        return;
    }
    int32 Count = Ar.ReadCount(static_cast<int32>(sizeof(T)));
    Array.Empty(Count);
    if (Count == 0)
        return;
    Array.AddUninitialized(Count);
    Ar.Serialize(Array.GetData(), static_cast<int64>(Count) * sizeof(T));
    if (Ar.IsError())
        Array.Empty();
}

template <class T>
    requires std::is_trivially_copyable_v<T>
void SerializeRaw(FArchive& Ar, TArray<T>& Array, int32 Count) {
    Array.Empty(Count);
    if (Count <= 0)
        return;
    if (static_cast<int64>(Count) * static_cast<int64>(sizeof(T)) > Ar.GetRemaining()) {
        Ar.SetError(ErrorCode::ReadPastEnd, "SerializeRaw");
        return;
    }
    Array.AddUninitialized(Count);
    Ar.Serialize(Array.GetData(), static_cast<int64>(Count) * sizeof(T));
}

}
