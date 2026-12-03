#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"

#include "DecalChannels.generated.h"

namespace ue5parse::runtime {

//! Marvel Rivals saves no data for the decal channels.
USTRUCT()
struct FDecalChannels {
    GENERATED_BODY()

    bool Serialize(FArchive& Ar) { return Ar.GetGame() == EGame::GAME_MarvelRivals; }
};

template <>
struct TStructOpsTypeTraits<FDecalChannels> : TStructOpsTypeTraitsBase2<FDecalChannels> {
    enum { WithSerializer = true };
};

}
