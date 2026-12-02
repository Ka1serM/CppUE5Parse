#include "GameTypes/EclipseTheAwakening/XDataTable.h"

namespace ue5parse::runtime {

FArchive& operator<<(FArchive& Ar, FXDataTableValue& Value) {
    Ar << Value.Type;
    switch (Value.Type) {
    case EXDataTableRowValueType::String:
        return Ar << Value.StringValue;
    case EXDataTableRowValueType::Integer:
        return Ar << Value.IntegerValue;
    case EXDataTableRowValueType::Boolean:
        return Ar << Value.BooleanValue;
    case EXDataTableRowValueType::Name:
        return Ar << Value.NameValue;
    case EXDataTableRowValueType::Float:
        return Ar << Value.FloatValue;
    case EXDataTableRowValueType::Asset:
        return Ar << Value.AssetValue;
    case EXDataTableRowValueType::Array: {
        const int32 Count = Ar.ReadCount(1);
        Value.ArrayValue.resize(static_cast<std::size_t>(Count));
        for (FXDataTableValue& Element : Value.ArrayValue)
            Ar << Element;
        return Ar;
    }
    default:
        return Ar;
    }
}

bool FXDataTableRowValue::Serialize(FArchive& Ar) {
    StaticStruct()->SerializeTaggedProperties(Ar, reinterpret_cast<uint8*>(this));
    if (Ar.IsError())
        return true;
    const int32 RowCount = Ar.ReadCount(4);
    Value.resize(static_cast<std::size_t>(RowCount));
    for (std::vector<FXDataTableValue>& Row : Value) {
        const int32 Count = Ar.ReadCount(1);
        Row.resize(static_cast<std::size_t>(Count));
        for (FXDataTableValue& Cell : Row)
            Ar << Cell;
        if (Ar.IsError())
            return true;
    }
    return true;
}

void UXDataTable::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError() || RowStruct == nullptr)
        return;
    const int32 Count = Ar.ReadCount(5);
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++) {
        int32 RowId = 0;
        Ar << RowId;
        SerializeStructByObject(Ar, RowStruct.Get(), Rows.FindOrAdd(RowId));
    }
}

}
