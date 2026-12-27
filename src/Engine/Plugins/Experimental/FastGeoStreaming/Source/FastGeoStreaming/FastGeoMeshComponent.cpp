#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoMeshComponent.h"

namespace ue5parse::runtime {

void FFastGeoMeshComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    Ar << OverrideMaterials;
}

}
