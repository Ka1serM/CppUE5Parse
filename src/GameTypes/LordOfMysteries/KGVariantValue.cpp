#include "GameTypes/LordOfMysteries/KGVariantValue.h"

#include <cstddef>
#include <vector>

#include "Engine/Source/Runtime/CoreUObject/UObject/UnrealType.h"

namespace ue5parse::runtime {

namespace {

void SkipPropertyValue(FArchive& Ar, const FProperty* Property) {
    std::vector<std::max_align_t> Memory(static_cast<std::size_t>(Property->GetSize()) / sizeof(std::max_align_t) + 1);
    Property->InitializeValue(Memory.data());
    Property->SerializeItem(Ar, Memory.data());
    Property->DestroyValue(Memory.data());
}

}

bool FKGVariantValue::Serialize(FArchive& Ar) {
    if (Ar.GetGame() != EGame::GAME_LordOfMysteries)
        return false;
    UObject* StructObject = nullptr;
    Ar << VariantType << PropertyName << StructObject;
    const UStruct* Struct = Cast<UStruct>(StructObject);
    if (Ar.IsError() || Struct == nullptr)
        return true;
    const FProperty* Property = Struct->FindPropertyByName(PropertyName);
    if (Property == nullptr)
        return true;
    const UScriptStruct* ScriptStruct = Cast<UScriptStruct>(Struct);
    if (ScriptStruct == nullptr) {
        SkipPropertyValue(Ar, Property);
        return true;
    }
    Value.InitializeAs(ScriptStruct);
    Property->SerializeItem(Ar, Property->ContainerPtrToValuePtr<void>(Value.GetMutableMemory()));
    return true;
}

}
