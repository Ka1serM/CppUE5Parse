#include <cstring>

#include "CppUE5Parse/Package/Package.h"
#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/CoreUObject/CoreUObjectPrivate.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Script.h"

namespace ue5parse::runtime {

class FScriptLinker {
public:
    FScriptLinker(UStruct& InStruct, FLinkerLoad& InLinker)
        : Struct(InStruct), Linker(InLinker), Reader(InLinker,
                                                     std::span<const std::byte>(reinterpret_cast<const std::byte*>(InStruct.SerializedScript.GetData()),
                                                                                static_cast<std::size_t>(InStruct.SerializedScript.Num())),
                                                     0, -1, nullptr) {}

    bool Link() {
        TArray<uint8>& Script = Struct.Script;
        Script.Reset();
        Script.Reserve(Struct.BytecodeBufferSize);
        while (Reader.GetRemaining() > 0 && !Reader.IsError() && !bFailed)
            SerializeExpr(0);
        if (Reader.IsError() || bFailed)
            return false;
        if (Script.Num() != Struct.BytecodeBufferSize) {
            ReportLoadProblem("script.size", Struct.GetPathName());
            return false;
        }
        return true;
    }

private:
    template <class T>
    T Xfer() {
        T Value = Reader.Read<T>();
        Append(&Value, sizeof(T));
        return Value;
    }
    void Append(const void* Data, std::size_t Size) {
        TArray<uint8>& Script = Struct.Script;
        int32 At = Script.AddUninitialized(static_cast<int32>(Size));
        std::memcpy(Script.GetData() + At, Data, Size);
    }
    void AppendPointer(const void* Pointer) {
        ScriptPointerType Value = ToScriptPointer(Pointer);
        Append(&Value, sizeof(Value));
    }
    //! UE 4 numbers the cast tokens from 0x46 and UE 5.0 has array, set, map and vector casts that UE 5.1 removes.
    void XferCastToken() {
        const uint8 Token = Reader.Read<uint8>();
        const EGame Game = Reader.GetGame();
        uint8 Cast = Token;
        if (Game < EGame::GAME_UE5_0)
            Cast = Token == 0x46 ? CST_ObjectToInterface : Token == 0x47 ? CST_ObjectToBool : Token == 0x49 ? CST_InterfaceToBool : CST_Max;
        else if (Game < EGame::GAME_UE5_1)
            Cast = Token <= CST_DoubleToFloat ? Token : Token == 0x06 ? CST_FloatToDouble : CST_Max;
        if (Cast == CST_Max) {
            ReportLoadProblem("script.cast", Struct.GetPathName());
            bFailed = true;
        }
        Append(&Cast, sizeof(Cast));
    }
    void XferConstantComponent() {
        if (HasFloatScriptConstants(Reader.GetGame()))
            Xfer<float>();
        else
            Xfer<double>();
    }
    void XferName() {
        FName Name;
        Reader << Name;
        int32 Index = Struct.ScriptNames.Find(Name);
        if (Index == INDEX_NONE)
            Index = Struct.ScriptNames.Add(Name);
        uint8 Slot[ScriptNameSize] = {};
        uint32 Stored = static_cast<uint32>(Index);
        std::memcpy(Slot, &Stored, sizeof(Stored));
        Append(Slot, static_cast<std::size_t>(GetScriptNameSize(Reader.GetGame())));
    }
    UObject* XferObject() {
        FPackageIndex Index = Reader.ReadPackageIndex();
        UObject* Object = Linker.IndexToObject(Index);
        if (Object == nullptr && !Index.IsNull())
            ReportLoadProblem("script.object_missing", Struct.GetPathName() + FString(": ") + FString(Linker.GetPackage().resolve(Index.Index).getPathName()));
        AppendPointer(Object);
        return Object;
    }
    //! UE 5.8 adds the localized text with notes before the invariant text.
    EBlueprintTextLiteralType XferTextLiteralType() {
        if (!HasTextLiteralType(Reader.GetGame()))
            return EBlueprintTextLiteralType::LocalizedText;
        constexpr EBlueprintTextLiteralType LegacyTypes[] = {EBlueprintTextLiteralType::Empty, EBlueprintTextLiteralType::LocalizedText,
                                                             EBlueprintTextLiteralType::InvariantText, EBlueprintTextLiteralType::LiteralString,
                                                             EBlueprintTextLiteralType::StringTableEntry};
        const uint8 Stored = Reader.Read<uint8>();
        EBlueprintTextLiteralType Type;
        if (Reader.GetGame() >= EGame::GAME_UE5_8)
            Type = Stored <= uint8(EBlueprintTextLiteralType::StringTableEntry) ? EBlueprintTextLiteralType(Stored) : EBlueprintTextLiteralType::Empty;
        else
            Type = Stored < std::size(LegacyTypes) ? LegacyTypes[Stored] : EBlueprintTextLiteralType::Empty;
        Append(&Type, 1);
        return Type;
    }
    //! Before UE 4.25 the script refers to a property as an object import or export of the property; Assault Fire Future already saves the path.
    void XferProperty() {
        if (Reader.GetGame() != EGame::GAME_AssaultFireFuture
            && !Reader.CustomVerAtLeast(FCoreObjectVersion::GUID, FCoreObjectVersion::FProperties, EGame::GAME_UE4_25)) {
            FPackageIndex Index = Reader.ReadPackageIndex();
            FField* Field = Linker.LegacyPropertyToFieldPath(Index).Get();
            if (Field == nullptr && !Index.IsNull())
                ReportLoadProblem("script.property_missing",
                                  Struct.GetPathName() + FString(": ") + FString(Linker.GetPackage().resolve(Index.Index).getPathName()));
            AppendPointer(Field);
            return;
        }
        TArray<FName> Path;
        int32 Count = Reader.ReadCount(8);
        for (int32 i = 0; i < Count && !Reader.IsError(); i++) {
            FName Name;
            Reader << Name;
            Path.Add(Name);
        }
        FPackageIndex OwnerIndex = Reader.ReadPackageIndex();
        FField* Field = nullptr;
        if (Path.Num() > 0 && !(Path.Num() == 1 && Path[0].isNone())) {
            UStruct* Owner = Cast<UStruct>(Linker.IndexToObject(OwnerIndex));
            if (Owner != nullptr) {
                Field = Owner->FindPropertyByName(Path.Last());
                for (int32 i = Path.Num() - 2; Field != nullptr && i >= 0; i--) {
                    FField* Inner = nullptr;
                    if (auto* Array = CastField<FArrayProperty>(Field))
                        Inner = Array->Inner;
                    else if (auto* Set = CastField<FSetProperty>(Field))
                        Inner = Set->ElementProp;
                    else if (auto* Map = CastField<FMapProperty>(Field))
                        Inner = Map->KeyProp->GetFName() == Path[i] ? Map->KeyProp : Map->ValueProp;
                    else if (auto* Enum = CastField<FEnumProperty>(Field))
                        Inner = Enum->UnderlyingProp;
                    Field = Inner;
                }
            }
            if (Field == nullptr) {
                ReportLoadProblem("script.property_missing", Struct.GetPathName() + FString(": ")
                                                                 + FString(Linker.GetPackage().resolve(OwnerIndex.Index).getPathName()) + FString(":")
                                                                 + NameToString(Path.Last()));
            }
        }
        AppendPointer(Field);
    }
    void XferString(bool bWide) {
        if (bWide) {
            uint16 Char;
            do
                Char = Xfer<uint16>();
            while (Char != 0 && !Reader.IsError());
        } else {
            uint8 Char;
            do
                Char = Xfer<uint8>();
            while (Char != 0 && !Reader.IsError());
        }
    }
    void XferList(EExprToken EndToken, int32 Depth) {
        while (!Reader.IsError() && !bFailed && SerializeExpr(Depth + 1) != EndToken) {
        }
    }

    EExprToken SerializeExpr(int32 Depth);

    UStruct& Struct;
    FLinkerLoad& Linker;
    FExportArchive Reader;
    bool bFailed = false;
};

EExprToken FScriptLinker::SerializeExpr(int32 Depth) {
    if (Depth > 512) {
        bFailed = true;
        return EX_Max;
    }
    EExprToken Expr = static_cast<EExprToken>(Xfer<uint8>());
    switch (Expr) {
    case EX_Cast:
        XferCastToken();
        SerializeExpr(Depth + 1);
        break;
    case EX_ObjToInterfaceCast:
    case EX_CrossInterfaceCast:
    case EX_InterfaceToObjCast:
        XferObject();
        SerializeExpr(Depth + 1);
        break;
    case EX_Let:
        if (!HasLegacyLetAndContext(Reader.GetGame()))
            XferProperty();
        SerializeExpr(Depth + 1);
        SerializeExpr(Depth + 1);
        break;
    case EX_LetObj:
    case EX_LetWeakObjPtr:
    case EX_LetBool:
    case EX_LetDelegate:
    case EX_LetMulticastDelegate:
        SerializeExpr(Depth + 1);
        SerializeExpr(Depth + 1);
        break;
    case EX_LetValueOnPersistentFrame:
        XferProperty();
        SerializeExpr(Depth + 1);
        break;
    case EX_StructMemberContext:
        XferProperty();
        SerializeExpr(Depth + 1);
        break;
    case EX_Jump:
    case EX_PushExecutionFlow:
    case EX_SkipOffsetConst:
        Xfer<CodeSkipSizeType>();
        break;
    case EX_ComputedJump:
    case EX_InterfaceContext:
    case EX_Return:
    case EX_ClearMulticastDelegate:
    case EX_SoftObjectConst:
    case EX_FieldPathConst:
    case EX_PopExecutionFlowIfNot:
    case EX_AutoRtfmAbortIfNot:
        SerializeExpr(Depth + 1);
        break;
    case EX_LocalVariable:
    case EX_InstanceVariable:
    case EX_DefaultVariable:
    case EX_LocalOutVariable:
    case EX_ClassSparseDataVariable:
    case EX_PropertyConst:
        XferProperty();
        break;
    case EX_NothingInt32:
    case EX_IntConst:
        Xfer<int32>();
        break;
    case EX_Nothing:
    case EX_EndOfScript:
    case EX_EndFunctionParms:
    case EX_EndStructConst:
    case EX_EndArray:
    case EX_EndArrayConst:
    case EX_EndSet:
    case EX_EndMap:
    case EX_EndSetConst:
    case EX_EndMapConst:
    case EX_IntZero:
    case EX_IntOne:
    case EX_True:
    case EX_False:
    case EX_NoObject:
    case EX_NoInterface:
    case EX_Self:
    case EX_EndParmValue:
    case EX_PopExecutionFlow:
    case EX_DeprecatedOp4A:
    case EX_WireTracepoint:
    case EX_Tracepoint:
        break;
    case EX_Breakpoint:
        Struct.Script[Struct.Script.Num() - 1] = EX_Tracepoint;
        break;
    case EX_InstrumentationEvent:
        Xfer<uint8>();
        break;
    case EX_CallMath:
    case EX_LocalFinalFunction:
    case EX_FinalFunction:
    case EX_CallMulticastDelegate:
        XferObject();
        XferList(EX_EndFunctionParms, Depth);
        break;
    case EX_LocalVirtualFunction:
    case EX_VirtualFunction:
        XferName();
        XferList(EX_EndFunctionParms, Depth);
        break;
    case EX_ClassContext:
    case EX_Context:
    case EX_Context_FailSilent:
        SerializeExpr(Depth + 1);
        Xfer<CodeSkipSizeType>();
        XferProperty();
        if (HasLegacyLetAndContext(Reader.GetGame()))
            Xfer<uint8>();
        SerializeExpr(Depth + 1);
        break;
    case EX_AddMulticastDelegate:
    case EX_RemoveMulticastDelegate:
    case EX_ArrayGetByRef:
        SerializeExpr(Depth + 1);
        SerializeExpr(Depth + 1);
        break;
    case EX_Int64Const:
        Xfer<int64>();
        break;
    case EX_UInt64Const:
        Xfer<uint64>();
        break;
    case EX_FloatConst:
        Xfer<float>();
        break;
    case EX_DoubleConst:
        Xfer<double>();
        break;
    case EX_StringConst:
        XferString(false);
        break;
    case EX_UnicodeStringConst:
        XferString(true);
        break;
    case EX_TextConst: {
        const EBlueprintTextLiteralType Type = XferTextLiteralType();
        switch (Type) {
        case EBlueprintTextLiteralType::Empty:
            break;
        case EBlueprintTextLiteralType::LocalizedText:
            SerializeExpr(Depth + 1);
            SerializeExpr(Depth + 1);
            SerializeExpr(Depth + 1);
            break;
        case EBlueprintTextLiteralType::LocalizedTextWithNotes:
            SerializeExpr(Depth + 1);
            SerializeExpr(Depth + 1);
            SerializeExpr(Depth + 1);
            SerializeExpr(Depth + 1);
            break;
        case EBlueprintTextLiteralType::InvariantText:
        case EBlueprintTextLiteralType::LiteralString:
            SerializeExpr(Depth + 1);
            break;
        case EBlueprintTextLiteralType::StringTableEntry:
            XferObject();
            SerializeExpr(Depth + 1);
            SerializeExpr(Depth + 1);
            break;
        }
        break;
    }
    case EX_ObjectConst:
        XferObject();
        break;
    case EX_NameConst:
        XferName();
        break;
    case EX_RotationConst:
    case EX_VectorConst:
        for (int i = 0; i < 3; i++)
            XferConstantComponent();
        break;
    case EX_Vector3fConst:
        Xfer<float>();
        Xfer<float>();
        Xfer<float>();
        break;
    case EX_TransformConst:
        for (int i = 0; i < 10; i++)
            XferConstantComponent();
        break;
    case EX_StructConst:
        XferObject();
        Xfer<int32>();
        XferList(EX_EndStructConst, Depth);
        break;
    case EX_SetArray:
        SerializeExpr(Depth + 1);
        XferList(EX_EndArray, Depth);
        break;
    case EX_SetSet:
        SerializeExpr(Depth + 1);
        Xfer<int32>();
        XferList(EX_EndSet, Depth);
        break;
    case EX_SetMap:
        SerializeExpr(Depth + 1);
        Xfer<int32>();
        XferList(EX_EndMap, Depth);
        break;
    case EX_ArrayConst:
        XferProperty();
        Xfer<int32>();
        XferList(EX_EndArrayConst, Depth);
        break;
    case EX_SetConst:
        XferProperty();
        Xfer<int32>();
        XferList(EX_EndSetConst, Depth);
        break;
    case EX_MapConst:
        XferProperty();
        XferProperty();
        Xfer<int32>();
        XferList(EX_EndMapConst, Depth);
        break;
    case EX_BitFieldConst:
        XferProperty();
        Xfer<uint8>();
        break;
    case EX_ByteConst:
    case EX_IntConstByte:
        Xfer<uint8>();
        break;
    case EX_MetaCast:
    case EX_DynamicCast:
        XferObject();
        SerializeExpr(Depth + 1);
        break;
    case EX_JumpIfNot:
    case EX_Skip:
        Xfer<CodeSkipSizeType>();
        SerializeExpr(Depth + 1);
        break;
    case EX_Assert:
        Xfer<uint16>();
        Xfer<uint8>();
        SerializeExpr(Depth + 1);
        break;
    case EX_InstanceDelegate:
        XferName();
        break;
    case EX_BindDelegate:
        XferName();
        SerializeExpr(Depth + 1);
        SerializeExpr(Depth + 1);
        break;
    case EX_SwitchValue: {
        uint16 NumCases = Xfer<uint16>();
        Xfer<CodeSkipSizeType>();
        SerializeExpr(Depth + 1);
        for (uint16 CaseIndex = 0; CaseIndex < NumCases && !Reader.IsError(); CaseIndex++) {
            SerializeExpr(Depth + 1);
            Xfer<CodeSkipSizeType>();
            SerializeExpr(Depth + 1);
        }
        SerializeExpr(Depth + 1);
        break;
    }
    case EX_AutoRtfmTransact:
        Xfer<int32>();
        Xfer<CodeSkipSizeType>();
        XferList(EX_AutoRtfmStopTransact, Depth);
        break;
    case EX_AutoRtfmStopTransact:
        Xfer<int32>();
        Xfer<int8>();
        break;
    default:
        //! Palworld adds token 0xA2 with a 16-bit EPalWazaID value.
        if (Expr == static_cast<EExprToken>(0xA2) && Reader.GetGame() == EGame::GAME_Palworld) {
            Xfer<uint16>();
            break;
        }
        ReportLoadProblem("script.token", Struct.GetPathName());
        bFailed = true;
        break;
    }
    return Expr;
}

bool UFunction::EnsureScriptLinked() {
    if (bScriptLinked)
        return Script.Num() > 0 || SerializedScript.Num() == 0;
    std::lock_guard Lock(GetLoaderMutex());
    if (bScriptLinked)
        return Script.Num() > 0 || SerializedScript.Num() == 0;
    bool bOk = true;
    if (SerializedScript.Num() > 0 && GetLinker() != nullptr) {
        FScriptLinker ScriptLinker(*this, *GetLinker());
        bOk = ScriptLinker.Link();
        if (!bOk)
            Script.Empty();
    }
    bScriptLinked = true;
    return bOk;
}

}
