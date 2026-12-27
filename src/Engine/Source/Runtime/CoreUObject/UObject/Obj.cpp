#include "CppUE5Parse/GameTypes/PUBGNewState/PUBGNewStateObjects.h"
#include "CppUE5Parse/Package/Package.h"
#include "CppUE5Parse/Provider/FileProvider.h"
#include "Engine/Source/Runtime/Core/Serialization/Archive.h"
#include "Engine/Source/Runtime/CoreUObject/CoreUObjectPrivate.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Component.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Stack.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"

namespace ue5parse::runtime {

IMPLEMENT_CLASS(UObject, "Object")

FString UObject::GetPathName(const UObject* StopOuter) const {
    FString Result;
    if (this == StopOuter)
        return Result;
    UObject* ObjOuter = GetOuter();
    if (ObjOuter != nullptr && ObjOuter != StopOuter) {
        Result = ObjOuter->GetPathName(StopOuter);
        bool bOuterIsPackage = ObjOuter->IsA<UPackage>();
        bool bOuterOuterIsPackage = ObjOuter->GetOuter() != nullptr && ObjOuter->GetOuter()->IsA<UPackage>();
        Result += !bOuterIsPackage && bOuterOuterIsPackage ? u":" : u".";
    }
    Result += GetName();
    return Result;
}

FString UObject::GetFullName() const {
    FString Result = GetClass() ? GetClass()->GetName() : FString("None");
    Result += u" ";
    Result += GetPathName();
    return Result;
}

UPackage* UObject::GetOutermost() const {
    const UObject* Top = this;
    while (Top->GetOuter() != nullptr)
        Top = Top->GetOuter();
    return static_cast<UPackage*>(const_cast<UObject*>(Top));
}

bool IsObjectOfCastFlags(const UObject* Object, uint64 CastFlags) {
    UClass* Class = Object->GetClass();
    return Class != nullptr && Class->HasAnyCastFlag(CastFlags);
}

bool UObject::IsA(const UClass* SomeBase) const {
    UClass* Class = GetClass();
    return Class != nullptr && Class->IsChildOf(SomeBase);
}

UObject* UObject::GetTypedOuter(const UClass* Target) const {
    for (UObject* Outer = GetOuter(); Outer != nullptr; Outer = Outer->GetOuter())
        if (Outer->IsA(Target))
            return Outer;
    return nullptr;
}

bool UObject::IsInOuter(const UObject* SomeOuter) const {
    for (UObject* Outer = GetOuter(); Outer != nullptr; Outer = Outer->GetOuter())
        if (Outer == SomeOuter)
            return true;
    return false;
}

bool UObject::IsTemplate(EObjectFlags TemplateTypes) const {
    for (const UObject* Object = this; Object != nullptr; Object = Object->GetOuter())
        if (Object->HasAnyFlags(TemplateTypes))
            return true;
    return false;
}

UObject* UObject::GetArchetype() const {
    if (FLinkerLoad* ObjectLinker = GetLinker())
        if (UObject* Archetype = ObjectLinker->GetExportTemplate(GetLinkerIndex()))
            return Archetype;
    return GetArchetypeFromRequiredInfo(GetClass(), GetOuter(), GetFName(), GetFlags());
}

namespace {

//! UE loads every export of an imported package, so it finds archetypes that this loader has not created yet.
UObject* FindObjectWithOuter(UObject* Outer, const UClass* Class, FName Name) {
    if (UObject* Found = StaticFindObjectFast(Class, Outer, Name))
        return Found;
    if (FLinkerLoad* OuterLinker = Outer->GetLinker())
        OuterLinker->CreateSubobjectExport(Outer->GetLinkerIndex(), Name);
    return StaticFindObjectFast(Class, Outer, Name);
}

}

UObject* UObject::GetArchetypeFromRequiredInfo(UClass* Class, const UObject* Outer, FName Name, EObjectFlags ObjectFlags) {
    if (ObjectFlags & RF_ClassDefaultObject) {
        UClass* Super = Class->GetSuperClass();
        return Super ? Super->GetDefaultObject() : nullptr;
    }
    if (Outer == nullptr || Outer->IsA<UPackage>())
        return Class->GetDefaultObject();
    UObject* ArchetypeToSearch = Outer->GetArchetype();
    if (ArchetypeToSearch == nullptr)
        return Class->GetDefaultObject();
    if (UObject* Found = FindObjectWithOuter(ArchetypeToSearch, Class, Name))
        return Found;
    //! UE 4.7 adds the archetypes of inherited components and of the components of blueprint classes.
    if (GetRuntimeProvider().getGame() < EGame::GAME_UE4_7)
        return Class->GetDefaultObject();
    UObject* Result = nullptr;
    if ((ObjectFlags & RF_InheritableComponentTemplate) && Outer->IsA<UClass>()) {
        for (const UClass* Super = static_cast<const UClass*>(Outer)->GetSuperClass(); Super != nullptr && Super->HasAllClassFlags(CLASS_CompiledFromBlueprint);
             Super = Super->GetSuperClass()) {
            Result = FindObjectWithOuter(const_cast<UClass*>(Super), Class, Name);
            if (Result != nullptr)
                break;
        }
    } else
        Result = ArchetypeToSearch->GetClass()->FindArchetype(Class, Name);
    return Result != nullptr ? Result : Class->GetDefaultObject();
}

UWorld* UObject::GetWorld() const {
    if (UObject* Outer = GetOuter())
        return Outer->GetWorld();
    return nullptr;
}

UFunction* UObject::FindFunction(FName InName) const {
    return GetClass()->FindFunctionByName(InName);
}

UFunction* UObject::FindFunctionChecked(FName InName) const {
    UFunction* Function = FindFunction(InName);
    if (Function == nullptr) {
        FString Message = FString("Failed to find function ") + NameToString(InName) + FString(" in ") + GetFullName();
        if (FFrame* Frame = FFrame::GetThreadLocalTopStackFrame())
            Frame->KismetExecutionMessage("MissingFunction", Message.ToUtf8(), EBlueprintExceptionType::NonFatalError);
        else
            ReportLoadProblem("script.function_missing", Message);
    }
    return Function;
}

void UObject::ConditionalPostLoad() {
    if (!HasAnyFlags(RF_NeedPostLoad))
        return;
    ClearFlags(RF_NeedPostLoad);
    PostLoad();
    SetFlags(RF_LoadCompleted);
}

void UObject::SerializeScriptProperties(FArchive& Ar) {
    GetClass()->SerializeTaggedProperties(Ar, reinterpret_cast<uint8*>(this));
}

namespace {

void SerializeLegacyStateFrame(FArchive& Ar) {
    using V3 = EUnrealEngineObjectUE3Version;
    const FPackageFileVersion Version = Ar.UEVer();
    int32 Node = 0;
    if (Version >= V3::Release51) {
        Ar << Node;
        Ar.SkipBytes(sizeof(int32));
    } else {
        int32 OldClass = 0;
        Ar << OldClass;
        if (OldClass != 0)
            Ar.SkipBytes(sizeof(int32));
    }
    if (Version < V3::Release52)
        Ar.SkipBytes(sizeof(int32));
    Ar.SkipBytes(Version < V3::REDUCED_PROBEMASK_REMOVED_IGNOREMASK ? sizeof(int64) : sizeof(int32));
    if (Version >= V3::REDUCED_STATEFRAME_LATENTACTION_SIZE)
        Ar.SkipBytes(sizeof(int16));
    else if (Version >= V3::Release55)
        Ar.SkipBytes(sizeof(int32));
    if (Version >= V3::AddedStateStackToUStateFrame) {
        int32 StateCount = 0;
        Ar << StateCount;
        Ar.SkipBytes(static_cast<int64>(StateCount) * 9);
    }
    if (Node != 0)
        Ar.SkipBytes(sizeof(int32));
}

//! UE3 RF_HasStack: the export has a state frame, the execution stack of an object with state code.
constexpr uint64 RF_LegacyHasStack = 0x0000000002000000;

bool HasLegacyStateFrame(const UObject& Object) {
    const FLinkerLoad* Linker = Object.GetLinker();
    if (Linker == nullptr || Object.GetLinkerIndex() == INDEX_NONE)
        return false;
    return (Linker->GetPackage().getExport(static_cast<std::size_t>(Object.GetLinkerIndex())).legacyObjectFlags & RF_LegacyHasStack) != 0;
}

bool IsLegacyComponent(const UObject& Object) {
    const UClass* ActorComponentClass = FindNativeClass(FName("ActorComponent"));
    return Object.IsA(UComponent::StaticClass()) || (ActorComponentClass != nullptr && Object.IsA(ActorComponentClass));
}

//! UE3 writes the state frame, the template of a component and the net index before the tagged properties.
void SerializeLegacyObjectHeader(const UObject& Object, FArchive& Ar) {
    using V3 = EUnrealEngineObjectUE3Version;
    const FPackageFileVersion Version = Ar.UEVer();
    if (Version < V3::Release40)
        Ar.SkipBytes(2 * sizeof(int32));
    if (Version < V3::Release47 || HasLegacyStateFrame(Object))
        SerializeLegacyStateFrame(Ar);
    if (Version >= V3::REMOVE_SIZE_VJOINTPOS && IsLegacyComponent(Object)) {
        Ar.SkipBytes(sizeof(int32));
        if (Version < V3::FIXED_COMPONENT_TEMPLATES) {
            FName TemplateName;
            Ar << TemplateName;
        }
    }
    if (Version >= V3::LINKERFREE_PACKAGEMAP) {
        int32 NetIndex = 0;
        Ar << NetIndex;
        //! Paladins follows a net index of -1 with 8 bytes that CUE4Parse does not know.
        if (Ar.GetGame() == EGame::GAME_Paladins && NetIndex == -1)
            Ar.SkipBytes(8);
    }
}

}

void SerializeNewStateFields(UObject& Object, FArchive& Ar) {
    const bool bDefaultObject = Object.HasAnyFlags(RF_ClassDefaultObject);
    const NewStateLayout* Layout = nullptr;
    for (const UClass* Class = Object.GetClass(); Class != nullptr && Layout == nullptr; Class = Class->GetSuperClass()) {
        Layout = findNewStateLayout(Class->GetName().ToUtf8());
        if (Layout != nullptr && !Layout->appliesTo(bDefaultObject))
            return;
    }
    if (Layout == nullptr)
        return;
    FString String;
    FText Text;
    for (const NewStateField& Field : Layout->fields) {
        switch (Field.kind) {
        case NewStateFieldKind::None:
            return;
        case NewStateFieldKind::Skip:
            Ar.SkipBytes(Field.size);
            break;
        case NewStateFieldKind::String:
            Ar << String;
            break;
        case NewStateFieldKind::Text:
            Ar << Text;
            break;
        case NewStateFieldKind::Property:
            const FProperty* Property = Object.GetClass()->FindPropertyByName(FName(Field.property));
            UE5PARSE_CHECK(Property != nullptr);
            Property->SerializeItem(Ar, Property->ContainerPtrToValuePtr<void>(&Object));
            break;
        }
    }
}

void UObject::Serialize(FArchive& Ar) {
    const bool bLegacy = Ar.GetGame() < EGame::GAME_UE4_0;
    if (bLegacy)
        SerializeLegacyObjectHeader(*this, Ar);
    SerializeScriptProperties(Ar);
    if (Ar.IsError())
        return;
    if (bLegacy) {
        FName LegacyName;
        if (Ar.UEVer() < EUnrealEngineObjectUE3Version::Release57)
            Ar << LegacyName;
        if (Ar.UEVer() < EUnrealEngineObjectUE3Version::Release58)
            Ar << LegacyName;
        return;
    }
    if (Ar.GetGame() == EGame::GAME_PUBGNewState)
        SerializeNewStateFields(*this, Ar);
    bool bHasGuid = false;
    Ar << bHasGuid;
    if (bHasGuid) {
        FGuid Guid;
        Ar << Guid;
    }
}

FString GetNameSafe(const UObject* Object) {
    return Object ? Object->GetName() : FString("None");
}

FString GetPathNameSafe(const UObject* Object) {
    return Object ? Object->GetPathName() : FString("None");
}

}
