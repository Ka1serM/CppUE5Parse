#include "GameTypes/Fortnite/LevelSaveRecord.h"

namespace ue5parse::runtime {

void ULevelSaveRecord::Serialize(FArchive& Ar) {
    SerializeHeader(Ar);
    if (Ar.IsError())
        return;
    if (SaveVersion < ELevelSaveRecordVersion::SwitchingToCoreSerialization) {
        Ar.SetError(ErrorCode::UnsupportedVersion, "ULevelSaveRecord.SaveVersion");
        return;
    }
    if (SaveVersion >= ELevelSaveRecordVersion::AddedLevelInstance)
        Ar.SkipBytes(1);
    Super::Serialize(Ar);
}

void ULevelSaveRecord::SerializeHeader(FArchive& Ar) {
    Ar << PackageName << SaveVersion << bCompressed;
    if (SaveVersion >= ELevelSaveRecordVersion::AddedCreationVkSemanticVersion)
        Ar << SemanticVersion;
    if (SaveVersion >= ELevelSaveRecordVersion::Version42)
        Ar.SkipBytes(sizeof(int32));
    if (SaveVersion >= ELevelSaveRecordVersion::AddedIslandTemplateId)
        Ar << IslandTemplateId;
    if (SaveVersion >= ELevelSaveRecordVersion::AddedNavmeshRequired)
        Ar << NavmeshRequired;
}

}
