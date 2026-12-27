#include "Engine/Plugins/Experimental/Animation/RelativeIKOp/Source/RelativeBodyAnimInfo/RelativeBodyAnimAttributes.h"

namespace ue5parse::runtime {

namespace {

bool HasCompactBinarySerialization(const FArchive& Ar) {
    return Ar.CustomVerAtLeast(FRelativeBodyAnimAttributesCustomVersion::GUID, FRelativeBodyAnimAttributesCustomVersion::CompactBinarySerialization,
                               EGame::GAME_UE5_9);
}

}

FArchive& operator<<(FArchive& Ar, FRelativeBodyNodeData& Value) {
    uint8 Flags = 0;
    Ar << Value.BoneName << Value.LocalOffsetTfm << Flags;
    Value.bForceFixed = (Flags & 0x01) != 0;
    Value.bAttachBone = (Flags & 0x02) != 0;
    Value.bAllowScale = (Flags & 0x04) != 0;
    Value.bForceUndamped = (Flags & 0x08) != 0;
    Value.bForceGlobal = (Flags & 0x10) != 0;
    return Ar;
}

FArchive& operator<<(FArchive& Ar, FRelativeBodyPairData& Value) {
    return Ar << Value.ConstraintType << Value.PlaneNormal;
}

FArchive& operator<<(FArchive& Ar, FRelativeBodyEdgeNodeData& Value) {
    uint8 Flags = 0;
    Ar << Value.NodeIndex << Flags;
    Value.bPelvisOffsetAnchor = (Flags & 0x01) != 0;
    return Ar;
}

bool FRelativeBodyGraphData::Serialize(FArchive& Ar) {
    if (!HasCompactBinarySerialization(Ar))
        return false;
    Ar << UID << Nodes << Edges << EdgeNodes;
    return true;
}

bool FRelativeBodyFrameData::Serialize(FArchive& Ar) {
    if (!HasCompactBinarySerialization(Ar))
        return false;
    Ar << LocalPairPts;
    return true;
}

bool FRelativeBodyAnnotationRef::Serialize(FArchive& Ar) {
    Ar << Annotation << Time;
    return true;
}

}
