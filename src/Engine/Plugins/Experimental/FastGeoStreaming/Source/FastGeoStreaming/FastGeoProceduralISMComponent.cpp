#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoProceduralISMComponent.h"

namespace ue5parse::runtime {

void FFastGeoProceduralISMComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    Ar << NumInstances << NumCustomDataFloats << PrimitiveBoundsOverride;
    SerializeInstancedStaticMeshSceneProxyDesc(Ar, SceneProxyDesc);
}

}
