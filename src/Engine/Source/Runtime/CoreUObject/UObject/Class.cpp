#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"

#include <algorithm>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include <ankerl/unordered_dense.h>

#include "CppUE5Parse/Core/Check.h"
#include "Engine/Source/Runtime/Core/Serialization/Archive.h"
#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/CoreUObject/CoreUObjectPrivate.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/CoreRedirects.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/PropertyTag.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Stack.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UnrealTypePrivate.h"

namespace ue5parse::runtime {

IMPLEMENT_CLASS(UField, "Field")
IMPLEMENT_CLASS(UStruct, "Struct")
IMPLEMENT_CLASS(UScriptStruct, "ScriptStruct")
IMPLEMENT_CLASS(UFunction, "Function")
IMPLEMENT_CLASS(UDelegateFunction, "DelegateFunction")
IMPLEMENT_CLASS(USparseDelegateFunction, "SparseDelegateFunction")
IMPLEMENT_CLASS(UClass, "Class")
IMPLEMENT_CLASS(UEnum, "Enum")
IMPLEMENT_CLASS(UPackage, "Package")
IMPLEMENT_CLASS(UInterface, "Interface")

UField::UField(const FObjectInitializer& ObjectInitializer) : UObject(ObjectInitializer) {}
UStruct::UStruct(const FObjectInitializer& ObjectInitializer) : UField(ObjectInitializer) {}
UScriptStruct::UScriptStruct(const FObjectInitializer& ObjectInitializer) : UStruct(ObjectInitializer) {}
UFunction::UFunction(const FObjectInitializer& ObjectInitializer) : UStruct(ObjectInitializer) {}
UDelegateFunction::UDelegateFunction(const FObjectInitializer& ObjectInitializer) : UFunction(ObjectInitializer) {}
USparseDelegateFunction::USparseDelegateFunction(const FObjectInitializer& ObjectInitializer) : UDelegateFunction(ObjectInitializer) {}
UClass::UClass(const FObjectInitializer& ObjectInitializer) : UStruct(ObjectInitializer) {}
UEnum::UEnum(const FObjectInitializer& ObjectInitializer) : UField(ObjectInitializer) {}
UPackage::UPackage(const FObjectInitializer& ObjectInitializer) : UObject(ObjectInitializer) {}
UInterface::UInterface(const FObjectInitializer& ObjectInitializer) : UObject(ObjectInitializer) {}

UStruct::~UStruct() {
    for (FField* Field = ChildProperties; Field != nullptr;) {
        FField* Next = Field->Next;
        delete Field;
        Field = Next;
    }
}

bool UStruct::IsChildOf(const UStruct* SomeBase) const {
    if (SomeBase == nullptr)
        return false;
    for (const UStruct* Struct = this; Struct != nullptr; Struct = Struct->GetSuperStruct())
        if (Struct == SomeBase)
            return true;
    return false;
}

namespace {

bool NameLess(const FName& A, const FName& B) {
    return A.getHash() != B.getHash() ? A.getHash() < B.getHash() : A.getNumber() < B.getNumber();
}

}

FProperty* UStruct::FindPropertyByName(FName InName) const {
    UE5PARSE_CHECK(bLinked);
    const std::span<FProperty* const> Sorted(PropertiesByName.GetData(), static_cast<std::size_t>(PropertiesByName.Num()));
    const auto Found = std::ranges::lower_bound(Sorted, InName, NameLess, [](const FProperty* Property) { return Property->GetFName(); });
    return Found != Sorted.end() && (*Found)->GetFName() == InName ? *Found : nullptr;
}

void UStruct::AddCppProperty(FProperty* Property) {
    FField** Tail = &ChildProperties;
    while (*Tail != nullptr)
        Tail = &(*Tail)->Next;
    *Tail = Property;
}

void UField::Serialize(FArchive& Ar) {
    UObject::Serialize(Ar);
    if (Ar.IsError() || Ar.CustomVerAtLeast(FFrameworkObjectVersion::GUID, FFrameworkObjectVersion::RemoveUField_Next, EGame::GAME_UE4_18))
        return;
    UObject* NextObject = nullptr;
    Ar << NextObject;
    Next = Cast<UField>(NextObject);
}

void UStruct::ConvertUFieldsToFFields() {
    TArray<FProperty*> NewChildProperties;
    UField** Link = &Children;
    while (UField* OldField = *Link) {
        auto* OldProperty = Cast<UProperty>(OldField);
        if (OldProperty == nullptr) {
            Link = &OldField->Next;
            continue;
        }
        *Link = OldField->Next;
        if (FProperty* NewField = CreateFromUField(OldProperty))
            NewChildProperties.Add(NewField);
    }
    for (int32 Index = NewChildProperties.Num() - 1; Index >= 0; --Index) {
        NewChildProperties[Index]->Next = ChildProperties;
        ChildProperties = NewChildProperties[Index];
    }
}

void UStruct::Link() {
    ConvertUFieldsToFFields();
    UStruct* InheritanceSuper = IsA<UFunction>() ? nullptr : GetSuperStruct();
    PropertiesSize = 0;
    MinAlignment = 1;
    if (InheritanceSuper != nullptr) {
        PropertiesSize = InheritanceSuper->GetPropertiesSize();
        MinAlignment = InheritanceSuper->GetMinAlignment();
    }
    for (FField* Field = ChildProperties; Field != nullptr; Field = Field->Next) {
        FProperty* Property = CastField<FProperty>(Field);
        if (Property == nullptr)
            continue;
        Property->Link();
        PropertiesSize = Property->SetupOffset(PropertiesSize);
        MinAlignment = std::max(MinAlignment, Property->GetMinAlignment());
    }
    BuildPropertyChains();
}

void UStruct::BuildPropertyChains() {
    UStruct* InheritanceSuper = IsA<UFunction>() ? nullptr : GetSuperStruct();
    FProperty** PropertyLinkPtr = &PropertyLink;
    FProperty** DestructorLinkPtr = &DestructorLink;
    FProperty** RefLinkPtr = &RefLink;
    FProperty** PostConstructLinkPtr = &PostConstructLink;
    for (const UStruct* Struct = this; Struct != nullptr; Struct = Struct == this ? InheritanceSuper : Struct->GetSuperStruct()) {
        for (FField* Field = Struct->ChildProperties; Field != nullptr; Field = Field->Next) {
            FProperty* Property = CastField<FProperty>(Field);
            if (Property == nullptr)
                continue;
            if (Property->IsA<FObjectPropertyBase>() || Property->IsA<FStructProperty>() || Property->IsA<FArrayProperty>() || Property->IsA<FSetProperty>()
                || Property->IsA<FMapProperty>() || Property->IsA<FInterfaceProperty>() || Property->IsA<FDelegateProperty>()
                || Property->IsA<FMulticastDelegateProperty>()) {
                *RefLinkPtr = Property;
                RefLinkPtr = &Property->NextRef;
            }
            bool bOwnedByCpp = Property->HasAnyFlags(RF_MarkAsNative);
            if (!Property->HasAnyPropertyFlags(CPF_IsPlainOldData | CPF_NoDestructor) && !bOwnedByCpp) {
                *DestructorLinkPtr = Property;
                DestructorLinkPtr = &Property->DestructorLinkNext;
            }
            if (Property->GetOwnerClass() != nullptr && !bOwnedByCpp) {
                *PostConstructLinkPtr = Property;
                PostConstructLinkPtr = &Property->PostConstructLinkNext;
            }
            *PropertyLinkPtr = Property;
            PropertyLinkPtr = &Property->PropertyLinkNext;
        }
    }
    *PropertyLinkPtr = nullptr;
    *DestructorLinkPtr = nullptr;
    *RefLinkPtr = nullptr;
    *PostConstructLinkPtr = nullptr;
    PropertiesByName.Empty();
    for (FProperty* Property = PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
        PropertiesByName.Add(Property);
    std::ranges::stable_sort(std::span<FProperty*>(PropertiesByName.GetData(), static_cast<std::size_t>(PropertiesByName.Num())), NameLess,
                             [](const FProperty* Property) { return Property->GetFName(); });
    BuildUnversionedSchema();
    bLinked = true;
}

void UStruct::InitializeStruct(void* InDest, int32 ArrayDim) const {
    uint8* Dest = static_cast<uint8*>(InDest);
    int32 Stride = GetStructureSize();
    std::memset(Dest, 0, static_cast<std::size_t>(ArrayDim) * Stride);
    for (int32 ArrayIndex = 0; ArrayIndex < ArrayDim; ArrayIndex++) {
        for (FProperty* Property = PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
            if (!Property->HasAnyPropertyFlags(CPF_ZeroConstructor))
                Property->InitializeValue_InContainer(Dest + ArrayIndex * Stride);
    }
}

void UStruct::DestroyStruct(void* InDest, int32 ArrayDim) const {
    uint8* Dest = static_cast<uint8*>(InDest);
    int32 Stride = GetStructureSize();
    for (int32 ArrayIndex = 0; ArrayIndex < ArrayDim; ArrayIndex++)
        for (FProperty* Property = DestructorLink; Property != nullptr; Property = Property->DestructorLinkNext)
            Property->DestroyValue_InContainer(Dest + ArrayIndex * Stride);
}

void UStruct::SerializeBin(FArchive& Ar, void* Data) const {
    for (FProperty* Property = PropertyLink; Property != nullptr && !Ar.IsError(); Property = Property->PropertyLinkNext) {
        if (!Property->ShouldSerializeValue())
            continue;
        for (int32 Index = 0; Index < Property->ArrayDim && !Ar.IsError(); Index++)
            Property->SerializeItem(Ar, Property->ContainerPtrToValuePtr<void>(Data, Index));
    }
}

bool ReadsRawNumericValues(const FArchive& Ar) {
    return Ar.UseRawPropertySerialization() && Ar.GetGame() != EGame::GAME_AshesOfCreation;
}

void UStruct::SerializeRawProperties(FArchive& Ar, void* Data, std::span<const FRawPropertyRange> Ranges, ERawPropertyFlags Flags) const {
    constexpr FRawPropertyRange AllProperties[] = {{0, -1}};
    TArray<std::pair<FProperty*, int32>> Values;
    for (const UStruct* Struct = this; Struct != nullptr; Struct = (Flags & RAW_SuperStructs) ? Struct->GetSuperStruct() : nullptr)
        for (FField* Field = Struct->ChildProperties; Field != nullptr; Field = Field->Next)
            if (FProperty* Property = CastField<FProperty>(Field))
                for (int32 Index = 0; Index < Property->ArrayDim; Index++)
                    Values.Add({Property, Index});
    TArray<int32> Selected;
    int32 Current = 0;
    for (const FRawPropertyRange& Range : Ranges.empty() ? std::span<const FRawPropertyRange>(AllProperties) : Ranges) {
        Current += Range.Skip;
        if (Current >= Values.Num())
            break;
        const int32 Remaining = Values.Num() - Current;
        const int32 Count = std::clamp(Range.Count < 0 ? Remaining + Range.Count + 1 : Range.Count, 0, Remaining);
        for (int32 Index = 0; Index < Count; Index++)
            Selected.Add(Current + Index);
        Current += Count;
    }
    if (Flags & RAW_Reverse)
        std::reverse(Selected.begin(), Selected.end());
    const bool bWasRaw = Ar.UseRawPropertySerialization();
    Ar.SetUseRawPropertySerialization((Flags & RAW_RawValues) != 0);
    for (int32 Index : Selected) {
        if (Ar.IsError())
            break;
        const auto& [Property, ArrayIndex] = Values[Index];
        Property->SerializeItem(Ar, Property->ContainerPtrToValuePtr<void>(Data, ArrayIndex));
    }
    Ar.SetUseRawPropertySerialization(bWasRaw);
}

void UStruct::SerializeTaggedProperties(FArchive& Ar, uint8* Data) const {
    BeginSerializedStruct(Ar, this, Data);
    if (Ar.UseUnversionedPropertySerialization())
        SerializeUnversionedProperties(Ar, Data);
    else
        SerializeVersionedTaggedProperties(Ar, Data);
}

void UStruct::SerializeVersionedTaggedProperties(FArchive& Ar, uint8* Data) const {
    constexpr uint8 OverridableSerializationInformation = 0x02;
    if (IsA<UClass>() && Ar.UEVer() >= EUnrealEngineObjectUE5Version::PROPERTY_TAG_EXTENSION_AND_OVERRIDABLE_SERIALIZATION) {
        uint8 SerializationControl = 0;
        Ar << SerializationControl;
        if (SerializationControl & OverridableSerializationInformation) {
            uint8 OverridableOperation = 0;
            Ar << OverridableOperation;
        }
    }
    FPropertyTag Tag;
    for (;;) {
        Ar << Tag;
        if (Ar.IsError() || Tag.Name.isNone())
            return;
        if (Tag.SerializeType == EPropertyTagSerializeType::Skipped)
            continue;
        const int64 StartOfProperty = Ar.Tell();
        if (!LoadTaggedProperty(Ar, Tag, Data))
            Ar.Seek(StartOfProperty + Tag.Size);
        if (Ar.IsError())
            return;
    }
}

bool UStruct::LoadTaggedProperty(FArchive& Ar, const FPropertyTag& Tag, uint8* Data) const {
    const FProperty* Property = FindPropertyByName(Tag.Name);
    if (Property == nullptr)
        Property = FindPropertyByName(FCoreRedirects::GetRedirectedPropertyName(this, Tag.Name));
    const FString Where = GetName() + FString(".") + FString(Tag.Name.toString());
    if (Property == nullptr) {
        ReportLoadProblem(IsDynamicNativeClass(this) ? "load.native_class_dynamic" : "load.unknown_property",
                          Where + FString(" of type ") + FString(Tag.Type.toString()));
        KeepUnknownProperty(Ar, Tag, Data);
        return false;
    }
    if (!Property->ShouldSerializeValue())
        return false;
    if (Tag.ArrayIndex < 0 || Tag.ArrayIndex >= Property->ArrayDim) {
        ReportLoadProblem("load.array_index", Where + FString(" index ") + FString(std::to_string(Tag.ArrayIndex)));
        return false;
    }
    KeepSerializedProperty(Ar, Data, Property, Tag.ArrayIndex);
    FSerializedPropertyScope Scope(Ar, Data, Property, Tag.ArrayIndex);
    switch (Property->ConvertFromType(Tag, Ar, Data)) {
    case EConvertFromTypeResult::Serialized:
    case EConvertFromTypeResult::Converted:
        return true;
    case EConvertFromTypeResult::CannotConvert:
        ReportLoadProblem("load.tag_convert",
                          Where + FString(" stores ") + FString(Tag.Type.toString()) + FString(" ") + FString(Tag.TypeName.GetParameterName(0).toString()));
        return false;
    case EConvertFromTypeResult::UseSerializeItem:
        break;
    }
    if (Tag.Type != Property->GetID()) {
        ReportLoadProblem("load.tag_type",
                          Where + FString(" stores ") + FString(Tag.Type.toString()) + FString(", not ") + FString(Property->GetID().toString()));
        return false;
    }
    Tag.SerializeTaggedProperty(Ar, Property, Property->ContainerPtrToValuePtr<uint8>(Data, Tag.ArrayIndex));
    return true;
}

namespace {

constexpr int32 MaxFieldDepth = 16;

EObjectFlags CookedFieldFlags(uint32 Flags) {
    return EObjectFlags(Flags & ~uint32(RF_MarkAsNative));
}

FProperty* SerializeFieldOfType(FArchive& Ar, FName FieldType, FFieldVariant Owner, int32 Depth, int32& OutArrayDim);

FProperty* SerializeSingleField(FArchive& Ar, FFieldVariant Owner, int32 Depth, bool& bOk) {
    FName FieldType;
    Ar << FieldType;
    if (Ar.IsError() || FieldType.isNone()) {
        bOk = false;
        return nullptr;
    }
    int32 ArrayDim = 1;
    FProperty* Property = SerializeFieldOfType(Ar, FieldType, Owner, Depth, ArrayDim);
    bOk = Property != nullptr;
    return Property;
}

UObject* SerializeObject(FArchive& Ar) {
    UObject* Object = nullptr;
    Ar << Object;
    return Object;
}

FProperty* SerializeFieldOfType(FArchive& Ar, FName FieldType, FFieldVariant Owner, int32 Depth, int32& OutArrayDim) {
    if (Depth > MaxFieldDepth) {
        Ar.SetError(ErrorCode::InvalidData, "FField.Depth");
        return nullptr;
    }
    std::string_view TypeName = FieldType.getText();

    FName Name;
    uint32 Flags = 0;
    Ar << Name;
    if (Ar.GetGame() < EGame::GAME_UE5_8 || !Ar.IsFilterEditorOnly())
        Ar << Flags;
    int32 ArrayDim = 1, ElementSize = 0;
    uint64 PropertyFlags = 0;
    uint16 RepIndex = 0;
    FName RepNotifyFunc;
    uint8 BlueprintReplicationCondition = 0;
    Ar << ArrayDim << ElementSize << PropertyFlags << RepIndex << RepNotifyFunc << BlueprintReplicationCondition;
    OutArrayDim = std::max<int32>(ArrayDim, 1);
    if (Ar.IsError())
        return nullptr;

    FFieldClass* FieldClass = FindPropertyClass(TypeName);
    FProperty* Property = FieldClass ? ConstructProperty(FieldClass, Owner, Name, CookedFieldFlags(Flags)) : nullptr;
    if (Property != nullptr) {
        Property->ArrayDim = OutArrayDim;
        Property->PropertyFlags = EPropertyFlags(PropertyFlags);
        Property->RepIndex = RepIndex;
        Property->RepNotifyFunc = RepNotifyFunc;
        Property->BlueprintReplicationCondition = BlueprintReplicationCondition;
    }

    bool bOk = true;
    if (TypeName == "BoolProperty") {
        uint8 FieldSize = 0, ByteOffset = 0, ByteMask = 0, FieldMask = 0, BoolSize = 0, NativeBool = 0;
        Ar << FieldSize << ByteOffset << ByteMask << FieldMask << BoolSize << NativeBool;
        if (auto* Bool = CastField<FBoolProperty>(Property))
            Bool->SetBoolSize(BoolSize ? BoolSize : 1, NativeBool != 0, static_cast<uint32>(ByteMask) << (ByteOffset * 8));
    } else if (TypeName == "ByteProperty") {
        UObject* EnumObject = SerializeObject(Ar);
        if (auto* Byte = CastField<FByteProperty>(Property))
            Byte->Enum = Cast<UEnum>(EnumObject);
    } else if (TypeName == "EnumProperty") {
        UObject* EnumObject = SerializeObject(Ar);
        bool bInnerOk = false;
        FProperty* Underlying = SerializeSingleField(Ar, Property ? FFieldVariant(Property) : Owner, Depth + 1, bInnerOk);
        if (auto* Enum = CastField<FEnumProperty>(Property)) {
            Enum->Enum = Cast<UEnum>(EnumObject);
            Enum->UnderlyingProp = CastField<FNumericProperty>(Underlying);
            bOk = Enum->UnderlyingProp != nullptr;
            if (!bOk)
                delete Underlying;
        } else {
            delete Underlying;
        }
    } else if (TypeName == "StructProperty") {
        UObject* StructObject = SerializeObject(Ar);
        if (auto* Struct = CastField<FStructProperty>(Property)) {
            Struct->Struct = Cast<UScriptStruct>(StructObject);
            bOk = Struct->Struct != nullptr && Struct->Struct->IsLinked();
            if (!bOk)
                ReportLoadProblem("load.property_struct", FString(Name.toString()) + FString(": ")
                                                              + (StructObject ? StructObject->GetFullName() : FString("null"))
                                                              + (Struct->Struct && !Struct->Struct->IsLinked() ? FString(" (not linked)") : FString()));
        }
    } else if (TypeName == "ObjectProperty" || TypeName == "ObjectPtrProperty" || TypeName == "WeakObjectProperty" || TypeName == "LazyObjectProperty"
               || TypeName == "SoftObjectProperty") {
        UObject* PropertyClass = SerializeObject(Ar);
        if (auto* Object = CastField<FObjectPropertyBase>(Property))
            Object->PropertyClass = Cast<UClass>(PropertyClass);
    } else if (TypeName == "ClassProperty" || TypeName == "ClassPtrProperty" || TypeName == "SoftClassProperty") {
        UObject* PropertyClass = SerializeObject(Ar);
        UObject* MetaClass = SerializeObject(Ar);
        if (auto* Class = CastField<FClassProperty>(Property)) {
            Class->PropertyClass = Cast<UClass>(PropertyClass);
            Class->MetaClass = Cast<UClass>(MetaClass);
        } else if (auto* SoftClass = CastField<FSoftClassProperty>(Property)) {
            SoftClass->PropertyClass = Cast<UClass>(PropertyClass);
            SoftClass->MetaClass = Cast<UClass>(MetaClass);
        }
    } else if (TypeName == "VerseClassProperty") {
        SerializeObject(Ar);
        SerializeObject(Ar);
        Ar.SkipBytes(2);
    } else if (TypeName == "InterfaceProperty") {
        UObject* InterfaceClass = SerializeObject(Ar);
        if (auto* Interface = CastField<FInterfaceProperty>(Property))
            Interface->InterfaceClass = Cast<UClass>(InterfaceClass);
    } else if (TypeName == "DelegateProperty" || TypeName == "MulticastDelegateProperty" || TypeName == "MulticastInlineDelegateProperty"
               || TypeName == "MulticastSparseDelegateProperty" || TypeName == "VerseFunctionProperty") {
        UObject* Signature = SerializeObject(Ar);
        if (auto* Delegate = CastField<FDelegateProperty>(Property))
            Delegate->SignatureFunction = Cast<UFunction>(Signature);
        else if (auto* Multicast = CastField<FMulticastDelegateProperty>(Property))
            Multicast->SignatureFunction = Cast<UFunction>(Signature);
    } else if (TypeName == "FieldPathProperty") {
        FName PropertyClassName;
        Ar << PropertyClassName;
        if (auto* FieldPath = CastField<FFieldPathProperty>(Property))
            FieldPath->PropertyClass = FindPropertyClass(PropertyClassName.getText());
    } else if (TypeName == "ArrayProperty" || TypeName == "SetProperty" || TypeName == "OptionalProperty" || TypeName == "VerseStringProperty") {
        bool bInnerOk = false;
        FProperty* Inner = SerializeSingleField(Ar, Property ? FFieldVariant(Property) : Owner, Depth + 1, bInnerOk);
        if (auto* Array = CastField<FArrayProperty>(Property)) {
            Array->Inner = Inner;
            bOk = Inner != nullptr;
        } else if (auto* Set = CastField<FSetProperty>(Property)) {
            Set->ElementProp = Inner;
            bOk = Inner != nullptr;
        } else if (auto* Optional = CastField<FOptionalProperty>(Property)) {
            Optional->ValueProperty = Inner;
            bOk = Inner != nullptr;
        } else {
            delete Inner;
        }
    } else if (TypeName == "MapProperty") {
        bool bKeyOk = false, bValueOk = false;
        FProperty* Key = SerializeSingleField(Ar, Property ? FFieldVariant(Property) : Owner, Depth + 1, bKeyOk);
        FProperty* Value = SerializeSingleField(Ar, Property ? FFieldVariant(Property) : Owner, Depth + 1, bValueOk);
        if (auto* Map = CastField<FMapProperty>(Property)) {
            Map->KeyProp = Key;
            Map->ValueProp = Value;
            bOk = Key != nullptr && Value != nullptr;
        } else {
            delete Key;
            delete Value;
        }
    } else if (FieldClass == nullptr && TypeName != "VerseDynamicProperty" && TypeName != "ReferenceProperty") {
        Ar.SetError(ErrorCode::UnknownPropertyType, "FField.Type");
    }
    if (Property == nullptr) {
        ReportLoadProblem("load.property_class", FString(FieldType.toString()));
        return nullptr;
    }
    if (!bOk || Ar.IsError()) {
        if (!Ar.IsError())
            ReportLoadProblem("load.property_type", FString(Name.toString()) + FString(" (") + FString(FieldType.toString()) + FString(")"));
        delete Property;
        return nullptr;
    }
    return Property;
}

}

void UStruct::SerializeChildArray(FArchive& Ar) {
    int32 ChildCount = Ar.ReadCount(4);
    UField** ChildTail = &Children;
    for (int32 i = 0; i < ChildCount && !Ar.IsError(); i++) {
        UObject* ChildObject = nullptr;
        Ar << ChildObject;
        UField* Child = Cast<UField>(ChildObject);
        if (Child == nullptr || Child == this)
            continue;
        *ChildTail = Child;
        ChildTail = &Child->Next;
    }
    *ChildTail = nullptr;
}

void UStruct::SerializeProperties(FArchive& Ar) {
    int32 PropertyCount = Ar.ReadCount(12);
    FField** PropertyTail = &ChildProperties;
    OwnUnversionedSlots.Empty(PropertyCount);
    for (int32 i = 0; i < PropertyCount && !Ar.IsError(); i++) {
        FName FieldType;
        Ar << FieldType;
        int32 ArrayDim = 1;
        FProperty* Property = SerializeFieldOfType(Ar, FieldType, this, 0, ArrayDim);
        for (int32 Element = 0; Element < ArrayDim; Element++)
            OwnUnversionedSlots.Add(FUnversionedSlot{Property, Element});
        if (Property == nullptr)
            continue;
        *PropertyTail = Property;
        PropertyTail = &Property->Next;
    }
    *PropertyTail = nullptr;
}

void UStruct::Serialize(FArchive& Ar) {
    UField::Serialize(Ar);
    if (Ar.IsError())
        return;
    if (Ar.GetGame() == EGame::GAME_PUBGNewState && IsA<UClass>())
        Ar.SkipBytes(4);
    UObject* SuperObject = nullptr;
    Ar << SuperObject;
    SuperStruct = Cast<UStruct>(SuperObject);

    if (!Ar.CustomVerAtLeast(FFrameworkObjectVersion::GUID, FFrameworkObjectVersion::RemoveUField_Next, EGame::GAME_UE4_18)) {
        UObject* ChildObject = nullptr;
        Ar << ChildObject;
        Children = Cast<UField>(ChildObject);
    } else {
        SerializeChildArray(Ar);
    }
    if (Ar.CustomVerAtLeast(FCoreObjectVersion::GUID, FCoreObjectVersion::FProperties, EGame::GAME_UE4_25))
        SerializeProperties(Ar);

    int32 SerializedScriptSize = 0;
    Ar << BytecodeBufferSize << SerializedScriptSize;
    if (SerializedScriptSize < 0 || SerializedScriptSize > Ar.GetRemaining()) {
        Ar.SetError(ErrorCode::InvalidData, "UStruct.ScriptSize");
        return;
    }
    SerializeRaw(Ar, SerializedScript, SerializedScriptSize);
}

void UScriptStruct::Link() {
    UStruct::Link();
    PrepareCppStructOps();
}

namespace {

bool IsExtraProperty(const FProperty* Property) {
    return !Property->HasAnyFlags(RF_MarkAsNative);
}

}

void UScriptStruct::PrepareCppStructOps() {
    bool bPlainOldData = true;
    bool bZeroConstructor = true;
    bool bNoDestructor = true;
    bool bAnyExtra = false;
    for (FProperty* Property = PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext) {
        if (CppStructOps != nullptr && !IsExtraProperty(Property))
            continue;
        bAnyExtra = true;
        bPlainOldData &= Property->HasAnyPropertyFlags(CPF_IsPlainOldData);
        bZeroConstructor &= Property->HasAnyPropertyFlags(CPF_ZeroConstructor);
        bNoDestructor &= Property->HasAnyPropertyFlags(CPF_NoDestructor);
    }
    if (CppStructOps != nullptr) {
        PropertiesSize = std::max(PropertiesSize, CppStructOps->Size);
        MinAlignment = std::max(MinAlignment, CppStructOps->Alignment);
        StructFlags = EStructFlags(StructFlags | STRUCT_Native | STRUCT_CopyNative | STRUCT_IdenticalNative);
        bPlainOldData &= CppStructOps->bIsPlainOldData;
        bZeroConstructor &= CppStructOps->bHasZeroConstructor;
        bNoDestructor &= CppStructOps->Destruct == nullptr;
        (void)bAnyExtra;
    }
    uint32 Flags = StructFlags & ~uint32(STRUCT_IsPlainOldData | STRUCT_ZeroConstructor | STRUCT_NoDestructor);
    if (bPlainOldData)
        Flags |= STRUCT_IsPlainOldData;
    if (bZeroConstructor)
        Flags |= STRUCT_ZeroConstructor;
    if (bNoDestructor)
        Flags |= STRUCT_NoDestructor;
    StructFlags = EStructFlags(Flags);
}

void UScriptStruct::InitializeStruct(void* Dest, int32 ArrayDim) const {
    if (CppStructOps == nullptr) {
        UStruct::InitializeStruct(Dest, ArrayDim);
        return;
    }
    int32 Stride = GetStructureSize();
    std::memset(Dest, 0, static_cast<std::size_t>(ArrayDim) * Stride);
    for (int32 i = 0; i < ArrayDim; i++) {
        uint8* Element = static_cast<uint8*>(Dest) + i * Stride;
        if (CppStructOps->Construct != nullptr && !CppStructOps->bHasZeroConstructor)
            CppStructOps->Construct(Element);
        for (FProperty* Property = PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
            if (IsExtraProperty(Property) && !Property->HasAnyPropertyFlags(CPF_ZeroConstructor))
                Property->InitializeValue_InContainer(Element);
    }
}

void UScriptStruct::DestroyStruct(void* Dest, int32 ArrayDim) const {
    if (CppStructOps == nullptr) {
        UStruct::DestroyStruct(Dest, ArrayDim);
        return;
    }
    int32 Stride = GetStructureSize();
    for (int32 i = 0; i < ArrayDim; i++) {
        uint8* Element = static_cast<uint8*>(Dest) + i * Stride;
        for (FProperty* Property = PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
            if (IsExtraProperty(Property))
                Property->DestroyValue_InContainer(Element);
        if (CppStructOps->Destruct != nullptr)
            CppStructOps->Destruct(Element);
    }
}

void UScriptStruct::CopyScriptStruct(void* InDest, const void* InSrc, int32 ArrayDim) const {
    uint8* Dest = static_cast<uint8*>(InDest);
    const uint8* Src = static_cast<const uint8*>(InSrc);
    int32 Stride = GetStructureSize();
    if (StructFlags & STRUCT_IsPlainOldData) {
        std::memmove(Dest, Src, static_cast<std::size_t>(ArrayDim) * Stride);
        return;
    }
    for (int32 i = 0; i < ArrayDim; i++) {
        if (CppStructOps != nullptr && CppStructOps->Copy != nullptr)
            CppStructOps->Copy(Dest + i * Stride, Src + i * Stride);
        for (FProperty* Property = PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
            if (CppStructOps == nullptr || IsExtraProperty(Property))
                Property->CopyCompleteValue_InContainer(Dest + i * Stride, Src + i * Stride);
    }
}

bool UScriptStruct::CompareScriptStruct(const void* A, const void* B, uint32 PortFlags) const {
    if (B == nullptr)
        return false;
    if (CppStructOps != nullptr && CppStructOps->Identical != nullptr && !CppStructOps->Identical(A, B))
        return false;
    for (FProperty* Property = PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext) {
        if (CppStructOps != nullptr && CppStructOps->Identical != nullptr && !IsExtraProperty(Property))
            continue;
        for (int32 i = 0; i < Property->ArrayDim; i++)
            if (!Property->Identical(Property->ContainerPtrToValuePtr<void>(A, i), Property->ContainerPtrToValuePtr<void>(B, i), PortFlags))
                return false;
    }
    return true;
}

void UScriptStruct::ClearScriptStruct(void* Dest, int32 ArrayDim) const {
    DestroyStruct(Dest, ArrayDim);
    InitializeStruct(Dest, ArrayDim);
}

uint32 UScriptStruct::GetStructTypeHash(const void* Src) const {
    if (CppStructOps != nullptr && CppStructOps->GetTypeHash != nullptr)
        return CppStructOps->GetTypeHash(Src);
    uint32 Hash = 0;
    for (FProperty* Property = PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
        Hash = Hash * 31 + Property->GetValueTypeHash(Property->ContainerPtrToValuePtr<void>(Src));
    return Hash;
}

//! Mortal Kombat 1 reads a struct that has no serializer of its own with the serializer of its first native super struct.
static bool SerializeWithNativeSuper(const UScriptStruct* Struct, FArchive& Ar, void* Value) {
    for (const UStruct* Super = Struct->GetSuperStruct(); Super != nullptr; Super = Super->GetSuperStruct()) {
        const FCppStructOps* Ops = static_cast<const UScriptStruct*>(Super)->GetCppStructOps();
        if (Ops != nullptr)
            return Ops->Serialize != nullptr && Ops->Serialize(Ar, Value);
    }
    return false;
}

void UScriptStruct::SerializeItem(FArchive& Ar, void* Value) const {
    if (CppStructOps != nullptr && CppStructOps->Serialize != nullptr && CppStructOps->Serialize(Ar, Value))
        return;
    if (CppStructOps == nullptr && Ar.GetGame() == EGame::GAME_MortalKombat1 && SerializeWithNativeSuper(this, Ar, Value))
        return;
    if (Ar.UseRawPropertySerialization())
        SerializeRawProperties(Ar, Value);
    else if (StructFlags & STRUCT_Immutable)
        SerializeBin(Ar, Value);
    else
        SerializeTaggedProperties(Ar, static_cast<uint8*>(Value));
}

void UScriptStruct::Serialize(FArchive& Ar) {
    UStruct::Serialize(Ar);
    if (!Ar.IsError() && Ar.GetRemaining() >= 4) {
        uint32 Flags = 0;
        Ar << Flags;
        StructFlags = EStructFlags(Flags & ~uint32(STRUCT_Native));
    }
    Link();
}

FProperty* UFunction::GetReturnProperty() const {
    for (FField* Field = ChildProperties; Field != nullptr; Field = Field->Next) {
        FProperty* Property = CastField<FProperty>(Field);
        if (Property == nullptr || !(Property->PropertyFlags & CPF_Parm))
            break;
        if (Property->PropertyFlags & CPF_ReturnParm)
            return Property;
    }
    return nullptr;
}

UClass* UFunction::GetOuterUClass() const {
    return Cast<UClass>(GetOuter());
}

void UFunction::Invoke(UObject* Obj, FFrame& Stack, RESULT_DECL) {
    if (Func == nullptr)
        return;
    if (const UClass* OuterClass = Cast<UClass>(GetOuter()); OuterClass != nullptr && OuterClass->HasAnyClassFlags(CLASS_Interface))
        Obj = static_cast<UObject*>(Obj->GetClass()->GetInterfaceAddress(Obj, OuterClass));
    Func(Obj, Stack, RESULT_PARAM);
}

void UFunction::Link() {
    UStruct::Link();
    NumParms = 0;
    ParmsSize = 0;
    ReturnValueOffset = 0xffff;
    FirstPropertyToInit = nullptr;
    FProperty** ConstructLink = &FirstPropertyToInit;
    for (FField* Field = ChildProperties; Field != nullptr; Field = Field->Next) {
        FProperty* Property = CastField<FProperty>(Field);
        if (Property == nullptr)
            continue;
        if (Property->PropertyFlags & CPF_Parm) {
            NumParms++;
            ParmsSize = static_cast<uint16>(Property->Offset_Internal + Property->GetSize());
            if (Property->PropertyFlags & CPF_ReturnParm)
                ReturnValueOffset = static_cast<uint16>(Property->Offset_Internal);
        } else if ((FunctionFlags & FUNC_HasDefaults) == 0) {
            break;
        } else if (!Property->HasAnyPropertyFlags(CPF_ZeroConstructor)) {
            *ConstructLink = Property;
            Property->PostConstructLinkNext = nullptr;
            ConstructLink = &Property->PostConstructLinkNext;
        }
    }
}

void UFunction::Serialize(FArchive& Ar) {
    UStruct::Serialize(Ar);
    uint32 Flags = 0;
    Ar << Flags;
    if (Ar.GetGame() == EGame::GAME_AshesOfCreation)
        Ar.SkipBytes(4);
    if ((Flags & FUNC_Net) != 0) {
        uint16 RepOffset = 0;
        Ar << RepOffset;
    }
    UObject* EventGraph = nullptr;
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::SERIALIZE_BLUEPRINT_EVENTGRAPH_FASTCALLS_IN_UFUNCTION)
        Ar << EventGraph << EventGraphCallOffset;
    FunctionFlags = EFunctionFlags(Flags & ~uint32(FUNC_Native));
    EventGraphFunction = Cast<UFunction>(EventGraph);
    Func = &UObject::ProcessInternal;
    Link();
}

UObject* UClass::GetDefaultObject(bool bCreateIfNeeded) {
    UObject* Existing = ClassDefaultObject;
    if (!bCreateIfNeeded || (Existing != nullptr && !Existing->HasAnyFlags(RF_WasLoaded)))
        return Existing;
    std::lock_guard Lock(GetLoaderMutex());
    if (ClassDefaultObject == nullptr)
        ClassDefaultObject = CreateDefaultObject();
    if (ClassDefaultObject != nullptr)
        WaitForLoad(ClassDefaultObject);
    return ClassDefaultObject;
}

UObject* UClass::CreateDefaultObject() {
    if (!IsLinked())
        return nullptr;
    if (FLinkerLoad* ClassLinker = GetLinker())
        if (ClassDefaultObjectIndex != 0)
            return ClassLinker->IndexToObject(FPackageIndex(ClassDefaultObjectIndex));
    UClass* ParentClass = GetSuperClass();
    UObject* ParentDefaultObject = ParentClass ? ParentClass->GetDefaultObject() : nullptr;
    FString DefaultName = FString("Default__") + GetName();
    UObject* Object = StaticAllocateObject(this, GetOuter(), MakeName(DefaultName), EObjectFlags(RF_Public | RF_ClassDefaultObject | RF_ArchetypeObject));
    ClassDefaultObject = Object;
    ClassConstructor(FObjectInitializer(Object, ParentDefaultObject, false, false));
    return Object;
}

UFunction* UClass::FindFunctionByName(FName InName, bool bIncludeSuper) const {
    for (const auto& [Name, Function] : FuncMap)
        if (Name == InName)
            return Function;
    if (!bIncludeSuper)
        return nullptr;
    if (UClass* Super = GetSuperClass())
        if (UFunction* Function = Super->FindFunctionByName(InName, true))
            return Function;
    for (const FImplementedInterface& Interface : Interfaces)
        if (Interface.Class != nullptr)
            if (UFunction* Function = Interface.Class->FindFunctionByName(InName, true))
                return Function;
    return nullptr;
}

void UClass::AddFunctionToFunctionMap(UFunction* Function, FName FuncName) {
    for (auto& [Name, Existing] : FuncMap)
        if (Name == FuncName) {
            Existing = Function;
            return;
        }
    FuncMap.Add({FuncName, Function});
}

bool UClass::ImplementsInterface(const UClass* SomeInterface) const {
    if (SomeInterface == nullptr || !SomeInterface->HasAnyClassFlags(CLASS_Interface))
        return false;
    for (const UClass* Class = this; Class != nullptr; Class = Class->GetSuperClass()) {
        for (const FImplementedInterface& Interface : Class->Interfaces)
            if (Interface.Class != nullptr && Interface.Class->IsChildOf(SomeInterface))
                return true;
    }
    return false;
}

void* UClass::GetInterfaceAddress(UObject* Object, const UClass* InterfaceClass) const {
    if (InterfaceClass == nullptr || !InterfaceClass->HasAnyClassFlags(CLASS_Interface) || InterfaceClass == UInterface::StaticClass())
        return nullptr;
    if (!InterfaceClass->HasAnyClassFlags(CLASS_Native))
        return ImplementsInterface(InterfaceClass) ? Object : nullptr;
    for (const UClass* Class = this; Class != nullptr; Class = Class->GetSuperClass())
        for (const FImplementedInterface& Interface : Class->Interfaces)
            if (!Interface.bImplementedByK2 && Interface.Class != nullptr && Interface.Class->IsChildOf(InterfaceClass))
                return reinterpret_cast<uint8*>(Object) + Interface.PointerOffset;
    return nullptr;
}

void UClass::Link() {
    UStruct::Link();
    for (UField* Child = Children; Child != nullptr; Child = Child->Next)
        if (UFunction* Function = Cast<UFunction>(Child))
            AddFunctionToFunctionMap(Function, Function->GetFName());
}

UClass::~UClass() {
    if (SparseClassData != nullptr) {
        SparseClassDataStruct->DestroyStruct(SparseClassData);
        RuntimeFree(SparseClassData);
    }
}

void UClass::Serialize(FArchive& Ar) {
    UStruct::Serialize(Ar);
    const EGame Game = Ar.GetGame();
    if (Game == EGame::GAME_AWayOut)
        Ar.SkipBytes(4);
    int32 FuncCount = Ar.ReadCount(12);
    for (int32 i = 0; i < FuncCount && !Ar.IsError(); i++) {
        FName FunctionName;
        UObject* FunctionObject = nullptr;
        Ar << FunctionName << FunctionObject;
        if (UFunction* Function = Cast<UFunction>(FunctionObject))
            AddFunctionToFunctionMap(Function, FunctionName);
    }
    uint32 Flags = 0;
    UObject* Within = nullptr;
    UObject* GeneratedBy = nullptr;
    Ar << Flags;
    if (Game == EGame::GAME_StarWarsJediFallenOrder || Game == EGame::GAME_StarWarsJediSurvivor || Game == EGame::GAME_AshesOfCreation)
        Ar.SkipBytes(4);
    Ar << Within << ClassConfigName << GeneratedBy;
    ClassFlags = EClassFlags(Flags & ~uint32(CLASS_Native | CLASS_Intrinsic));
    ClassWithin = Cast<UClass>(Within);
    int32 InterfaceCount = Ar.ReadCount(12);
    for (int32 i = 0; i < InterfaceCount && !Ar.IsError(); i++) {
        UObject* InterfaceClass = nullptr;
        FImplementedInterface Implemented;
        Ar << InterfaceClass << Implemented.PointerOffset << Implemented.bImplementedByK2;
        Implemented.Class = Cast<UClass>(InterfaceClass);
        if (Implemented.Class != nullptr)
            Interfaces.Add(Implemented);
    }
    bool bDeprecatedForceScriptOrder = false;
    FName Dummy;
    bool bCooked = false;
    FPackageIndex DefaultObjectIndex;
    Ar << bDeprecatedForceScriptOrder << Dummy;
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::ADD_COOKED_TO_UCLASS)
        Ar << bCooked;
    Ar << DefaultObjectIndex;
    ClassDefaultObjectIndex = DefaultObjectIndex.Index;
    //! Borderlands 4 adds a map of uint64 to int32.
    if (Game == EGame::GAME_Borderlands4)
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(12)) * 12);
    LinkAfterSuper();
}

namespace {

ankerl::unordered_dense::map<const UClass*, std::vector<UClass*>>& GetClassesWaitingForSuper() {
    static ankerl::unordered_dense::map<const UClass*, std::vector<UClass*>> Waiting;
    return Waiting;
}

}

void UClass::LinkAfterSuper() {
    UClass* Super = GetSuperClass();
    if (Super != nullptr && !Super->IsLinked()) {
        GetClassesWaitingForSuper()[Super].push_back(this);
        return;
    }
    if (Super != nullptr) {
        ClassConstructor = Super->ClassConstructor;
        NativeSize = Super->NativeSize;
        ClassCastFlags = Super->ClassCastFlags;
        ClassFlags = EClassFlags(ClassFlags | (Super->ClassFlags & (CLASS_HasInstancedReference | CLASS_DefaultToInstanced)));
    }
    Link();
    ResolveExportsWaitingForClass(this);
    auto Waiting = GetClassesWaitingForSuper().extract(this);
    if (!Waiting.has_value())
        return;
    for (UClass* Child : Waiting->second)
        Child->LinkAfterSuper();
}

FName UEnum::GetNameByIndex(int32 Index) const {
    return Names.IsValidIndex(Index) ? Names[Index].first : FName();
}

int32 UEnum::GetIndexByValue(int64 Value) const {
    for (int32 i = 0; i < Names.Num(); i++)
        if (Names[i].second == Value)
            return i;
    return INDEX_NONE;
}

int32 UEnum::GetIndexByName(FName InName) const {
    for (int32 i = 0; i < Names.Num(); i++)
        if (Names[i].first == InName)
            return i;
    const auto ShortText = [](std::string_view Text) {
        std::size_t Colon = Text.rfind("::");
        return Colon == std::string_view::npos ? Text : Text.substr(Colon + 2);
    };
    std::string_view Wanted = ShortText(InName.getText());
    for (int32 i = 0; i < Names.Num(); i++) {
        if (Names[i].first.getNumber() != InName.getNumber())
            continue;
        std::string_view Short = ShortText(Names[i].first.getText());
        if (Short.size() == Wanted.size() && FString(Short).Equals(FString(Wanted), ESearchCase::IgnoreCase))
            return i;
    }
    const FName Redirected = FCoreRedirects::GetRedirectedEnumValueName(GetFName(), InName);
    return Redirected != InName ? GetIndexByName(Redirected) : INDEX_NONE;
}

int64 UEnum::GetValueByName(FName InName) const {
    int32 Index = GetIndexByName(InName);
    return Index == INDEX_NONE ? INDEX_NONE : Names[Index].second;
}

FName UEnum::GetNameByValue(int64 Value) const {
    return GetNameByIndex(GetIndexByValue(Value));
}

FString UEnum::GetNameStringByIndex(int32 Index) const {
    if (!Names.IsValidIndex(Index))
        return FString();
    std::string Full = Names[Index].first.toString();
    std::size_t Colon = Full.rfind("::");
    return FString(Colon == std::string::npos ? std::string_view(Full) : std::string_view(Full).substr(Colon + 2));
}

FString UEnum::GetNameStringByValue(int64 Value) const {
    return GetNameStringByIndex(GetIndexByValue(Value));
}

FText UEnum::GetDisplayNameTextByIndex(int32 Index) const {
    return FText::FromString(GetNameStringByIndex(Index));
}

int64 UEnum::GetMaxEnumValue() const {
    if (Names.Num() == 0)
        return 0;
    int64 Max = Names[0].second;
    for (const auto& [Name, Value] : Names)
        Max = std::max(Max, Value);
    return Max;
}

void UEnum::Serialize(FArchive& Ar) {
    UField::Serialize(Ar);
    const bool bTightlyPacked = Ar.UEVer() >= EUnrealEngineObjectUE4Version::TIGHTLY_PACKED_ENUMS;
    const bool bInt64Values = Ar.CustomVerAtLeast(FCoreObjectVersion::GUID, FCoreObjectVersion::EnumProperties, EGame::GAME_UE4_15);
    if (bTightlyPacked && !bInt64Values && Ar.GetGame() == EGame::GAME_StateOfDecay2)
        Ar.SkipBytes(4);
    const int32 Count = Ar.ReadCount(bTightlyPacked ? (bInt64Values ? 16 : 9) : 8);
    for (int32 i = 0; i < Count && !Ar.IsError(); i++) {
        FName EntryName;
        int64 Value = i;
        Ar << EntryName;
        if (bInt64Values)
            Ar << Value;
        else if (bTightlyPacked) {
            uint8 ByteValue = 0;
            Ar << ByteValue;
            Value = ByteValue;
        }
        Names.Add({EntryName, Value});
    }
    if (Ar.UEVer() < EUnrealEngineObjectUE4Version::ENUM_CLASS_SUPPORT) {
        bool bIsNamespace = false;
        Ar << bIsNamespace;
        CppForm = bIsNamespace ? ECppForm::Namespaced : ECppForm::Regular;
    } else {
        uint8 Form = 0;
        Ar << Form;
        CppForm = static_cast<ECppForm>(Form);
    }
    if (Ar.CustomVerAtLeast(FFortniteMainBranchObjectVersion::GUID, FFortniteMainBranchObjectVersion::EnumUnderlyingType, EGame::GAME_UE5_8)) {
        uint8 UnderlyingTypeByte = static_cast<uint8>(UnderlyingType);
        Ar << UnderlyingTypeByte;
        UnderlyingType = static_cast<EUnderlyingType>(UnderlyingTypeByte);
    }
}

void UClass::SerializeDefaultObject(UObject* Object, FArchive& Ar) {
    SerializeTaggedProperties(Ar, reinterpret_cast<uint8*>(Object));
    if (Ar.GetGame() == EGame::GAME_PUBGNewState)
        SerializeNewStateFields(*Object, Ar);
    if (Ar.IsError() || Ar.GetRemaining() < 4 || !HasAnyClassFlags(CLASS_CompiledFromBlueprint))
        return;
    UObject* StructObject = nullptr;
    Ar << StructObject;
    UScriptStruct* Struct = Cast<UScriptStruct>(StructObject);
    UClass* SuperClass = GetSuperClass();
    if (Struct == nullptr)
        Struct = GetSparseClassDataStruct();
    if (Struct == nullptr || SparseClassData != nullptr) {
        if (StructObject != nullptr && SparseClassData != nullptr)
            Struct->SerializeTaggedProperties(Ar, static_cast<uint8*>(SparseClassData));
        return;
    }
    SparseClassDataStruct = Struct;
    SparseClassData =
        RuntimeMalloc(static_cast<std::size_t>(std::max(Struct->GetStructureSize(), 1)), static_cast<std::size_t>(std::max(Struct->GetMinAlignment(), 16)));
    Struct->InitializeStruct(SparseClassData);
    if (SuperClass != nullptr) {
        SuperClass->GetDefaultObject();
        UScriptStruct* ArchetypeStruct = SuperClass->GetSparseClassDataStruct();
        if (SuperClass->SparseClassData != nullptr && ArchetypeStruct != nullptr && Struct->IsChildOf(ArchetypeStruct))
            ArchetypeStruct->CopyScriptStruct(SparseClassData, SuperClass->SparseClassData);
    }
    if (StructObject != nullptr)
        Struct->SerializeTaggedProperties(Ar, static_cast<uint8*>(SparseClassData));
}

UScriptStruct* UClass::GetSparseClassDataStruct() const {
    for (const UClass* Class = this; Class != nullptr; Class = Class->GetSuperClass())
        if (Class->SparseClassDataStruct != nullptr)
            return Class->SparseClassDataStruct;
    return nullptr;
}

}
