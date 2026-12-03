#pragma once

#include "Engine/Source/Runtime/Core/Math/Color.h"
#include "Engine/Source/Runtime/Core/Math/Vector.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/ObjectPtr.h"

#include "TCNamedParam.generated.h"

namespace ue5parse::runtime {

//! Gears of War: E-Day saves a named param as a flag, the name, the key, the value of the type in the struct name and a flag.
template <class TParam>
bool SerializeTCNamedParam(FArchive& Ar, TParam& Param) {
    if (Ar.GetGame() != EGame::GAME_GearsofWarEDay)
        return false;
    bool bUnknown = false;
    Ar << Param.bHasDefaultValue << Param.ParamName << Param.Key << Param.Value << bUnknown;
    return true;
}

USTRUCT()
struct FTCPresentationCueNamedParam_Vector {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    FVector Value;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCPresentationCueNamedParam_Vector> : TStructOpsTypeTraitsBase2<FTCPresentationCueNamedParam_Vector> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FTCPresentationCueNamedParam_Float {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    float Value = 0;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCPresentationCueNamedParam_Float> : TStructOpsTypeTraitsBase2<FTCPresentationCueNamedParam_Float> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FTCPresentationCueNamedParam_LinearColor {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    FLinearColor Value;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCPresentationCueNamedParam_LinearColor> : TStructOpsTypeTraitsBase2<FTCPresentationCueNamedParam_LinearColor> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FTCPresentationCueNamedParam_Bool {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    bool Value = false;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCPresentationCueNamedParam_Bool> : TStructOpsTypeTraitsBase2<FTCPresentationCueNamedParam_Bool> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FTCPresentationCueNamedParam_Texture {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    TObjectPtr<UObject> Value = nullptr;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCPresentationCueNamedParam_Texture> : TStructOpsTypeTraitsBase2<FTCPresentationCueNamedParam_Texture> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FTCPresentationCueNamedParam_Vector2D {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    FVector2D Value;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCPresentationCueNamedParam_Vector2D> : TStructOpsTypeTraitsBase2<FTCPresentationCueNamedParam_Vector2D> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FTCPresentationCueNamedParam_Material {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    TObjectPtr<UObject> Value = nullptr;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCPresentationCueNamedParam_Material> : TStructOpsTypeTraitsBase2<FTCPresentationCueNamedParam_Material> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FTCPresentationCueNamedParam_StaticMesh {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    TObjectPtr<UObject> Value = nullptr;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCPresentationCueNamedParam_StaticMesh> : TStructOpsTypeTraitsBase2<FTCPresentationCueNamedParam_StaticMesh> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FTCGameplayBlackboardNamedParam_Float {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    float Value = 0;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCGameplayBlackboardNamedParam_Float> : TStructOpsTypeTraitsBase2<FTCGameplayBlackboardNamedParam_Float> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FTCGameplayBlackboardNamedParam_Vector {
    GENERATED_BODY()
    UPROPERTY()
    bool bHasDefaultValue = false;
    UPROPERTY()
    FName ParamName;
    UPROPERTY()
    FName Key;
    UPROPERTY()
    FVector Value;

    bool Serialize(FArchive& Ar) { return SerializeTCNamedParam(Ar, *this); }
};

template <>
struct TStructOpsTypeTraits<FTCGameplayBlackboardNamedParam_Vector> : TStructOpsTypeTraitsBase2<FTCGameplayBlackboardNamedParam_Vector> {
    enum { WithSerializer = true };
};

}
