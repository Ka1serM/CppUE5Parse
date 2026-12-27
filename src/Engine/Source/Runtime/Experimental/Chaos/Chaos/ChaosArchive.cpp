#include "Engine/Source/Runtime/Experimental/Chaos/Chaos/ChaosArchive.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"

namespace ue5parse::runtime::Chaos {

bool FChaosArchive::SerializeTag(int32& Tag) {
    if (!CustomVerAtLeast(FDestructionObjectVersion::GUID, FDestructionObjectVersion::ChaosArchiveAdded, EGame::GAME_UE4_23)) {
        SetError(ErrorCode::UnsupportedVersion, "FChaosArchive.SerializeLegacy");
        return false;
    }
    bool bExists = false;
    *this << bExists;
    if (!bExists || IsError())
        return false;
    *this << Tag;
    if (IsError())
        return false;
    if (Tag < 0 || Tag > GetRemaining()) {
        SetError(ErrorCode::InvalidData, "FChaosArchive.SerializeTag");
        return false;
    }
    if (Tag >= TagToObject.Num())
        TagToObject.SetNum(Tag + 1);
    return true;
}

}
