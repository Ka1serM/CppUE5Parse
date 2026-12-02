#pragma once

#include "Engine/Source/Runtime/Core/Math/Matrix.h"
#include "Engine/Source/Runtime/Core/Math/Vector.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "SoftSetupCompiledData.generated.h"

namespace ue5parse::runtime {

//! Dead Island 2 saves the soft body particles and, when there are any, a count of four per transform matrix after the properties.
UCLASS()
class USoftSetupCompiledData : public UObject {
    GENERATED_BODY()
public:
    explicit USoftSetupCompiledData(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError() || Ar.GetGame() != EGame::GAME_DeadIsland2)
            return;
        TArray<FVector4f> Unused;
        Ar << Unused << Particles;
        if (Ar.IsError() || Particles.Num() == 0)
            return;
        int32 Count = 0;
        Ar << Count;
        const int32 NumTransforms = Count / 4;
        if (NumTransforms < 0 || static_cast<int64>(NumTransforms) * 64 > Ar.GetRemaining()) {
            Ar.SetError(ErrorCode::ReadPastEnd, "USoftSetupCompiledData.Transforms");
            return;
        }
        Transforms.SetNum(NumTransforms);
        for (FMatrix44f& Transform : Transforms)
            Ar << Transform;
    }

    TArray<FVector4f> Particles;
    TArray<FMatrix44f> Transforms;
};

}
