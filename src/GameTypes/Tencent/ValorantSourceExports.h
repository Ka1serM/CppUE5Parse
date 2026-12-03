#pragma once

#include "Engine/Source/Runtime/Engine/Engine/DataAsset.h"
#include "Engine/Source/Runtime/Engine/Engine/DataTable.h"

#include "ValorantSourceExports.generated.h"

namespace ue5parse::runtime {

UCLASS()
class USGDataTable : public UDataTable {
    GENERATED_BODY()
public:
    explicit USGDataTable(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

UCLASS()
class UCVAstDataAsset : public UDataAsset {
    GENERATED_BODY()
public:
    explicit UCVAstDataAsset(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

UCLASS()
class USGWeaponShootDataAsset : public UDataAsset {
    GENERATED_BODY()
public:
    explicit USGWeaponShootDataAsset(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

UCLASS()
class USGWeaponMeleeDataAsset : public UDataAsset {
    GENERATED_BODY()
public:
    explicit USGWeaponMeleeDataAsset(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

}
