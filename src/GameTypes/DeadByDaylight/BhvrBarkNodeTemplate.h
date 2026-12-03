#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"
#include "GameTypes/OuterWorlds2/PropertyDataWithObjects.h"

#include "BhvrBarkNodeTemplate.generated.h"

namespace ue5parse::runtime {

//! Dead by Daylight saves whether the node is set and then the struct object and the node without a serial size.
USTRUCT()
struct FBhvrBarkNodeTemplate {
    GENERATED_BODY()
    UPROPERTY()
    FInstancedStruct Node;

    bool Serialize(FArchive& Ar) {
        if (Ar.GetGame() != EGame::GAME_DeadByDaylight)
            return false;
        bool bHasNode = false;
        Ar << bHasNode;
        if (!bHasNode || Ar.IsError())
            return true;
        FPackageIndex StructIndex;
        Ar << StructIndex;
        if (!Ar.IsError())
            SerializeStructByObject(Ar, StructIndex, Node);
        return true;
    }
};

template <>
struct TStructOpsTypeTraits<FBhvrBarkNodeTemplate> : TStructOpsTypeTraitsBase2<FBhvrBarkNodeTemplate> {
    enum { WithSerializer = true };
};

}
