#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"

#include "FP32.generated.h"

namespace ue5parse::runtime {

//! March of Giants saves the first two properties of the fixed point struct as raw values in reverse order.
USTRUCT()
struct FFP32 {
    GENERATED_BODY()

    bool Serialize(FArchive& Ar) {
        if (Ar.GetGame() != EGame::GAME_MarchofGiants)
            return false;
        constexpr FRawPropertyRange Ranges[] = {{0, 2}};
        StaticStruct()->SerializeRawProperties(Ar, this, Ranges, RAW_Reverse | RAW_RawValues);
        return true;
    }
};

template <>
struct TStructOpsTypeTraits<FFP32> : TStructOpsTypeTraitsBase2<FFP32> {
    enum { WithSerializer = true };
};

}
