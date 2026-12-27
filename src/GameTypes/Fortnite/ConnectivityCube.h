#pragma once

#include <array>

#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"

#include "ConnectivityCube.generated.h"

namespace ue5parse::runtime {

struct FConnectivityCubeFace {
    int32 NumBits = 0;
    TArray<uint32> Words;
};

//! Fortnite saves one bit array for each of the six faces.
USTRUCT()
struct FConnectivityCube {
    GENERATED_BODY()

    bool Serialize(FArchive& Ar) {
        for (FConnectivityCubeFace& Face : Faces) {
            Ar << Face.NumBits;
            if (Face.NumBits < 0 || Face.NumBits / 8 > Ar.GetRemaining()) {
                Ar.SetError(ErrorCode::InvalidData, "FConnectivityCube.NumBits");
                return true;
            }
            Face.Words.SetNum((Face.NumBits + 31) / 32);
            for (uint32& Word : Face.Words)
                Ar << Word;
        }
        return true;
    }

    std::array<FConnectivityCubeFace, 6> Faces;
};

template <>
struct TStructOpsTypeTraits<FConnectivityCube> : TStructOpsTypeTraitsBase2<FConnectivityCube> {
    enum { WithSerializer = true };
};

}
