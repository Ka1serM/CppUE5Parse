#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string_view>
#include <vector>

#include <ankerl/unordered_dense.h>

#include "CppUE5Parse/Provider/FileProvider.h"
#include "CppUE5Parse/Schema/Mappings.h"
#include "Engine/Source/Runtime/CoreUObject/CoreUObjectPrivate.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Stack.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"

namespace ue5parse::runtime {

namespace {

struct FNativeRegistry {
    ankerl::unordered_dense::map<FName, const FNativeClassInfo*, FNameHasher> ClassInfos;
    ankerl::unordered_dense::map<FName, const FNativeStructInfo*, FNameHasher> StructInfos;
    ankerl::unordered_dense::map<FName, const FNativeEnumInfo*, FNameHasher> EnumInfos;
    ankerl::unordered_dense::map<FName, const FNativeDelegateFunctionInfo*, FNameHasher> DelegateInfos;
    ankerl::unordered_dense::map<FName, TArray<std::span<const FNativeFunction>>, FNameHasher> FunctionTables;

    const FRuntime* Runtime = nullptr;
    const FileProvider* Provider = nullptr;
    ankerl::unordered_dense::set<FName, FNameHasher> ScriptClassNames;
    ankerl::unordered_dense::map<FName, FName, FNameHasher> ScriptObjectPackages;

    ankerl::unordered_dense::map<FName, UClass*, FNameHasher> Classes;
    ankerl::unordered_dense::set<const UStruct*> DynamicClasses;
    ankerl::unordered_dense::map<FName, UScriptStruct*, FNameHasher> Structs;
    ankerl::unordered_dense::map<FName, UScriptStruct*, FNameHasher> UnknownStructs;
    ankerl::unordered_dense::map<FName, UEnum*, FNameHasher> Enums;
    ankerl::unordered_dense::map<FName, UFunction*, FNameHasher> DelegateFunctions;
    ankerl::unordered_dense::map<FName, int32, FNameHasher> ReservedClassSizes;
    ankerl::unordered_dense::map<FName, int32, FNameHasher> ReservedStructSizes;
    TArray<std::pair<UObject*, FName>> PendingOuters;
    TArray<std::pair<UClass*, FName>> PendingClassBodies;
    int32 BuildDepth = 0;
    TArray<std::atomic<UClass*>*> ClassCaches;
    TArray<std::atomic<UScriptStruct*>*> StructCaches;
    TArray<std::atomic<UEnum*>*> EnumCaches;
    bool bBootstrapping = false;
};

FNativeRegistry& GetRegistry() {
    static FNativeRegistry Registry;
    return Registry;
}

const StructSchema* FindSchema(FName Name) {
    FNativeRegistry& Registry = GetRegistry();
    return Registry.Provider ? Registry.Provider->getMappings().findStruct(Name) : nullptr;
}

const char* const IntrinsicClassNames[] = {"Object",
                                           "Field",
                                           "Struct",
                                           "ScriptStruct",
                                           "Function",
                                           "DelegateFunction",
                                           "SparseDelegateFunction",
                                           "Class",
                                           "Enum",
                                           "Package",
                                           "Interface",
                                           "Property",
                                           "NumericProperty",
                                           "ByteProperty",
                                           "Int8Property",
                                           "Int16Property",
                                           "IntProperty",
                                           "Int64Property",
                                           "UInt16Property",
                                           "UInt32Property",
                                           "UInt64Property",
                                           "FloatProperty",
                                           "DoubleProperty",
                                           "BoolProperty",
                                           "ObjectPropertyBase",
                                           "ObjectProperty",
                                           "WeakObjectProperty",
                                           "LazyObjectProperty",
                                           "SoftObjectProperty",
                                           "ClassProperty",
                                           "SoftClassProperty",
                                           "InterfaceProperty",
                                           "NameProperty",
                                           "StrProperty",
                                           "TextProperty",
                                           "ArrayProperty",
                                           "MapProperty",
                                           "SetProperty",
                                           "StructProperty",
                                           "DelegateProperty",
                                           "MulticastDelegateProperty",
                                           "MulticastInlineDelegateProperty",
                                           "MulticastSparseDelegateProperty",
                                           "EnumProperty"};

bool IsIntrinsic(FName Name) {
    for (const char* Intrinsic : IntrinsicClassNames)
        if (Name == FName(Intrinsic))
            return true;
    return false;
}

FName GetPackageName(FName ObjectName) {
    FNativeRegistry& Registry = GetRegistry();
    if (auto Info = Registry.ClassInfos.find(ObjectName); Info != Registry.ClassInfos.end())
        return FName(Info->second->Package);
    if (auto Info = Registry.StructInfos.find(ObjectName); Info != Registry.StructInfos.end())
        return FName(Info->second->Package);
    if (auto Info = Registry.EnumInfos.find(ObjectName); Info != Registry.EnumInfos.end())
        return FName(Info->second->Package);
    if (auto Found = Registry.ScriptObjectPackages.find(ObjectName); Found != Registry.ScriptObjectPackages.end())
        return Found->second;
    return FName("/Script/CoreUObject");
}

//! A native type lays its unbound mapped properties out after the largest native type that derives from it, so they never overlap a derived member.
template <class TInfo, class TSuperOf, class TSizeOf>
int32 GetReservedSize(ankerl::unordered_dense::map<FName, int32, FNameHasher>& Cache,
                      const ankerl::unordered_dense::map<FName, const TInfo*, FNameHasher>& Infos, FName Name, TSuperOf SuperOf, TSizeOf SizeOf) {
    if (auto Found = Cache.find(Name); Found != Cache.end())
        return Found->second;
    int32 Reserved = 0;
    for (const auto& [InfoName, Info] : Infos) {
        for (const TInfo* Walk = Info; Walk != nullptr;) {
            if (FName(Walk->Name) == Name) {
                Reserved = std::max(Reserved, SizeOf(*Info));
                break;
            }
            if (SuperOf(*Walk) == nullptr)
                break;
            auto Super = Infos.find(FName(SuperOf(*Walk)));
            Walk = Super != Infos.end() ? Super->second : nullptr;
        }
    }
    Cache[Name] = Reserved;
    return Reserved;
}

int32 GetReservedClassSize(FName Name) {
    FNativeRegistry& Registry = GetRegistry();
    return GetReservedSize(
        Registry.ReservedClassSizes, Registry.ClassInfos, Name, [](const FNativeClassInfo& Info) { return Info.SuperName; },
        [](const FNativeClassInfo& Info) { return Info.Size; });
}

int32 GetReservedStructSize(FName Name) {
    FNativeRegistry& Registry = GetRegistry();
    return GetReservedSize(
        Registry.ReservedStructSizes, Registry.StructInfos, Name, [](const FNativeStructInfo& Info) { return Info.Super; },
        [](const FNativeStructInfo& Info) { return Info.Ops->Size; });
}

UFunction* CreateNativeFunction(UClass* Class, const FNativeFunction& Native);

bool IsCppCompatible(const FProperty* Property) {
    if (const FStructProperty* Struct = CastField<FStructProperty>(Property))
        return Struct->Struct != nullptr && Struct->Struct->CppStructOps != nullptr && Struct->Struct->GetStructureSize() == Struct->Struct->CppStructOps->Size;
    if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
        return Array->Inner != nullptr && IsCppCompatible(Array->Inner);
    if (const FSetProperty* Set = CastField<FSetProperty>(Property))
        return Set->ElementProp != nullptr && IsCppCompatible(Set->ElementProp);
    if (const FOptionalProperty* Optional = CastField<FOptionalProperty>(Property))
        return Optional->ValueProperty != nullptr && IsCppCompatible(Optional->ValueProperty);
    if (const FMapProperty* Map = CastField<FMapProperty>(Property))
        return Map->KeyProp != nullptr && Map->ValueProp != nullptr && IsCppCompatible(Map->KeyProp) && IsCppCompatible(Map->ValueProp);
    if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
        return Bool->IsNativeBool();
    return true;
}

FProperty* CreatePropertyFromTypeString(FName Name, std::string_view& Type, FFieldVariant Owner);

bool BindNativeBitfield(FProperty* Property, const FNativeMember& Member) {
    auto* Bool = CastField<FBoolProperty>(Property);
    if (Bool == nullptr || Member.Size <= 0)
        return false;
    std::vector<std::max_align_t> Owner((static_cast<std::size_t>(Member.Size) + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
    Member.SetBit(Owner.data());
    const auto* Bytes = reinterpret_cast<const uint8*>(Owner.data());
    int32 Offset = INDEX_NONE;
    for (int32 Index = 0; Index < Member.Size; Index++) {
        if (Bytes[Index] == 0)
            continue;
        if (Offset != INDEX_NONE || !std::has_single_bit(Bytes[Index]))
            return false;
        Offset = Index;
    }
    if (Offset == INDEX_NONE)
        return false;
    Bool->SetBoolSize(1, false, Bytes[Offset]);
    Bool->Link();
    Bool->ArrayDim = 1;
    Bool->Offset_Internal = Offset;
    Bool->FlagsPrivate = Bool->FlagsPrivate | RF_MarkAsNative;
    Bool->PropertyFlags = EPropertyFlags(uint64(Bool->PropertyFlags) | Member.PropertyFlags);
    if (Member.RepNotifyFunc != nullptr)
        Bool->RepNotifyFunc = FName(Member.RepNotifyFunc);
    return true;
}

//! The size of a single native enum member, from the underlying type that ends its type string, or 0 for any other member.
int32 NativeEnumSize(const FNativeMember& Member) {
    const std::string_view Type(Member.Type);
    if (!Type.starts_with("Enum:"))
        return 0;
    const std::string_view Underlying = Type.substr(Type.rfind(':') + 1);
    const int32 Size = Underlying.ends_with("8") ? 1 : Underlying.ends_with("16") ? 2 : Underlying.ends_with("32") ? 4 : Underlying.ends_with("64") ? 8 : 0;
    return Size == Member.Size ? Size : 0;
}

bool BindNativeMember(FProperty* Property, const FNativeMember& Member) {
    if (Member.SetBit != nullptr)
        return BindNativeBitfield(Property, Member);
    Property->Link();
    //! A native enum is as wide as the widest game has it, and the narrower enum of another game fills its low bytes, as the targets are little-endian.
    const bool bNarrowerEnum = (CastField<FEnumProperty>(Property) != nullptr || CastField<FByteProperty>(Property) != nullptr) && Property->ElementSize > 0
                               && Property->ElementSize < NativeEnumSize(Member);
    const int32 ArrayDim = bNarrowerEnum ? 1 : Property->ElementSize > 0 ? Member.Size / Property->ElementSize : 0;
    if (!bNarrowerEnum && (ArrayDim < 1 || ArrayDim * Property->ElementSize != Member.Size))
        return false;
    if (!IsCppCompatible(Property))
        return false;
    Property->ArrayDim = ArrayDim;
    Property->Offset_Internal = Member.Offset;
    Property->FlagsPrivate = Property->FlagsPrivate | RF_MarkAsNative;
    Property->PropertyFlags = EPropertyFlags(uint64(Property->PropertyFlags) | Member.PropertyFlags);
    if (Member.RepNotifyFunc != nullptr)
        Property->RepNotifyFunc = FName(Member.RepNotifyFunc);
    return true;
}

void AddNativeMemberProperties(UStruct* Struct, std::span<const FNativeMember> Members, std::span<const std::pair<FName, FProperty*>> Mapped) {
    for (const FNativeMember& Member : Members) {
        const FName Name(Member.Name);
        if (std::ranges::any_of(Mapped, [Name](const auto& Entry) { return Entry.first == Name; }))
            continue;
        const FString Where = Struct->GetName() + FString(".") + FString(Member.Name);
        std::string_view Type(Member.Type);
        FProperty* Property = CreatePropertyFromTypeString(Name, Type, Struct);
        if (Property == nullptr || !Type.empty()) {
            ReportLoadProblem("native.property_type", Where + FString(" of type ") + FString(Member.Type));
            delete Property;
            continue;
        }
        if (!BindNativeMember(Property, Member)) {
            ReportLoadProblem("native.member_layout", Where + FString(" of type ") + FString(Member.Type));
            delete Property;
            continue;
        }
        Struct->AddCppProperty(Property);
    }
}

void AddMappedProperties(UStruct* Struct, const StructSchema* Schema, std::span<const FNativeMember> Members, TArray<FProperty*>& Unbound) {
    Struct->OwnUnversionedSlots.Empty();
    TArray<std::pair<FName, FProperty*>> Created;
    if (Schema == nullptr) {
        AddNativeMemberProperties(Struct, Members, {});
        return;
    }
    for (const PropertyInfo& Info : Schema->properties) {
        if (Info.arrayIndex != 0 || Info.type == nullptr)
            continue;
        FProperty* Property = CreatePropertyFromMappings(Info.name, *Info.type, Info.arrayDim, Struct);
        if (Property == nullptr) {
            ReportLoadProblem("native.property_type", Struct->GetName() + FString(".") + FString(Info.name.toString()));
            continue;
        }
        const FNativeMember* Member = nullptr;
        for (const FNativeMember& Candidate : Members)
            if (Info.name == FName(Candidate.Name))
                Member = &Candidate;
        if (Member != nullptr && !BindNativeMember(Property, *Member)) {
            ReportLoadProblem("native.member_layout", Struct->GetName() + FString(".") + FString(Member->Name));
            Member = nullptr;
        }
        if (Member == nullptr)
            Unbound.Add(Property);
        Struct->AddCppProperty(Property);
        Created.Add({Info.name, Property});
    }
    AddNativeMemberProperties(Struct, Members, std::span<const std::pair<FName, FProperty*>>(Created.GetData(), static_cast<std::size_t>(Created.Num())));
    Struct->OwnUnversionedSlots.Reserve(Schema->propertyCount);
    for (uint16 Index = 0; Index < Schema->propertyCount; Index++) {
        const PropertyInfo* Slot = Schema->slots[Index];
        FProperty* Property = nullptr;
        if (Slot != nullptr)
            for (const auto& [Name, CreatedProperty] : Created)
                if (Name == Slot->name) {
                    Property = CreatedProperty;
                    break;
                }
        Struct->OwnUnversionedSlots.Add(UStruct::FUnversionedSlot{Property, Slot ? static_cast<int32>(Slot->arrayIndex) : 0});
    }
}

void LinkNativeStruct(UStruct* Struct, int32 Start) {
    int32 Size = Start;
    int32 Alignment = Struct->GetSuperStruct() ? Struct->GetSuperStruct()->GetMinAlignment() : 1;
    for (FField* Field = Struct->ChildProperties; Field != nullptr; Field = Field->Next) {
        FProperty* Property = CastField<FProperty>(Field);
        if (Property == nullptr)
            continue;
        if (Property->HasAnyFlags(RF_MarkAsNative)) {
            int32 Offset = Property->Offset_Internal;
            Property->Link();
            Property->Offset_Internal = Offset;
        } else {
            Property->Link();
            Size = Property->SetupOffset(Size);
        }
        Alignment = std::max(Alignment, Property->GetMinAlignment());
    }
    Struct->PropertiesSize = Size;
    Struct->MinAlignment = Alignment;
    Struct->BuildPropertyChains();
    if (UScriptStruct* ScriptStruct = Cast<UScriptStruct>(Struct))
        ScriptStruct->PrepareCppStructOps();
    if (UClass* Class = Cast<UClass>(Struct))
        for (UField* Child = Class->Children; Child != nullptr; Child = Child->Next)
            if (UFunction* Function = Cast<UFunction>(Child))
                Class->AddFunctionToFunctionMap(Function, Function->GetFName());
}

UClass* BuildNativeClass(FName Name);

void ProcessPendingOuters() {
    FNativeRegistry& Registry = GetRegistry();
    if (Registry.bBootstrapping)
        return;
    while (Registry.PendingOuters.Num() > 0) {
        auto [Object, PackageName] = Registry.PendingOuters.Pop();
        RenameObject(Object, Object->GetFName(), CreatePackage(NameToString(PackageName)));
    }
}

//! The bootstrap types cannot be laid out by their own (unbuilt) classes yet.
template <class T>
T* ConstructTypeObject(UClass* MetaClass, FName Name) {
    UClass* AllocationClass = MetaClass;
    int32 Size = sizeof(T);
    if (AllocationClass != nullptr && AllocationClass->IsLinked())
        Size = std::max(Size, AllocationClass->GetPropertiesSize());
    void* Memory = RuntimeMalloc(static_cast<std::size_t>(Size), 16);
    std::memset(Memory, 0, static_cast<std::size_t>(Size));
    T* Object = static_cast<T*>(Memory);
    SetPendingIdentity(Object, MetaClass ? MetaClass : reinterpret_cast<UClass*>(Object), nullptr, Name, RF_Public | RF_MarkAsNative);
    InternalConstructor<T>(FObjectInitializer(Object, nullptr, false, false));
    return Object;
}

UClass* DeclareNativeClass(FName Name) {
    FNativeRegistry& Registry = GetRegistry();
    if (auto Found = Registry.Classes.find(Name); Found != Registry.Classes.end())
        return Found->second;
    if (!Registry.ClassInfos.contains(Name) && !Registry.ScriptClassNames.contains(Name))
        return nullptr;
    bool bIsMetaClass = Name == FName("Class");
    UClass* MetaClass = bIsMetaClass ? nullptr : DeclareNativeClass(FName("Class"));
    if (auto Found = Registry.Classes.find(Name); Found != Registry.Classes.end())
        return Found->second;
    UClass* Class = ConstructTypeObject<UClass>(MetaClass, MakeName(Name.getText()));
    Registry.Classes[Name] = Class;
    Registry.PendingClassBodies.Add({Class, Name});
    return Class;
}

void BuildNativeClassBody(UClass* Class, FName Name);

void BuildPendingClassBodies() {
    FNativeRegistry& Registry = GetRegistry();
    Registry.BuildDepth++;
    while (Registry.PendingClassBodies.Num() > 0) {
        auto [Class, Name] = Registry.PendingClassBodies.Pop();
        BuildNativeClassBody(Class, Name);
    }
    Registry.BuildDepth--;
}

//! A class member refers to a class only by pointer, so class bodies wait until the struct or class being built is linked.
class FNativeBuildScope {
public:
    FNativeBuildScope() { GetRegistry().BuildDepth++; }
    ~FNativeBuildScope() {
        if (--GetRegistry().BuildDepth == 0)
            BuildPendingClassBodies();
    }
    FNativeBuildScope(const FNativeBuildScope&) = delete;
    FNativeBuildScope& operator=(const FNativeBuildScope&) = delete;
};

UClass* BuildNativeClass(FName Name) {
    FNativeBuildScope Scope;
    return DeclareNativeClass(Name);
}

UClass* BuildLinkedNativeClass(FName Name) {
    UClass* Class = BuildNativeClass(Name);
    if (Class != nullptr)
        BuildNativeClassBody(Class, Name);
    return Class;
}

void BuildNativeClassBody(UClass* Class, FName Name) {
    if (Class->IsLinked())
        return;
    FNativeRegistry& Registry = GetRegistry();
    auto InfoIt = Registry.ClassInfos.find(Name);
    const FNativeClassInfo* Info = InfoIt != Registry.ClassInfos.end() ? InfoIt->second : nullptr;
    const StructSchema* Schema = FindSchema(Name);
    //! A script class with no native port and no mappings keeps its tagged properties as unknown properties.
    if (Info == nullptr && Schema == nullptr && Name != FName("Object"))
        Registry.DynamicClasses.insert(Class);

    FName SuperName;
    if (Info != nullptr)
        SuperName = Info->SuperName ? FName(Info->SuperName) : FName();
    else if (Schema != nullptr)
        SuperName = Schema->superName;
    else if (Name != FName("Object"))
        SuperName = FName("Object");
    UClass* Super = SuperName.isNone() ? nullptr : BuildLinkedNativeClass(SuperName);
    if (!SuperName.isNone() && Super == nullptr) {
        ReportLoadProblem("native.super_missing", NameToString(Name) + FString(" : ") + NameToString(SuperName));
        Super = BuildLinkedNativeClass(FName("Object"));
    }
    Class->SetSuperStruct(Super);
    Class->ClassFlags = EClassFlags(uint32(CLASS_Native) | (IsIntrinsic(Name) ? uint32(CLASS_Intrinsic) : 0u) | (Info ? Info->ClassFlags : 0u));
    if (Super != nullptr)
        Class->ClassFlags = EClassFlags(Class->ClassFlags | (Super->ClassFlags & (CLASS_DefaultToInstanced | CLASS_HasInstancedReference)));
    Class->ClassCastFlags = (Super ? Super->ClassCastFlags : 0) | (Info ? Info->CastFlags : 0);
    if (Info != nullptr)
        for (const FNativeInterface& Native : Info->Interfaces) {
            UClass* Interface = BuildLinkedNativeClass(FName(Native.Name));
            UE5PARSE_CHECK(Interface != nullptr && Interface->HasAnyClassFlags(CLASS_Interface));
            Class->Interfaces.Add({Interface, Native.PointerOffset, false});
        }
    if (Info != nullptr) {
        Class->ClassConstructor = Info->Constructor;
        Class->NativeSize = Info->Size;
    } else if (Super != nullptr) {
        Class->ClassConstructor = Super->ClassConstructor;
        Class->NativeSize = Super->NativeSize;
    }

    TArray<FProperty*> Unbound;
    AddMappedProperties(Class, IsIntrinsic(Name) ? nullptr : Schema, Info ? Info->Members : std::span<const FNativeMember>(), Unbound);
    int32 Start = Super ? Super->GetPropertiesSize() : 0;
    Start = std::max(Start, Class->NativeSize);
    if (Unbound.Num() > 0 && Info != nullptr)
        Start = std::max(Start, GetReservedClassSize(Name));
    LinkNativeStruct(Class, Start);

    if (Info != nullptr)
        for (const FNativeFunction& Native : Info->Functions)
            CreateNativeFunction(Class, Native);
    if (auto Tables = Registry.FunctionTables.find(Name); Tables != Registry.FunctionTables.end())
        for (std::span<const FNativeFunction> Table : Tables->second)
            for (const FNativeFunction& Native : Table)
                CreateNativeFunction(Class, Native);

    FName Package = Info ? FName(Info->Package) : GetPackageName(Name);
    if (auto Found = Registry.ScriptObjectPackages.find(Name); Registry.ScriptClassNames.contains(Name) && Found != Registry.ScriptObjectPackages.end())
        Package = Found->second;
    Registry.PendingOuters.Add({Class, Package});
    ProcessPendingOuters();
}

FProperty* CreatePropertyFromTypeString(FName Name, std::string_view& Type, FFieldVariant Owner) {
    auto TakeIdentifier = [&Type]() {
        std::size_t End = 0;
        while (End < Type.size() && Type[End] != ':' && Type[End] != '<' && Type[End] != '>' && Type[End] != ',')
            End++;
        std::string_view Identifier = Type.substr(0, End);
        Type.remove_prefix(End);
        return Identifier;
    };
    auto Expect = [&Type](char Char) {
        if (Type.empty() || Type.front() != Char)
            return false;
        Type.remove_prefix(1);
        return true;
    };
    std::string_view Kind = TakeIdentifier();
    if (Kind == "bool") {
        auto* Bool = new FBoolProperty(Owner, Name);
        Bool->SetBoolSize(1, true);
        return Bool;
    }
    if (Kind == "int8")
        return new FInt8Property(Owner, Name);
    if (Kind == "int16")
        return new FInt16Property(Owner, Name);
    if (Kind == "int32")
        return new FIntProperty(Owner, Name);
    if (Kind == "int64")
        return new FInt64Property(Owner, Name);
    if (Kind == "uint8")
        return new FByteProperty(Owner, Name);
    if (Kind == "uint16")
        return new FUInt16Property(Owner, Name);
    if (Kind == "uint32")
        return new FUInt32Property(Owner, Name);
    if (Kind == "uint64")
        return new FUInt64Property(Owner, Name);
    if (Kind == "float")
        return new FFloatProperty(Owner, Name);
    if (Kind == "double")
        return new FDoubleProperty(Owner, Name);
    if (Kind == "Name")
        return new FNameProperty(Owner, Name);
    if (Kind == "Str")
        return new FStrProperty(Owner, Name);
    if (Kind == "Text")
        return new FTextProperty(Owner, Name);
    if (Kind == "FieldPath")
        return new FFieldPathProperty(Owner, Name);
    if (Kind == "Delegate" || Kind == "MulticastDelegate" || Kind == "SparseDelegate") {
        UFunction* Signature = nullptr;
        if (Expect(':')) {
            const FName SignatureName(TakeIdentifier());
            Signature = FindNativeDelegateFunction(SignatureName);
            if (Signature == nullptr)
                return nullptr;
        }
        if (Kind == "Delegate") {
            auto* Delegate = new FDelegateProperty(Owner, Name);
            Delegate->SignatureFunction = Signature;
            return Delegate;
        }
        FMulticastDelegateProperty* Multicast = nullptr;
        if (Kind == "MulticastDelegate")
            Multicast = new FMulticastInlineDelegateProperty(Owner, Name);
        else
            Multicast = new FMulticastSparseDelegateProperty(Owner, Name);
        Multicast->SignatureFunction = Signature;
        return Multicast;
    }
    if (Kind == "Optional") {
        if (!Expect('<'))
            return nullptr;
        auto* Optional = new FOptionalProperty(Owner, Name);
        Optional->ValueProperty = CreatePropertyFromTypeString(Name, Type, Optional);
        if (Optional->ValueProperty == nullptr || !Expect('>')) {
            delete Optional;
            return nullptr;
        }
        return Optional;
    }
    if (Kind == "Array" || Kind == "Set" || Kind == "Map") {
        if (!Expect('<'))
            return nullptr;
        std::unique_ptr<FProperty> Result;
        bool bComplete = false;
        if (Kind == "Array") {
            auto* Array = new FArrayProperty(Owner, Name);
            Result.reset(Array);
            Array->Inner = CreatePropertyFromTypeString(Name, Type, Array);
            bComplete = Array->Inner != nullptr;
        } else if (Kind == "Set") {
            auto* Set = new FSetProperty(Owner, Name);
            Result.reset(Set);
            Set->ElementProp = CreatePropertyFromTypeString(Name, Type, Set);
            bComplete = Set->ElementProp != nullptr;
        } else {
            auto* Map = new FMapProperty(Owner, Name);
            Result.reset(Map);
            Map->KeyProp = CreatePropertyFromTypeString(Name, Type, Map);
            Map->ValueProp = Map->KeyProp && Expect(',') ? CreatePropertyFromTypeString(Name, Type, Map) : nullptr;
            bComplete = Map->KeyProp != nullptr && Map->ValueProp != nullptr;
        }
        if (!bComplete || !Expect('>'))
            return nullptr;
        return Result.release();
    }
    if (!Expect(':'))
        return nullptr;
    FName TypeName(TakeIdentifier());
    if (Kind == "Struct") {
        UScriptStruct* Struct = FindNativeStruct(TypeName);
        if (Struct == nullptr)
            return nullptr;
        auto* StructProperty = new FStructProperty(Owner, Name);
        StructProperty->Struct = Struct;
        return StructProperty;
    }
    if (Kind == "Byte") {
        auto* Byte = new FByteProperty(Owner, Name);
        Byte->Enum = FindNativeEnum(TypeName);
        return Byte;
    }
    if (Kind == "Enum") {
        if (!Expect(':'))
            return nullptr;
        auto Enum = std::make_unique<FEnumProperty>(Owner, Name);
        Enum->Enum = FindNativeEnum(TypeName);
        FProperty* Underlying = CreatePropertyFromTypeString(Name, Type, Enum.get());
        Enum->UnderlyingProp = CastField<FNumericProperty>(Underlying);
        if (Enum->UnderlyingProp == nullptr) {
            delete Underlying;
            return nullptr;
        }
        return Enum.release();
    }
    UClass* Class = BuildNativeClass(TypeName);
    if (Class == nullptr)
        Class = UObject::StaticClass();
    if (Kind == "Object") {
        auto* Object = new FObjectProperty(Owner, Name);
        Object->PropertyClass = Class;
        return Object;
    }
    if (Kind == "Class") {
        auto* ClassProperty = new FClassProperty(Owner, Name);
        ClassProperty->PropertyClass = UClass::StaticClass();
        ClassProperty->MetaClass = Class;
        return ClassProperty;
    }
    if (Kind == "SoftObject") {
        auto* Soft = new FSoftObjectProperty(Owner, Name);
        Soft->PropertyClass = Class;
        return Soft;
    }
    if (Kind == "SoftClass") {
        auto* SoftClass = new FSoftClassProperty(Owner, Name);
        SoftClass->PropertyClass = UClass::StaticClass();
        SoftClass->MetaClass = Class;
        return SoftClass;
    }
    if (Kind == "WeakObject") {
        auto* Weak = new FWeakObjectProperty(Owner, Name);
        Weak->PropertyClass = Class;
        return Weak;
    }
    if (Kind == "LazyObject") {
        auto* Lazy = new FLazyObjectProperty(Owner, Name);
        Lazy->PropertyClass = Class;
        return Lazy;
    }
    if (Kind == "Interface") {
        auto* Interface = new FInterfaceProperty(Owner, Name);
        Interface->InterfaceClass = Class;
        return Interface;
    }
    return nullptr;
}

UFunction* CreateNativeFunction(UClass* Class, const FNativeFunction& Native) {
    UFunction* Function = ConstructTypeObject<UFunction>(BuildNativeClass(FName("Function")), MakeName(Native.Name));
    RenameObject(Function, Function->GetFName(), Class);
    Function->FunctionFlags = EFunctionFlags(Native.Flags | (Native.Func ? uint32(FUNC_Native) : 0u));
    Function->Func = Native.Func;
    for (const FNativeParam& Param : Native.Params) {
        std::string_view Type(Param.Type);
        FProperty* Property = CreatePropertyFromTypeString(MakeName(Param.Name), Type, Function);
        if (Property == nullptr || !Type.empty()) {
            std::fprintf(stderr, "ue5parse: parameter %s %s of %s.%s has a type the runtime does not have\n", Param.Type, Param.Name,
                         Class->GetName().ToUtf8().c_str(), Native.Name);
            UE5PARSE_CHECK(Property != nullptr && Type.empty());
        }
        Property->PropertyFlags = EPropertyFlags(Param.Flags);
        Function->AddCppProperty(Property);
    }
    Function->Link();
    Class->AddFunctionToFunctionMap(Function, Function->GetFName());
    return Function;
}

}

void RegisterScriptObject(FName Name, FName PackageName, bool bClass) {
    FNativeRegistry& Registry = GetRegistry();
    Registry.ScriptObjectPackages.try_emplace(Name, PackageName);
    if (bClass)
        Registry.ScriptClassNames.insert(Name);
}

bool IsDynamicNativeClass(const UStruct* Struct) {
    return GetRegistry().DynamicClasses.contains(Struct);
}

UClass* FindNativeClass(FName Name) {
    std::lock_guard Lock(GetLoaderMutex());
    return BuildNativeClass(Name);
}

UClass* GetNativeClass(const char* Name) {
    UClass* Class = FindNativeClass(FName(Name));
    UE5PARSE_CHECK(Class != nullptr);
    return Class;
}

UClass* GetNativeClass(std::atomic<UClass*>& Cache, const char* Name) {
    std::lock_guard Lock(GetLoaderMutex());
    if (UClass* Found = Cache.load(std::memory_order_relaxed))
        return Found;
    UClass* Class = GetNativeClass(Name);
    Cache.store(Class, std::memory_order_release);
    GetRegistry().ClassCaches.Add(&Cache);
    return Class;
}

UScriptStruct* FindNativeStruct(std::atomic<UScriptStruct*>& Cache, const char* Name) {
    std::lock_guard Lock(GetLoaderMutex());
    if (UScriptStruct* Found = Cache.load(std::memory_order_relaxed))
        return Found;
    UScriptStruct* Struct = FindNativeStruct(FName(Name));
    if (Struct == nullptr)
        return nullptr;
    Cache.store(Struct, std::memory_order_release);
    GetRegistry().StructCaches.Add(&Cache);
    return Struct;
}

UScriptStruct* FindNativeStruct(FName Name) {
    std::lock_guard Lock(GetLoaderMutex());
    FNativeBuildScope Scope;
    FNativeRegistry& Registry = GetRegistry();
    if (auto Found = Registry.Structs.find(Name); Found != Registry.Structs.end())
        return Found->second;
    if (Registry.ScriptClassNames.contains(Name))
        return nullptr;
    auto InfoIt = Registry.StructInfos.find(Name);
    const FNativeStructInfo* Info = InfoIt != Registry.StructInfos.end() ? InfoIt->second : nullptr;
    const StructSchema* Schema = FindSchema(Name);
    if (Info == nullptr && Schema == nullptr)
        return nullptr;

    UScriptStruct* Struct = ConstructTypeObject<UScriptStruct>(BuildNativeClass(FName("ScriptStruct")), MakeName(Name.getText()));
    Registry.Structs[Name] = Struct;
    UScriptStruct* Super = nullptr;
    if (Schema != nullptr && !Schema->superName.isNone())
        Super = FindNativeStruct(Schema->superName);
    else if (Info != nullptr && Info->Super != nullptr)
        Super = FindNativeStruct(FName(Info->Super));
    Struct->SetSuperStruct(Super);
    Struct->StructFlags = STRUCT_Native;
    Struct->CppStructOps = Info ? Info->Ops : nullptr;
    TArray<FProperty*> Unbound;
    AddMappedProperties(Struct, Schema, Info ? Info->Members : std::span<const FNativeMember>(), Unbound);
    if (Info != nullptr) {
        if (Unbound.Num() > 0 && Info->Ops->Serialize == nullptr) {
            FString Names = Struct->GetName() + FString(":");
            for (const FProperty* Property : Unbound)
                Names += FString(" ") + Property->GetName();
            ReportLoadProblem("native.member_missing", Names);
        }
        int32 Start = std::max(Info->Ops->Size, Super ? Super->GetPropertiesSize() : 0);
        if (Unbound.Num() > 0)
            Start = std::max(Start, GetReservedStructSize(Name));
        LinkNativeStruct(Struct, Start);
    } else {
        Struct->Link();
    }
    Registry.PendingOuters.Add({Struct, GetPackageName(Name)});
    ProcessPendingOuters();
    return Struct;
}

//! An unknown struct reads its tagged properties into the unknown-property store; one byte keeps the array elements apart.
UScriptStruct* GetUnknownStruct(FName Name) {
    std::lock_guard Lock(GetLoaderMutex());
    FNativeRegistry& Registry = GetRegistry();
    if (auto Found = Registry.UnknownStructs.find(Name); Found != Registry.UnknownStructs.end())
        return Found->second;
    UScriptStruct* Struct = ConstructTypeObject<UScriptStruct>(BuildNativeClass(FName("ScriptStruct")), MakeName(Name.getText()));
    Struct->SetFlags(RF_Transient);
    Struct->Link();
    Struct->PropertiesSize = 1;
    Registry.UnknownStructs[Name] = Struct;
    return Struct;
}

UEnum* FindNativeEnum(FName Name) {
    std::lock_guard Lock(GetLoaderMutex());
    FNativeRegistry& Registry = GetRegistry();
    if (auto Found = Registry.Enums.find(Name); Found != Registry.Enums.end())
        return Found->second;
    const EnumSchema* Schema = Registry.Provider ? Registry.Provider->getMappings().findEnum(Name) : nullptr;
    const auto Info = Registry.EnumInfos.find(Name);
    const FNativeEnumInfo* NativeInfo = Info == Registry.EnumInfos.end() ? nullptr : Info->second;
    if (Schema == nullptr && NativeInfo == nullptr)
        return nullptr;
    UEnum* Enum = ConstructTypeObject<UEnum>(BuildNativeClass(FName("Enum")), MakeName(Name.getText()));
    Registry.Enums[Name] = Enum;
    if (Schema != nullptr)
        for (std::size_t i = 0; i < Schema->names.size(); i++)
            Enum->Names.Add({Schema->names[i], static_cast<int64>(Schema->values[i])});
    else
        for (const FNativeEnumName& Entry : NativeInfo->Names)
            Enum->Names.Add({FName(Entry.Name), Entry.Value});
    Registry.PendingOuters.Add({Enum, GetPackageName(Name)});
    ProcessPendingOuters();
    return Enum;
}

UEnum* FindNativeEnum(std::atomic<UEnum*>& Cache, const char* Name) {
    std::lock_guard Lock(GetLoaderMutex());
    if (UEnum* Found = Cache.load(std::memory_order_relaxed))
        return Found;
    UEnum* Enum = FindNativeEnum(FName(Name));
    if (Enum == nullptr)
        return nullptr;
    Cache.store(Enum, std::memory_order_release);
    GetRegistry().EnumCaches.Add(&Cache);
    return Enum;
}

UFunction* FindNativeDelegateFunction(FName Name) {
    std::lock_guard Lock(GetLoaderMutex());
    FNativeRegistry& Registry = GetRegistry();
    if (auto Found = Registry.DelegateFunctions.find(Name); Found != Registry.DelegateFunctions.end())
        return Found->second;
    auto Found = Registry.DelegateInfos.find(Name);
    if (Found == Registry.DelegateInfos.end())
        return nullptr;
    const FNativeDelegateFunctionInfo& Info = *Found->second;
    UPackage* Package = CreatePackage(FString(Info.Package));
    UDelegateFunction* Function = NewObject<UDelegateFunction>(Package, UDelegateFunction::StaticClass(), Name, RF_Public | RF_MarkAsNative);
    Function->FunctionFlags = EFunctionFlags(Info.Flags | FUNC_Public | FUNC_Delegate);
    for (const FNativeParam& Param : Info.Params) {
        std::string_view Type(Param.Type);
        FProperty* Property = CreatePropertyFromTypeString(MakeName(Param.Name), Type, Function);
        if (Property == nullptr || !Type.empty()) {
            std::fprintf(stderr, "ue5parse: parameter %s %s of delegate %s has a type the runtime does not have\n", Param.Type, Param.Name, Info.Name);
            UE5PARSE_CHECK(Property != nullptr && Type.empty());
        }
        Property->PropertyFlags = EPropertyFlags(Param.Flags);
        Function->AddCppProperty(Property);
    }
    Function->Link();
    Registry.DelegateFunctions[Name] = Function;
    return Function;
}

FProperty* CreatePropertyFromMappings(FName Name, const PropertyType& Type, int32 ArrayDim, FFieldVariant Owner) {
    FProperty* Property = nullptr;
    auto Inner = [&](const PropertyType* InnerType, FFieldVariant InnerOwner) -> FProperty* {
        return InnerType ? CreatePropertyFromMappings(Name, *InnerType, 1, InnerOwner) : nullptr;
    };
    switch (Type.type) {
    case EPropertyType::ByteProperty: {
        auto* Byte = new FByteProperty(Owner, Name);
        if (!Type.enumName.isNone())
            Byte->Enum = FindNativeEnum(Type.enumName);
        Property = Byte;
        break;
    }
    case EPropertyType::BoolProperty: {
        auto* Bool = new FBoolProperty(Owner, Name);
        Bool->SetBoolSize(1, true);
        Property = Bool;
        break;
    }
    case EPropertyType::IntProperty:
        Property = new FIntProperty(Owner, Name);
        break;
    case EPropertyType::Int8Property:
        Property = new FInt8Property(Owner, Name);
        break;
    case EPropertyType::Int16Property:
        Property = new FInt16Property(Owner, Name);
        break;
    case EPropertyType::Int64Property:
        Property = new FInt64Property(Owner, Name);
        break;
    case EPropertyType::UInt16Property:
        Property = new FUInt16Property(Owner, Name);
        break;
    case EPropertyType::UInt32Property:
        Property = new FUInt32Property(Owner, Name);
        break;
    case EPropertyType::UInt64Property:
        Property = new FUInt64Property(Owner, Name);
        break;
    case EPropertyType::FloatProperty:
        Property = new FFloatProperty(Owner, Name);
        break;
    case EPropertyType::DoubleProperty:
        Property = new FDoubleProperty(Owner, Name);
        break;
    case EPropertyType::NameProperty:
        Property = new FNameProperty(Owner, Name);
        break;
    case EPropertyType::StrProperty:
        Property = new FStrProperty(Owner, Name);
        break;
    case EPropertyType::AnsiStrProperty:
        Property = new FAnsiStrProperty(Owner, Name);
        break;
    case EPropertyType::Utf8StrProperty:
        Property = new FUtf8StrProperty(Owner, Name);
        break;
    case EPropertyType::TextProperty:
        Property = new FTextProperty(Owner, Name);
        break;
    case EPropertyType::ObjectProperty: {
        auto* Object = new FObjectProperty(Owner, Name);
        Object->PropertyClass = UObject::StaticClass();
        Property = Object;
        break;
    }
    case EPropertyType::ClassProperty: {
        auto* Class = new FClassProperty(Owner, Name);
        Class->PropertyClass = UClass::StaticClass();
        Class->MetaClass = UObject::StaticClass();
        Property = Class;
        break;
    }
    case EPropertyType::WeakObjectProperty: {
        auto* Weak = new FWeakObjectProperty(Owner, Name);
        Weak->PropertyClass = UObject::StaticClass();
        Property = Weak;
        break;
    }
    case EPropertyType::LazyObjectProperty: {
        auto* Lazy = new FLazyObjectProperty(Owner, Name);
        Lazy->PropertyClass = UObject::StaticClass();
        Property = Lazy;
        break;
    }
    case EPropertyType::SoftObjectProperty:
    case EPropertyType::AssetObjectProperty: {
        auto* Soft = new FSoftObjectProperty(Owner, Name);
        Soft->PropertyClass = UObject::StaticClass();
        Property = Soft;
        break;
    }
    case EPropertyType::SoftClassProperty: {
        auto* SoftClass = new FSoftClassProperty(Owner, Name);
        SoftClass->PropertyClass = UClass::StaticClass();
        SoftClass->MetaClass = UObject::StaticClass();
        Property = SoftClass;
        break;
    }
    case EPropertyType::InterfaceProperty:
        Property = new FInterfaceProperty(Owner, Name);
        break;
    case EPropertyType::DelegateProperty:
        Property = new FDelegateProperty(Owner, Name);
        break;
    case EPropertyType::MulticastDelegateProperty:
    case EPropertyType::MulticastInlineDelegateProperty:
        Property = new FMulticastInlineDelegateProperty(Owner, Name);
        break;
    case EPropertyType::FieldPathProperty:
        Property = new FFieldPathProperty(Owner, Name);
        break;
    case EPropertyType::StructProperty: {
        UScriptStruct* Struct = FindNativeStruct(Type.structName);
        if (Struct == nullptr)
            return nullptr;
        auto* StructProperty = new FStructProperty(Owner, Name);
        StructProperty->Struct = Struct;
        Property = StructProperty;
        break;
    }
    case EPropertyType::ArrayProperty: {
        auto* Array = new FArrayProperty(Owner, Name);
        Array->Inner = Inner(Type.inner, Array);
        if (Array->Inner == nullptr) {
            delete Array;
            return nullptr;
        }
        Property = Array;
        break;
    }
    case EPropertyType::SetProperty: {
        auto* Set = new FSetProperty(Owner, Name);
        Set->ElementProp = Inner(Type.inner, Set);
        if (Set->ElementProp == nullptr) {
            delete Set;
            return nullptr;
        }
        Property = Set;
        break;
    }
    case EPropertyType::OptionalProperty: {
        auto* Optional = new FOptionalProperty(Owner, Name);
        Optional->ValueProperty = Inner(Type.inner, Optional);
        if (Optional->ValueProperty == nullptr) {
            delete Optional;
            return nullptr;
        }
        Property = Optional;
        break;
    }
    case EPropertyType::MapProperty: {
        auto* Map = new FMapProperty(Owner, Name);
        Map->KeyProp = Inner(Type.inner, Map);
        Map->ValueProp = Inner(Type.value, Map);
        if (Map->KeyProp == nullptr || Map->ValueProp == nullptr) {
            delete Map;
            return nullptr;
        }
        Property = Map;
        break;
    }
    case EPropertyType::EnumProperty: {
        auto* Enum = new FEnumProperty(Owner, Name);
        Enum->Enum = FindNativeEnum(Type.enumName);
        FProperty* Underlying = Type.inner ? Inner(Type.inner, Enum) : new FByteProperty(Enum, Name);
        Enum->UnderlyingProp = CastField<FNumericProperty>(Underlying);
        if (Enum->UnderlyingProp == nullptr) {
            delete Underlying;
            delete Enum;
            return nullptr;
        }
        Property = Enum;
        break;
    }
    default:
        return nullptr;
    }
    Property->ArrayDim = std::max<int32>(ArrayDim, 1);
    return Property;
}

void RegisterNativeClasses(std::span<const FNativeClassInfo> Classes) {
    for (const FNativeClassInfo& Info : Classes) {
        auto [It, bInserted] = GetRegistry().ClassInfos.try_emplace(FName(Info.Name), &Info);
        if (!bInserted) {
            std::fprintf(stderr, "ue5parse: native class %s is registered by %s and %s\n", Info.Name, It->second->Package, Info.Package);
            UE5PARSE_CHECK(bInserted);
        }
    }
}

void RegisterNativeStructs(std::span<const FNativeStructInfo> Structs) {
    for (const FNativeStructInfo& Info : Structs) {
        auto [It, bInserted] = GetRegistry().StructInfos.try_emplace(FName(Info.Name), &Info);
        if (!bInserted) {
            std::fprintf(stderr, "ue5parse: native struct %s is registered by %s and %s\n", Info.Name, It->second->Package, Info.Package);
            UE5PARSE_CHECK(bInserted);
        }
    }
}

void RegisterNativeEnums(std::span<const FNativeEnumInfo> Enums) {
    for (const FNativeEnumInfo& Info : Enums) {
        auto [It, bInserted] = GetRegistry().EnumInfos.try_emplace(FName(Info.Name), &Info);
        if (!bInserted) {
            std::fprintf(stderr, "ue5parse: native enum %s is registered by %s and %s\n", Info.Name, It->second->Package, Info.Package);
            UE5PARSE_CHECK(bInserted);
        }
    }
}

void RegisterNativeFunctions(std::span<const FNativeFunctionTable> Tables) {
    for (const FNativeFunctionTable& Table : Tables)
        GetRegistry().FunctionTables[FName(Table.ClassName)].Add(Table.Functions);
}

void RegisterNativeDelegateFunctions(std::span<const FNativeDelegateFunctionInfo> Delegates) {
    for (const FNativeDelegateFunctionInfo& Info : Delegates)
        GetRegistry().DelegateInfos.try_emplace(FName(Info.Name), &Info);
}

void RegisterCoreUObject();

namespace {

void ShutdownRuntime() {
    FLinkerLoad::ResetAll();
    FNativeRegistry& Registry = GetRegistry();
    for (std::atomic<UClass*>* Cache : Registry.ClassCaches)
        Cache->store(nullptr, std::memory_order_relaxed);
    for (std::atomic<UScriptStruct*>* Cache : Registry.StructCaches)
        Cache->store(nullptr, std::memory_order_relaxed);
    for (std::atomic<UEnum*>* Cache : Registry.EnumCaches)
        Cache->store(nullptr, std::memory_order_relaxed);
    Registry.ClassCaches.Empty();
    Registry.StructCaches.Empty();
    Registry.EnumCaches.Empty();
    Registry.Classes.clear();
    Registry.DynamicClasses.clear();
    Registry.Structs.clear();
    Registry.UnknownStructs.clear();
    Registry.Enums.clear();
    Registry.ScriptClassNames.clear();
    Registry.ScriptObjectPackages.clear();
    Registry.Provider = nullptr;
    Registry.Runtime = nullptr;
}

}

FRuntime::FRuntime(const FileProvider& Provider) {
    static std::once_flag CoreUObject;
    std::call_once(CoreUObject, RegisterCoreUObject);
    std::lock_guard Lock(GetLoaderMutex());
    FNativeRegistry& Registry = GetRegistry();
    if (Registry.Runtime != nullptr)
        ShutdownRuntime();
    Registry.Runtime = this;
    Registry.Provider = &Provider;
    const ScriptObjects& Script = Provider.getScriptObjects();
    for (std::size_t i = 0; i < Script.getCount(); i++) {
        const FScriptObjectEntry& Entry = Script.getEntry(i);
        const FScriptObjectEntry* Outer = Script.getOuter(Entry);
        if (Outer != nullptr && Script.getOuter(*Outer) == nullptr)
            Registry.ScriptObjectPackages[Script.getName(Entry)] = Script.getName(*Outer);
        if (Entry.cdoClassIndex.isNull())
            continue;
        const FScriptObjectEntry* ClassEntry = Script.find(Entry.cdoClassIndex);
        if (ClassEntry == nullptr)
            continue;
        Registry.ScriptClassNames.insert(Script.getName(*ClassEntry));
    }
    //! Native classes resolve by name alone, so a class in another package still loads; BuildNativeClass puts it in the game's package.
    for (const auto& [Name, Info] : Registry.ClassInfos) {
        auto Found = Registry.ScriptObjectPackages.find(Name);
        if (!Registry.ScriptClassNames.contains(Name) || Found == Registry.ScriptObjectPackages.end() || Found->second == FName(Info->Package))
            continue;
        std::fprintf(stderr, "ue5parse: warning: native class %s is registered in %s, the game has it in %s\n", Info->Name, Info->Package,
                     Found->second.toString().c_str());
    }
    Registry.bBootstrapping = true;
    for (const char* Name : IntrinsicClassNames)
        BuildNativeClass(FName(Name));
    Registry.bBootstrapping = false;
    ProcessPendingOuters();
}

FRuntime::~FRuntime() {
    std::lock_guard Lock(GetLoaderMutex());
    if (GetRegistry().Runtime == this)
        ShutdownRuntime();
}

const FileProvider& GetRuntimeProvider() {
    UE5PARSE_CHECK(GetRegistry().Provider != nullptr);
    return *GetRegistry().Provider;
}

}
