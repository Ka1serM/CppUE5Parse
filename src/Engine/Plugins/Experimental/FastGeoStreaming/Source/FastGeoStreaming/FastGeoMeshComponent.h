#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoPrimitiveComponent.h"

namespace ue5parse::runtime {

class UMaterialInterface;

class FFastGeoMeshComponent : public FFastGeoPrimitiveComponent {
public:
    using Super = FFastGeoPrimitiveComponent;

    void Serialize(FArchive& Ar) override;

    TArray<TObjectPtr<UMaterialInterface>> OverrideMaterials;
};

}
