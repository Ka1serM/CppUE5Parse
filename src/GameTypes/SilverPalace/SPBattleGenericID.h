#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"

#include "SPBattleGenericID.generated.h"

namespace ue5parse::runtime {

//! Silver Palace saves the battle ID as raw property values.
USTRUCT()
struct FSPBattleGenericID {
    GENERATED_BODY()

    bool Serialize(FArchive& Ar) {
        if (Ar.GetGame() != EGame::GAME_SilverPalace)
            return false;
        StaticStruct()->SerializeRawProperties(Ar, this);
        return true;
    }
};

template <>
struct TStructOpsTypeTraits<FSPBattleGenericID> : TStructOpsTypeTraitsBase2<FSPBattleGenericID> {
    enum { WithSerializer = true };
};

}
