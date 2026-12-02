#include "Engine/Plugins/Wwise/Source/AkAudio/AkMediaAsset.h"

#include "Engine/Source/Runtime/Core/Serialization/Archive.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UnknownProperties.h"

namespace ue5parse::runtime {

void UAkMediaAsset::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    Ar << CurrentMediaAssetData;
    //! Gears of War: E-Day saves 2 bytes, a count, the media data and 8 or 16 bytes when TCCookedWithData is 1.
    if (Ar.GetGame() != EGame::GAME_GearsofWarEDay || GetLoadedBytePropertyValue(Ar, this, FName("TCCookedWithData")) != 1)
        return;
    Ar.SkipBytes(2);
    int32 Count = 0;
    Ar << Count;
    GearsofWarEDayData.Serialize(Ar);
    Ar.SkipBytes(Count == 2 ? 16 : 8);
}

}
