#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoComponent.h"

namespace ue5parse::runtime {

void FFastGeoComponent::Serialize(FArchive& Ar) {
    Ar << ComponentIndex;
    if (Ar.GetGame() == EGame::GAME_GearsofWarEDay)
        Ar.SkipBytes(8);
    Ar << LocalTransform << WorldTransform;
    if (Ar.GetGame() >= EGame::GAME_UE5_8 || Ar.GetGame() == EGame::GAME_GearsofWarEDay)
        Ar << DetailMode;
}

}
