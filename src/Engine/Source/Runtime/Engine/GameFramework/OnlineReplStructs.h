#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"

#include "OnlineReplStructs.generated.h"

namespace ue5parse::runtime {

USTRUCT()
struct FUniqueNetIdRepl {
    GENERATED_BODY()

    bool Serialize(FArchive& Ar) {
        int32 Size = 0;
        Ar << Size;
        if (Size > 0)
            Ar << Type << Contents;
        return true;
    }

    FName Type;
    FString Contents;
};

template <>
struct TStructOpsTypeTraits<FUniqueNetIdRepl> : TStructOpsTypeTraitsBase2<FUniqueNetIdRepl> {
    enum { WithSerializer = true };
};

}
