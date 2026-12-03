#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Component.h"

#include "StaticMeshComponent_TA.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UStaticMeshComponent_TA : public UComponent {
    GENERATED_BODY()
public:
    explicit UStaticMeshComponent_TA(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override;

    bool bIgnoreScriptAttach = false;
};

}
