#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoComponentCluster.h"

namespace ue5parse::runtime {

void FFastGeoComponentCluster::Serialize(FArchive& Ar) {
    const EGame Game = Ar.GetGame();
    Ar << Name << ComponentClusterIndex;
    if (Game == EGame::GAME_GearsofWarEDay)
        Ar.SkipBytes(16);
    Ar << StaticMeshComponents;
    if (Game == EGame::GAME_WutheringWaves)
        return;
    Ar << InstancedStaticMeshComponents;
    if (Game == EGame::GAME_SilverPalace)
        return;
    if (Game == EGame::GAME_Splitgate2) {
        Ar << DecalComponents;
        return;
    }
    Ar << SkinnedMeshComponents << InstancedSkinnedMeshComponents;
    if (Game >= EGame::GAME_UE5_7)
        Ar << ProceduralISMComponents;
    if (Game >= EGame::GAME_UE5_8 || Game == EGame::GAME_PhantomBladeZero)
        Ar << DecalComponents;
    if (Game >= EGame::GAME_UE5_8)
        Ar << RectLightComponents << SpotLightComponents << PointLightComponents;
}

}
