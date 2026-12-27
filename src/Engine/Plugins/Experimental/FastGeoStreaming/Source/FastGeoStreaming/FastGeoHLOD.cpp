#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoHLOD.h"

namespace ue5parse::runtime {

void FFastGeoHLOD::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.GetGame() == EGame::GAME_GearsofWarEDay) {
        Ar.SkipBytes(72);
        return;
    }
    Ar << bRequireWarmup << SourceCellGuid;
    if (Ar.GetGame() >= EGame::GAME_UE5_8) {
        SerializeTypedHLODGuid(Ar);
        return;
    }
    Ar << StandaloneHLODGuid;
    if (Ar.GetGame() >= EGame::GAME_UE5_7)
        Ar << CustomHLODGuid;
}

void FFastGeoHLOD::SerializeTypedHLODGuid(FArchive& Ar) {
    FGuid HLODGuid;
    EHLODGuidType HLODGuidType = EHLODGuidType::None;
    Ar << HLODGuid << HLODGuidType;
    if (HLODGuidType == EHLODGuidType::Standalone)
        StandaloneHLODGuid = HLODGuid;
    if (HLODGuidType == EHLODGuidType::Custom)
        CustomHLODGuid = HLODGuid;
}

}
