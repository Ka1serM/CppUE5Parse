#pragma once

#include "GameTypes/OuterWorlds2/PropertyDataWithObjects.h"

#include "GameplayEventFunction.generated.h"

namespace ue5parse::runtime {

//! Fortnite saves the tagged properties of the struct and then an array of structs of the element struct.
template <class TStruct>
void SerializeTaggedStructWithArray(FArchive& Ar, TStruct& Value, FName ElementStructName, TArray<FInstancedStruct>& Elements) {
    TStruct::StaticStruct()->SerializeTaggedProperties(Ar, reinterpret_cast<uint8*>(&Value));
    const int32 Count = Ar.ReadCount(1);
    Elements.Empty(Count);
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++)
        SerializeStructFallback(Ar, ElementStructName, Elements[Elements.AddDefaulted()]);
}

USTRUCT()
struct FGameplayEventFunction {
    GENERATED_BODY()
    UPROPERTY()
    TArray<FInstancedStruct> Functions;

    bool Serialize(FArchive& Ar) {
        SerializeTaggedStructWithArray(Ar, *this, FName("GameplayEventHandlerFunctions"), Functions);
        return true;
    }
};

template <>
struct TStructOpsTypeTraits<FGameplayEventFunction> : TStructOpsTypeTraitsBase2<FGameplayEventFunction> {
    enum { WithSerializer = true };
};

USTRUCT()
struct FGameplayEventDescriptor {
    GENERATED_BODY()
    UPROPERTY()
    TArray<FInstancedStruct> Functions;

    bool Serialize(FArchive& Ar) {
        SerializeTaggedStructWithArray(Ar, *this, FName("GameplayEventDefinition"), Functions);
        return true;
    }
};

template <>
struct TStructOpsTypeTraits<FGameplayEventDescriptor> : TStructOpsTypeTraitsBase2<FGameplayEventDescriptor> {
    enum { WithSerializer = true };
};

}
