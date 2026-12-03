#include "Engine/Source/Runtime/Engine/Sound/SoundNodeWave.h"

namespace ue5parse::runtime {

void USoundNodeWave::Serialize(FArchive& Ar) {
    using V3 = EUnrealEngineObjectUE3Version;
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    if (Ar.UEVer() < V3::ADDED_CACHED_COOKED_PC_DATA) {
        FName FileType;
        Ar << FileType;
    }
    if (Ar.UEVer() >= V3::UPDATED_SOUND_NODE_WAVE && Ar.UEVer() < V3::CLEANUP_SOUNDNODEWAVE) {
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(sizeof(int32))) * sizeof(int32));
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(sizeof(int32))) * sizeof(int32));
    }
    //! APB Reloaded writes 8 more bytes before the bulk data header of the raw data.
    if (Ar.GetGame() == EGame::GAME_APBReloaded)
        Ar.SkipBytes(8);
    RawData.Serialize(Ar);
    if (Ar.UEVer() >= V3::ADDED_RAW_SURROUND_DATA && Ar.UEVer() < V3::UPDATED_SOUND_NODE_WAVE) {
        const int32 NumChannels = Ar.ReadCount(16);
        for (int32 Index = 0; Index < NumChannels && !Ar.IsError(); Index++)
            FByteBulkData().Serialize(Ar);
    }
    if (Ar.UEVer() >= V3::ADDED_NUM_CHANNELS && Ar.UEVer() < V3::CLEANUP_SOUNDNODEWAVE)
        Ar.SkipBytes(sizeof(int32));
    if (Ar.UEVer() >= V3::ADDED_CACHED_COOKED_PC_DATA)
        CompressedPCData.Serialize(Ar);
    //! Sudden Attack 2 keeps only the PC data.
    if (Ar.GetGame() == EGame::GAME_SuddenAttack2)
        return;
    if (Ar.UEVer() >= V3::ADDED_CACHED_COOKED_XBOX360_DATA)
        CompressedXbox360Data.Serialize(Ar);
    if (Ar.UEVer() >= V3::ADDED_CACHED_COOKED_PS3_DATA)
        CompressedPS3Data.Serialize(Ar);
    if (Ar.UEVer() >= V3::WIIU_COMPRESSED_SOUNDS)
        CompressedWiiUData.Serialize(Ar);
    if (Ar.UEVer() >= V3::IPHONE_COMPRESSED_SOUNDS)
        CompressedIPhoneData.Serialize(Ar);
    if (Ar.UEVer() >= V3::FLASH_MERGE_TO_MAIN)
        CompressedFlashData.Serialize(Ar);
}

}
