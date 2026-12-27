#pragma once

#include "Engine/Source/Runtime/Engine/Engine/BlueprintGeneratedClass.h"
#include "Engine/Source/Runtime/Engine/Engine/DataTable.h"
#include "Engine/Source/Runtime/Engine/Engine/StaticMesh.h"
#include "Engine/Source/Runtime/Engine/Engine/Texture2D.h"
#include "Engine/Source/Runtime/Engine/Materials/MaterialInstanceConstant.h"

#include "DeltaForceClasses.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UDataTableDeltaReadOnlyTable : public UDataTable {
    GENERATED_BODY()
};

UCLASS()
class UTexture2DSpriteAtlas : public UTexture2D {
    GENERATED_BODY()
};

UCLASS()
class UVirtualMaterialInstanceConstant : public UMaterialInstanceConstant {
    GENERATED_BODY()
};

UCLASS()
class UStaticLabelMesh : public UStaticMesh {
    GENERATED_BODY()
};

UCLASS()
class UMultiBodyStaticMesh : public UStaticMesh {
    GENERATED_BODY()
};

UCLASS()
class USMBlueprintGeneratedClass : public UBlueprintGeneratedClass {
    GENERATED_BODY()
};

UCLASS()
class USMNodeBlueprintGeneratedClass : public UBlueprintGeneratedClass {
    GENERATED_BODY()
};

}
