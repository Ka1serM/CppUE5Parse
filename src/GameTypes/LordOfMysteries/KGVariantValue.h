#pragma once

#include "Engine/Source/Runtime/CoreUObject/StructUtils/InstancedStruct.h"

#include "KGVariantValue.generated.h"

namespace ue5parse::runtime {

//! Lord of Mysteries saves the variant type, the name of one property, the struct or class that has the property and then the value of that property.
USTRUCT()
struct FKGVariantValue {
    GENERATED_BODY()
    UPROPERTY()
    int32 VariantType = 0;
    UPROPERTY()
    FName PropertyName;
    UPROPERTY()
    FInstancedStruct Value;

    bool Serialize(FArchive& Ar);
};

template <>
struct TStructOpsTypeTraits<FKGVariantValue> : TStructOpsTypeTraitsBase2<FKGVariantValue> {
    enum { WithSerializer = true };
};

}
