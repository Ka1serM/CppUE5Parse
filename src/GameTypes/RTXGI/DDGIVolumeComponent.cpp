#include "GameTypes/RTXGI/DDGIVolumeComponent.h"

namespace ue5parse::runtime {

int32 FDDGICustomVersion::Get(const FArchive& Ar) {
    const int32 Version = Ar.CustomVer(GUID);
    if (Version >= 0)
        return Version;
    if (Ar.GetGame() == EGame::GAME_MortalKombat1)
        return SaveLoadProbeDataIsOptional;
    if (Ar.GetGame() == EGame::GAME_ArcRaiders)
        return V5;
    return -1;
}

void UDDGIVolumeComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    const int32 Version = FDDGICustomVersion::Get(Ar);
    if (Ar.IsError() || Version < FDDGICustomVersion::SaveLoadProbeTextures)
        return;
    bool bProbesSerialized = true;
    if (Version >= FDDGICustomVersion::SaveLoadProbeDataIsOptional)
        Ar << bProbesSerialized;
    if (bProbesSerialized)
        Ar << Irradiance << Distance << Offsets << States;
}

}
