#pragma once

#include "GameTypes/OuterWorlds2/PropertyDataWithObjects.h"

#include "ArcRaidersStructs.generated.h"

namespace ue5parse::runtime {

//! Arc Raiders saves the gameplay effect version as one raw byte.
USTRUCT()
struct FGameplayEffectVersion {
    GENERATED_BODY()
    UPROPERTY()
    uint8 CurrentVersion = 0;

    bool Serialize(FArchive& Ar) {
        if (Ar.GetGame() != EGame::GAME_ArcRaiders)
            return false;
        Ar << CurrentVersion;
        return true;
    }
};

template <>
struct TStructOpsTypeTraits<FGameplayEffectVersion> : TStructOpsTypeTraitsBase2<FGameplayEffectVersion> {
    enum { WithSerializer = true };
};

//! Arc Raiders has a class and a struct named AISensingStatusTransition, so the mappings name the struct AISensingStatusTransitionStruct.
USTRUCT()
struct FAISensingStatusTransition {
    GENERATED_BODY()
    UPROPERTY()
    FInstancedStruct Properties;

    bool Serialize(FArchive& Ar) {
        if (Ar.GetGame() != EGame::GAME_ArcRaiders)
            return false;
        SerializeStructFallback(Ar, FName("AISensingStatusTransitionStruct"), Properties);
        return true;
    }
};

template <>
struct TStructOpsTypeTraits<FAISensingStatusTransition> : TStructOpsTypeTraitsBase2<FAISensingStatusTransition> {
    enum { WithSerializer = true };
};

}
