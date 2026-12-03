#include "GameTypes/Tencent/UAEDataTable.h"

#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UnrealType.h"

namespace ue5parse::runtime {

namespace {

constexpr uint32 RawRowsMagic = 0x20201028;

bool NextIsName(FArchive& Ar) {
    FLinkerLoad* Linker = Ar.GetLinker();
    if (Ar.UseUnversionedPropertySerialization() || Linker == nullptr || Ar.GetRemaining() <= 8)
        return false;
    const int64 Start = Ar.Tell();
    int32 NameIndex = 0;
    int32 Number = 0;
    Ar << NameIndex << Number;
    Ar.Seek(Start);
    return NameIndex >= 0 && static_cast<uint32>(NameIndex) < Linker->GetNameCount() && Number >= 0 && Number < 256;
}

}

void UUAEDataTable::Serialize(FArchive& Ar) {
    UObject::Serialize(Ar);
    if (Ar.IsError())
        return;
    EmptyTable();
    if (RowStruct == nullptr) {
        Ar.SetError(ErrorCode::MissingSchema, "UUAEDataTable.RowStruct");
        return;
    }
    const int64 Start = Ar.Tell();
    if (Ar.Read<uint32>() == RawRowsMagic) {
        SerializeRawRows(Ar);
        return;
    }
    Ar.Seek(Start);
    const int32 RowCount = Ar.ReadCount(8);
    if (RowCount > 0 && !NextIsName(Ar)) {
        SerializeRowsByOffset(Ar, RowCount);
        return;
    }
    for (int32 Index = 0; Index < RowCount && !Ar.IsError(); Index++) {
        FName RowName;
        Ar << RowName;
        LoadRow(Ar, RowName);
    }
}

void UUAEDataTable::SerializeRowsByOffset(FArchive& Ar, int32 RowCount) {
    Ar.SkipBytes(4);
    TMap<int64, uint8*> RowsByOffset;
    for (int32 Index = 0; Index < RowCount && !Ar.IsError(); Index++) {
        const int64 Offset = Ar.GetCookedPosition();
        uint8* RowData = NewRow();
        RowStruct->SerializeItem(Ar, RowData);
        RowsByOffset.Add(Offset, RowData);
    }
    const int32 IndexCount = Ar.ReadCount(12);
    if (!Ar.IsError() && IndexCount != RowCount)
        Ar.SetError(ErrorCode::InvalidData, "UUAEDataTable.IndexCount");
    for (int32 Index = 0; Index < IndexCount && !Ar.IsError(); Index++) {
        FName RowName;
        int32 RowOffset = 0;
        Ar << RowName << RowOffset;
        uint8* RowData = nullptr;
        if (!RowsByOffset.RemoveAndCopyValue(RowOffset, RowData)) {
            Ar.SetError(ErrorCode::InvalidData, "UUAEDataTable.RowOffset");
            break;
        }
        AddRow(RowName, RowData);
    }
    for (auto& Pair : RowsByOffset)
        FreeRow(Pair.Value);
}

void UUAEDataTable::SerializeRawRows(FArchive& Ar) {
    const int32 RowCount = Ar.ReadCount(8);
    for (int32 Index = 0; Index < RowCount && !Ar.IsError(); Index++) {
        FName RowName;
        Ar << RowName;
        uint8* RowData = NewRow();
        SerializeRawRow(Ar, RowData);
        AddRow(RowName, RowData);
    }
}

void UUAEDataTable::SerializeRawRow(FArchive& Ar, uint8* RowData) const {
    //! CUE4Parse reads a row struct without properties of its own, a native one, as raw values of all properties.
    if (RowStruct->StructFlags & STRUCT_Native) {
        RowStruct->SerializeRawProperties(Ar, RowData);
        return;
    }
    //! CUE4Parse reads a bool of a loaded row struct as one byte and a set or map with its count of removed elements.
    const bool bWasRaw = Ar.UseRawPropertySerialization();
    for (FField* Field = RowStruct->ChildProperties; Field != nullptr && !Ar.IsError(); Field = Field->Next) {
        FProperty* Property = CastField<FProperty>(Field);
        if (Property == nullptr)
            continue;
        Ar.SetUseRawPropertySerialization(!Property->IsA<FBoolProperty>() && !Property->IsA<FSetProperty>() && !Property->IsA<FMapProperty>());
        for (int32 ArrayIndex = 0; ArrayIndex < Property->ArrayDim && !Ar.IsError(); ArrayIndex++)
            Property->SerializeItem(Ar, Property->ContainerPtrToValuePtr<void>(RowData, ArrayIndex));
    }
    Ar.SetUseRawPropertySerialization(bWasRaw);
}

}
