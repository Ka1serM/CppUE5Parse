#include "Engine/Source/Runtime/Engine/Sound/SoundCue.h"

#include "Engine/Source/Runtime/Engine/EngineUtils.h"

namespace ue5parse::runtime {

void USoundCue::SerializeLegacyEditorData(FArchive& Ar) {
    //! Scourge: Outbreak removes the editor data.
    if (Ar.GetGame() == EGame::GAME_ScourgeOutbreak || Ar.UEVer() < EUnrealEngineObjectUE3Version::CHANGED_COMPRESSION_CHUNK_SIZE_TO_128)
        return;
    const int32 Count = Ar.ReadCount(12);
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++) {
        UObject* SoundNode = nullptr;
        int32 NodePosX = 0;
        int32 NodePosY = 0;
        Ar << SoundNode << NodePosX << NodePosY;
    }
}

void USoundCue::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    if (Ar.GetGame() < EGame::GAME_UE4_0) {
        SerializeLegacyEditorData(Ar);
        return;
    }
    //! Older packages keep the graph only in editor builds, which cooked data never targets.
    if (Ar.UEVer() < EUnrealEngineObjectUE4Version::COOKED_ASSETS_IN_EDITOR_SUPPORT)
        return;
    FStripDataFlags StripFlags(Ar);
    if (StripFlags.IsEditorDataStripped())
        return;
    UObject* Graph = nullptr;
    Ar << Graph;
    SoundCueGraph = reinterpret_cast<UEdGraph*>(Graph);
}

}
