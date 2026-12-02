#include "GameTypes/AceCombat8/LiveWorldData.h"

namespace ue5parse::runtime {

namespace {

void SerializeTaggedStructArray(FArchive& Ar, FName StructName, TArray<FInstancedStruct>& Structs) {
    const int32 Count = Ar.ReadCount(1);
    Structs.Empty(Count);
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++)
        SerializeStructFallback(Ar, StructName, Structs[Structs.AddDefaulted()]);
}

}

void SerializeACE8Descriptions(FArchive& Ar, std::vector<FACE8Description>& Descriptions) {
    const int32 Count = Ar.ReadCount(13);
    if (Count == 0)
        return;
    int32 Capacity = 0;
    Ar << Capacity;
    if (Capacity != Count) {
        Ar.SetError(ErrorCode::InvalidData, "FACE8Description.Max");
        return;
    }
    Descriptions.resize(static_cast<std::size_t>(Count));
    for (FACE8Description& Description : Descriptions) {
        Ar << Description.Name << Description.Type << Description.UnitCount;
        SerializeACE8Descriptions(Ar, Description.Inner);
        if (Ar.IsError())
            return;
    }
}

void ULiveWorldData::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    Ar << Index;
    SerializeACE8Descriptions(Ar, Description);
}

void ULiveEventPackage::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    SerializeTaggedStructArray(Ar, FName("LiveCustomEventTriggerTable"), CustomEventTriggerTable);
    SerializeTaggedStructArray(Ar, FName("LiveCustomEventExecutionTable"), CustomEventExecutionTable);
}

}
