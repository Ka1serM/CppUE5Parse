#pragma once

#include "Engine/Source/Runtime/Engine/Components/StaticMeshComponent.h"

#include "AudioCustomMeshComponent.generated.h"

namespace ue5parse::runtime {

//! Dead by Daylight uses the mesh of this component only for audio, so it does not draw it.
UCLASS()
class UAudioCustomMeshComponent : public UStaticMeshComponent {
    GENERATED_BODY()
public:
    explicit UAudioCustomMeshComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.GetGame() == EGame::GAME_DeadByDaylight)
            bRenderInMainPass = false;
    }
};

}
