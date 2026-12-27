#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoComponentCluster.h"

namespace ue5parse::runtime {

enum class EHLODGuidType : uint8 { None, Standalone, Custom };

class FFastGeoHLOD : public FFastGeoComponentCluster {
public:
    using Super = FFastGeoComponentCluster;

    void Serialize(FArchive& Ar) override;

    bool bRequireWarmup = false;
    FGuid SourceCellGuid;
    FGuid StandaloneHLODGuid;
    FGuid CustomHLODGuid;

private:
    void SerializeTypedHLODGuid(FArchive& Ar);
};

}
