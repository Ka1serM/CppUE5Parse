#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "LuaScript.generated.h"

namespace ue5parse::runtime {

//! Ace Combat 8 keeps the source of its Lua scripts in the Code property.
UCLASS()
class ULuaScript : public UObject {
    GENERATED_BODY()
public:
    explicit ULuaScript(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    UPROPERTY()
    FString Code;
};

}
