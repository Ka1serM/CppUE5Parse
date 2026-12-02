#include "Engine/Source/Runtime/RenderCore/Shader.h"

#include <algorithm>
#include <array>
#include <string_view>

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"

namespace ue5parse::runtime {

static_assert(sizeof(FShaderParameterBindings::FParameter) == 8 && sizeof(FShaderParameterBindings::FResourceParameter) == 4
              && sizeof(FShaderParameterBindings::FBindlessResourceParameter) == 6 && sizeof(FShaderParameterBindings::FParameterStructReference) == 4);
static_assert(sizeof(FShaderResourceParameterInfo) == 4 && sizeof(FShaderLooseParameterInfo) == 4 && sizeof(FShaderParameterInfo) == 4);

namespace {

//! Dead Island 2 keeps the parameter arrays of a shader in its compact array layout.
void UnfreezeDeadIsland2(FMemoryImageReader& Reader, FShaderParameterBindings& Value) {
    Reader.ReadCompactArray(Value.Parameters, true);
    //! Textures, SRVs, UAVs, samplers and their graph variants keep the 4-byte UE 4.25 resource layout.
    TArray<uint32> LegacyResources;
    for (int32 Index = 0; Index < 7; Index++)
        Reader.ReadCompactArray(LegacyResources);
    Reader.ReadCompactArray(Value.ParameterReferences);
    Value.StructureLayoutHash = Reader.Read<uint32>();
    Value.RootParameterBufferIndex = Reader.Read<uint16>();
    Reader.Align(4u);
}

void UnfreezeDeadIsland2(FMemoryImageReader& Reader, FShaderParameterMapInfo& Value) {
    Reader.ReadCompactArray(Value.LegacyUniformBuffers);
    Reader.ReadCompactArray(Value.LegacyTextureSamplers);
    Reader.ReadCompactArray(Value.LegacySRVs);
    Reader.ReadCompactArray(Value.LooseParameterBuffers, true);
}

}

void Unfreeze(FMemoryImageReader& Reader, FShaderParameterBindings& Value) {
    if (Reader.GetGame() == EGame::GAME_DeadIsland2) {
        UnfreezeDeadIsland2(Reader, Value);
        return;
    }
    Reader.ReadArray(Value.Parameters);
    if (Reader.GetGame() < EGame::GAME_UE4_26) {
        //! UE 4.25 keeps textures, SRVs, UAVs, samplers and their graph variants in seven arrays of another element type.
        for (int32 Index = 0; Index < 7; Index++)
            Reader.SkipArray();
    } else {
        Reader.ReadArray(Value.ResourceParameters);
    }
    if (Reader.GetGame() >= EGame::GAME_UE5_1)
        Reader.ReadArray(Value.BindlessResourceParameters);
    if (Reader.GetGame() >= EGame::GAME_UE4_26)
        Reader.ReadArray(Value.GraphUniformBuffers);
    Reader.ReadArray(Value.ParameterReferences);
    if (Reader.GetGame() == EGame::GAME_ArenaBreakoutInfinite)
        Reader.Skip(16);
    Value.StructureLayoutHash = Reader.Read<uint32>();
    Value.RootParameterBufferIndex = Reader.Read<uint16>();
}

void Unfreeze(FMemoryImageReader& Reader, FShaderLooseParameterBufferInfo& Value) {
    Value.BaseIndex = Reader.Read<uint16>();
    Value.Size = Reader.Read<uint16>();
    Reader.ReadArray(Value.Parameters);
}

void Unfreeze(FMemoryImageReader& Reader, FShaderParameterMapInfo& Value) {
    if (Reader.GetGame() == EGame::GAME_DeadIsland2) {
        UnfreezeDeadIsland2(Reader, Value);
        return;
    }
    if (Reader.GetGame() >= EGame::GAME_UE5_1) {
        Reader.ReadArray(Value.UniformBuffers);
        Reader.ReadArray(Value.TextureSamplers);
        if (Reader.GetGame() == EGame::GAME_DuneAwakening)
            Reader.Skip(16);
        Reader.ReadArray(Value.SRVs);
    } else {
        Reader.ReadArray(Value.LegacyUniformBuffers);
        Reader.ReadArray(Value.LegacyTextureSamplers);
        Reader.ReadArray(Value.LegacySRVs);
    }
    if (Reader.GetGame() == EGame::GAME_ArenaBreakoutInfinite || Reader.GetGame() == EGame::GAME_HonorofKingsWorld)
        Reader.Skip(16);
    Reader.ReadArray(Value.LooseParameterBuffers);
    if (Reader.GetGame() == EGame::GAME_GearsofWarEDay)
        Reader.Skip(8);
    if (Reader.GetGame() >= EGame::GAME_UE4_26)
        Value.Hash = Reader.Read<uint64>();
    if (Reader.GetGame() == EGame::GAME_ArenaBreakoutInfinite)
        Reader.Skip(8);
}

void Unfreeze(FMemoryImageReader& Reader, FShader& Value) {
    Reader.ReadStruct(Value.Bindings);
    Reader.ReadStruct(Value.ParameterMapInfo);
    if (Reader.GetGame() == EGame::GAME_DeadIsland2) {
        Reader.ReadCompactArray(Value.UniformBufferParameterStructs, true);
        Reader.ReadCompactArray(Value.UniformBufferParameters);
    } else {
        Reader.ReadArray(Value.UniformBufferParameterStructs);
        Reader.ReadArray(Value.UniformBufferParameters);
    }
    Value.Type = Reader.ReadIndexedPointer();
    Value.VFType = Reader.ReadIndexedPointer();
    Value.Target = Reader.Read<FShaderTarget>();
    Value.ResourceIndex = Reader.Read<int32>();
    //! UE 5.6 makes NumInstructions an editor-only layout field.
    if (Reader.GetGame() < EGame::GAME_UE5_6)
        Value.NumInstructions = Reader.Read<uint32>();
    if (Reader.GetGame() >= EGame::GAME_UE5_0 && Reader.GetGame() < EGame::GAME_UE5_9)
        Value.SortKey = Reader.Read<uint32>();
}

namespace {

void ReadShaderPointer(FMemoryImageReader& Reader, std::optional<FShader>& Out) {
    std::optional<FMemoryImageReader> Target = Reader.ReadPointer();
    if (!Target)
        return;
    Target->ReadStruct(Out.emplace());
}

}

void Unfreeze(FMemoryImageReader& Reader, FShaderPipeline& Value) {
    Value.TypeName = Reader.Read<FHashedName>();
    for (std::optional<FShader>& Shader : Value.Shaders)
        ReadShaderPointer(Reader, Shader);
    for (int32& PermutationId : Value.PermutationIds)
        PermutationId = Reader.Read<int32>();
}

void Unfreeze(FMemoryImageReader& Reader, FShaderMapContent& Value) {
    Reader.ReadPointer();
    Reader.ReadPointer();
    Reader.Read<uint32>();
    Reader.Read<uint32>();
    Reader.ReadArray(Value.ShaderTypes);
    Reader.ReadArray(Value.ShaderPermutations);
    Reader.ReadArray(Value.Shaders, FShader::FrozenAlignment, [](FMemoryImageReader& Element, FShader& Shader) {
        std::optional<FMemoryImageReader> Target = Element.ReadPointer();
        if (!Target) {
            Element.SetError("FShaderMapContent.Shaders");
            return;
        }
        Target->ReadStruct(Shader);
    });
    Reader.ReadArray(Value.ShaderPipelines, FShaderPipeline::FrozenAlignment, [](FMemoryImageReader& Element, FShaderPipeline& Pipeline) {
        std::optional<FMemoryImageReader> Target = Element.ReadPointer();
        if (!Target) {
            Element.SetError("FShaderMapContent.ShaderPipelines");
            return;
        }
        Target->ReadStruct(Pipeline);
    });
    if (Value.ShaderTypes.Num() != Value.Shaders.Num() || Value.ShaderPermutations.Num() != Value.Shaders.Num())
        Reader.SetError("FShaderMapContent.ShaderTypes");
    const EGame Game = Reader.GetGame();
    if (Game < EGame::GAME_UE5_2) {
        Value.ShaderPlatform = Reader.Read<uint8>();
        if (Game == EGame::GAME_HonorofKingsWorld) {
            Reader.Align(8);
            Reader.Skip(152);
        }
        return;
    }
    Value.ShaderPlatformName = Reader.ReadMemoryImageName();
    if (Game == EGame::GAME_MarvelRivals || Game == EGame::GAME_Valorant || Game == EGame::GAME_DeadByDaylight || Game == EGame::GAME_Enginefall)
        Reader.Skip(8);
}

void Unfreeze(FMemoryImageReader& Reader, FShaderTypeDependency& Value) {
    Value.ShaderTypeName = Reader.Read<FHashedName>();
    Value.PermutationId = Reader.Read<int32>();
    Value.SourceHash = Reader.Read<FSHAHash>();
}

//! Before UE 5.2 the shader map stores its EShaderPlatform, where SP_PCD3D_SM5 is 0 and UE 5.0 adds SP_PCD3D_SM6 at 49.
FName GetLegacyShaderPlatformName(EGame Game, uint8 ShaderPlatform) {
    if (ShaderPlatform == 0u)
        return FName("PCD3D_SM5");
    if (Game >= EGame::GAME_UE5_0 && ShaderPlatform == 49u)
        return FName("PCD3D_SM6");
    return FName();
}

void FShaderMapPointerTable::LoadFromArchive(FArchive& Ar) {
    FPointerTableBase::LoadFromArchive(Ar);
    int32 NumTypes = Ar.ReadCount(8);
    int32 NumVFTypes = Ar.ReadCount(8);
    SerializeRaw(Ar, ShaderTypes, NumTypes);
    SerializeRaw(Ar, VFTypes, NumVFTypes);
}

FArchive& operator<<(FArchive& Ar, FShaderMapResourceCode::FShaderEntry& Entry) {
    uint8 Frequency = 0;
    Ar << Entry.Code << Entry.UncompressedSize << Frequency;
    Entry.Frequency = static_cast<EShaderFrequency>(Frequency);
    return Ar;
}

void SkipHashedTypeDependencies(FArchive& Ar) {
    constexpr int32 HashedTypeDependencySize = static_cast<int32>(sizeof(uint64) + sizeof(uint32) + sizeof(FSHAHash));
    int32 NumDependencies = Ar.ReadCount(HashedTypeDependencySize);
    Ar.SkipBytes(static_cast<int64>(NumDependencies) * HashedTypeDependencySize);
}

void FShaderMapResourceCode::Serialize(FArchive& Ar) {
    Ar << ResourceHash;
    Ar << ShaderHashes;
    Ar << ShaderEntries;
    if (!Ar.IsError() && ShaderEntries.Num() != ShaderHashes.Num())
        Ar.SetError(ErrorCode::InvalidData, "FShaderMapResourceCode.ShaderEntries");
}

namespace {

struct FLegacyShader {
    FShader Shader;
    FName TypeName;
    FName VFTypeName;
    int32 PermutationId = 0;
    FSHAHash OutputHash;
    FSHAHash ResourceOutputHash;
    FShaderTarget ResourceTarget;
    FShaderMapResourceCode::FShaderEntry Entry;
    bool bCodeShared = false;

    bool IsResourceOfShader() const { return ResourceOutputHash == OutputHash && ResourceTarget.Packed == Shader.Target.Packed; }
};

class FShaderLayoutReader final : public FMemoryReaderView {
public:
    FShaderLayoutReader(std::span<const std::byte> InBytes, const FArchive& Source) : FMemoryReaderView(InBytes) { CopyStateFrom(Source); }

    using FArchive::operator<<;
    FArchive& operator<<(FName& Value) override {
        SkipBytes(static_cast<int64>(sizeof(uint32) * 2));
        Value = FName();
        return *this;
    }
};

constexpr int64 SerializedNameSize = static_cast<int64>(sizeof(uint32) * 2);

void SkipArray(FArchive& Ar, int32 ElementSize) {
    int32 Count = Ar.ReadCount(ElementSize);
    Ar.SkipBytes(static_cast<int64>(Count) * ElementSize);
}

bool HasPermutationIds(const FArchive& Ar) {
    return Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::ShaderPermutationId, EGame::GAME_UE4_19);
}

bool HasSharedShaderCode(const FArchive& Ar) {
    return Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::ShaderResourceCodeSharing, EGame::GAME_UE4_16);
}

FShaderTarget ReadLegacyTarget(FArchive& Ar) {
    uint32 Frequency = Ar.Read<uint32>();
    uint32 Platform = Ar.Read<uint32>();
    return FShaderTarget{(Frequency & 0xfu) | (Platform << 4)};
}

void SkipLegacyParameterMapInfo(FArchive& Ar) {
    constexpr int32 ParameterInfoSize = static_cast<int32>(sizeof(FShaderParameterInfo));
    for (int32 Index = 0; Index < 3; Index++)
        SkipArray(Ar, ParameterInfoSize);
    int32 NumLooseBuffers = Ar.ReadCount(8);
    for (int32 Index = 0; Index < NumLooseBuffers && !Ar.IsError(); Index++) {
        Ar.SkipBytes(static_cast<int64>(sizeof(uint16) * 2));
        SkipArray(Ar, ParameterInfoSize);
    }
}

void SkipLegacyBindings(FArchive& Ar) {
    SkipArray(Ar, static_cast<int32>(sizeof(FShaderParameterBindings::FParameter)));
    const int32 NumResourceArrays = Ar.GetGame() >= EGame::GAME_UE4_23 ? 7 : 6;
    for (int32 Index = 0; Index < NumResourceArrays; Index++)
        SkipArray(Ar, static_cast<int32>(sizeof(uint16) * 2));
    SkipArray(Ar, static_cast<int32>(sizeof(FShaderParameterBindings::FParameterStructReference)));
    if (Ar.GetGame() >= EGame::GAME_UE4_24)
        Ar.Read<uint32>();
    Ar.Read<uint16>();
}

FShaderUniformBufferParameter ReadLegacyUniformBufferParameter(FArchive& Ar) {
    const uint16 BaseIndex = Ar.Read<uint16>();
    bool bIsBound = false;
    Ar << bIsBound;
    return {bIsBound ? BaseIndex : FShaderUniformBufferParameter::UnboundIndex};
}

//! FMaterialShader::Serialize writes the material and parameter collection uniform buffers first of all the parameters of a material shader.
void SerializeLegacyMaterialShaderParameters(FArchive& Ar, FShader& Shader) {
    constexpr int32 UniformBufferParameterSize = static_cast<int32>(sizeof(uint16) + sizeof(uint32));
    Shader.MaterialUniformBuffer = ReadLegacyUniformBufferParameter(Ar);
    int32 NumCollections = Ar.ReadCount(UniformBufferParameterSize);
    for (int32 Index = 0; Index < NumCollections && !Ar.IsError(); Index++)
        Shader.ParameterCollectionUniformBuffers.Add(ReadLegacyUniformBufferParameter(Ar));
}

void SerializeLegacyShaderResource(FArchive& Ar, FLegacyShader& Value) {
    if (Ar.GetGame() >= EGame::GAME_UE4_8) {
        FName SpecificType;
        Ar << SpecificType;
    }
    if (HasPermutationIds(Ar))
        Ar.Read<int32>();
    Value.ResourceTarget = ReadLegacyTarget(Ar);
    const bool bSharedCodeVersion = HasSharedShaderCode(Ar);
    if (!bSharedCodeVersion)
        Ar << Value.Entry.Code;
    Ar << Value.ResourceOutputHash;
    Ar << Value.Shader.NumInstructions;
    if (Ar.GetGame() < EGame::GAME_UE4_22)
        Ar.Read<uint32>();
    else
        SkipLegacyParameterMapInfo(Ar);
    Value.Entry.UncompressedSize = Value.Entry.Code.Num();
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::COMPRESSED_SHADER_RESOURCES)
        Ar << Value.Entry.UncompressedSize;
    if (!bSharedCodeVersion)
        return;
    Ar << Value.bCodeShared;
    if (!Value.bCodeShared)
        Ar << Value.Entry.Code;
}

void SerializeLegacyShaderBase(FArchive& Ar, FLegacyShader& Value) {
    FSHAHash Hash;
    Ar << Value.OutputHash << Hash;
    if (Ar.GetGame() >= EGame::GAME_UE4_11) {
        FName PipelineName;
        Ar << PipelineName;
    }
    Ar << Value.VFTypeName << Hash << Value.TypeName;
    if (HasPermutationIds(Ar))
        Ar << Value.PermutationId;
    Ar << Hash;
    Value.Shader.Target = ReadLegacyTarget(Ar);
    Value.Entry.Frequency = Value.Shader.GetFrequency();
    const bool bStructNames = Ar.CustomVerAtLeast(FFortniteMainBranchObjectVersion::GUID,
                                                  FFortniteMainBranchObjectVersion::MaterialInstanceSerializeOptimization_ShaderFName, EGame::GAME_UE4_20);
    int32 NumUniformParameters = Ar.ReadCount(10);
    for (int32 Index = 0; Index < NumUniformParameters && !Ar.IsError(); Index++) {
        FName StructName;
        if (bStructNames) {
            Ar << StructName;
        } else {
            FString StructText;
            Ar << StructText;
            StructName = MakeName(StructText);
        }
        Value.Shader.UniformBufferParameterStructs.Add(FHashedName(StructName));
        Value.Shader.UniformBufferParameterStructNames.Add(StructName);
        Value.Shader.UniformBufferParameters.Add(ReadLegacyUniformBufferParameter(Ar));
    }
    SerializeLegacyShaderResource(Ar, Value);
    if (Ar.GetGame() >= EGame::GAME_UE4_22)
        SkipLegacyBindings(Ar);
}

int64 GetLegacyTypeNameOffset(const FArchive& Ar) {
    const int64 NumNamesBefore = Ar.GetGame() >= EGame::GAME_UE4_11 ? 2 : 1;
    return static_cast<int64>(sizeof(FSHAHash)) * 3 + NumNamesBefore * SerializedNameSize;
}

bool IsLegacyShaderBaseAt(std::span<const std::byte> Bytes, int64 BaseOffset, std::span<const std::byte> TypeNameBytes, const FArchive& Ar) {
    const int64 TypeNameOffset = BaseOffset + GetLegacyTypeNameOffset(Ar);
    if (!std::ranges::equal(Bytes.subspan(static_cast<std::size_t>(TypeNameOffset), TypeNameBytes.size()), TypeNameBytes))
        return false;
    FShaderLayoutReader Layout(Bytes.subspan(static_cast<std::size_t>(BaseOffset)), Ar);
    FLegacyShader Probe;
    SerializeLegacyShaderBase(Layout, Probe);
    return !Layout.IsError() && Layout.GetRemaining() == 0 && Probe.IsResourceOfShader();
}

//! FVertexFactoryParameterRef writes the type name, the frequency, the source hash and the end offset before the parameters of the vertex factory.
void ReadLegacyLocalVertexFetchResources(std::span<const std::byte> Parameters, std::span<const std::byte> VFTypeNameBytes, int64 CookedStart,
                                         const FArchive& Source, FShader& Shader) {
    constexpr int64 HeaderSize = SerializedNameSize + 1 + static_cast<int64>(sizeof(FSHAHash)) + static_cast<int64>(sizeof(int32));
    //! UE 4.19 writes a bool, two FShaderParameter (base index, size, buffer) and four FShaderResourceParameter.
    constexpr int64 ParametersSize = 4 + 6 * 2 + 4 * 4;
    constexpr std::array<std::string_view, 4> Names{"VertexFetch_PositionBuffer", "VertexFetch_TexCoordBuffer", "VertexFetch_PackedTangentsBuffer",
                                                    "VertexFetch_ColorComponentsBuffer"};
    const int64 Size = static_cast<int64>(Parameters.size());
    for (int64 Offset = 0; Offset + HeaderSize + ParametersSize <= Size; Offset++) {
        if (!std::ranges::equal(Parameters.subspan(static_cast<std::size_t>(Offset), VFTypeNameBytes.size()), VFTypeNameBytes))
            continue;
        if (static_cast<uint8>(Parameters[static_cast<std::size_t>(Offset + SerializedNameSize)]) != static_cast<uint8>(Shader.GetFrequency()))
            continue;
        FShaderLayoutReader Reader(Parameters.subspan(static_cast<std::size_t>(Offset + HeaderSize - 4)), Source);
        if (Reader.Read<int32>() != CookedStart + Offset + HeaderSize + ParametersSize)
            continue;
        Reader.SkipBytes(4 + 6);
        const uint16 ParametersBaseIndex = Reader.Read<uint16>();
        const uint16 ParametersNumBytes = Reader.Read<uint16>();
        const uint16 ParametersBufferIndex = Reader.Read<uint16>();
        if (ParametersNumBytes > 0u)
            Shader.LegacyParameters.Add({MakeName("VertexFetch_Parameters"), ParametersBufferIndex, ParametersBaseIndex});
        for (const std::string_view Name : Names) {
            const uint16 BaseIndex = Reader.Read<uint16>();
            if (Reader.Read<uint16>() > 0u)
                Shader.LegacyResources.Add({MakeName(Name), BaseIndex});
        }
        return;
    }
}

//! A shader class writes its unknown parameters before FShader::SerializeBase, so the base is found by its type name and its resource.
void SerializeLegacyShader(FArchive& Ar, std::span<const std::byte> TypeNameBytes, FLegacyShader& Value) {
    const int64 EndOffset = Ar.GetGame() >= EGame::GAME_UE4_20 ? Ar.Read<int64>() : Ar.Read<int32>();
    const int64 Start = Ar.Tell();
    const int64 CookedStart = Ar.GetCookedPosition();
    const int64 End = EndOffset - (Ar.GetCookedPosition() - Start);
    if (Ar.IsError() || End < Start || End > Ar.TotalSize()) {
        Ar.SetError(ErrorCode::InvalidData, "FShader.EndOffset");
        return;
    }
    std::span<const std::byte> Bytes = Ar.ReadView(End - Start);
    const int64 LastBaseOffset = static_cast<int64>(Bytes.size()) - GetLegacyTypeNameOffset(Ar) - SerializedNameSize;
    for (int64 BaseOffset = 0; BaseOffset <= LastBaseOffset && !Ar.IsError(); BaseOffset++) {
        if (!IsLegacyShaderBaseAt(Bytes, BaseOffset, TypeNameBytes, Ar))
            continue;
        Ar.Seek(Start + BaseOffset);
        SerializeLegacyShaderBase(Ar, Value);
        if (Ar.GetGame() >= EGame::GAME_UE4_19 && Ar.GetGame() < EGame::GAME_UE4_20) {
            const int64 VFTypeNameOffset = BaseOffset + static_cast<int64>(sizeof(FSHAHash)) * 2 + SerializedNameSize;
            ReadLegacyLocalVertexFetchResources(Bytes.first(static_cast<std::size_t>(BaseOffset)),
                                                Bytes.subspan(static_cast<std::size_t>(VFTypeNameOffset), SerializedNameSize), CookedStart, Ar, Value.Shader);
        }
        if (Ar.GetGame() >= EGame::GAME_UE4_11)
            return;
        FShaderLayoutReader Parameters(Bytes.first(static_cast<std::size_t>(BaseOffset)), Ar);
        SerializeLegacyMaterialShaderParameters(Parameters, Value.Shader);
        if (Parameters.IsError())
            Ar.SetError(ErrorCode::InvalidData, "FMaterialShader.ParameterCollectionUniformBuffers");
        return;
    }
    Ar.SetError(ErrorCode::InvalidData, "FShader.SerializeBase");
}

std::span<const std::byte> ReadTypeNameBytes(FArchive& Ar, FName& TypeName) {
    const int64 TypeNameOffset = Ar.Tell();
    Ar << TypeName;
    if (Ar.IsError())
        return {};
    Ar.Seek(TypeNameOffset);
    return Ar.ReadView(SerializedNameSize);
}

int32 FindOrAddType(TArray<FHashedName>& Types, FName Name) {
    const FHashedName HashedName(Name);
    for (int32 Index = 0; Index < Types.Num(); Index++)
        if (Types[Index] == HashedName)
            return Index;
    return Types.Add(HashedName);
}

class FLegacyShaderMapContentReader {
public:
    FLegacyShaderMapContentReader(FArchive& InAr, FShaderMapPointerTable& InPointerTable, FShaderMapResourceCode& InCode, bool& bInShareCode)
        : Ar(InAr), PointerTable(InPointerTable), Code(InCode), bShareCode(bInShareCode) {}

    void Read(FShaderMapContent& Content) {
        int32 NumShaders = Ar.ReadCount(12);
        for (int32 Index = 0; Index < NumShaders && !Ar.IsError(); Index++) {
            FLegacyShader Shader;
            if (!ReadShader(Shader))
                return;
            Content.ShaderTypes.Add(FHashedName(Shader.TypeName));
            Content.ShaderPermutations.Add(Shader.PermutationId);
            Content.Shaders.Add(std::move(Shader.Shader));
        }
        if (Ar.GetGame() < EGame::GAME_UE4_11)
            return;
        int32 NumPipelines = Ar.ReadCount(12);
        for (int32 Index = 0; Index < NumPipelines && !Ar.IsError(); Index++)
            ReadPipeline(Content.ShaderPipelines[Content.ShaderPipelines.AddDefaulted()]);
    }

private:
    void ReadPipeline(FShaderPipeline& Pipeline) {
        FName TypeName;
        Ar << TypeName;
        Pipeline.TypeName = FHashedName(TypeName);
        int32 NumStages = Ar.ReadCount(12);
        for (int32 Index = 0; Index < NumStages && !Ar.IsError(); Index++) {
            FLegacyShader Stage;
            if (!ReadShader(Stage))
                return;
            const EShaderFrequency Frequency = Stage.Shader.GetFrequency();
            if (Frequency >= SF_NumGraphicsFrequencies || Pipeline.Shaders[Frequency]) {
                Ar.SetError(ErrorCode::InvalidData, "FShaderPipeline.Stages");
                return;
            }
            Pipeline.PermutationIds[Frequency] = Stage.PermutationId;
            Pipeline.Shaders[Frequency] = std::move(Stage.Shader);
        }
    }

    bool ReadShader(FLegacyShader& Shader) {
        FName TypeName;
        std::span<const std::byte> TypeNameBytes = ReadTypeNameBytes(Ar, TypeName);
        SerializeLegacyShader(Ar, TypeNameBytes, Shader);
        if (Ar.IsError())
            return false;
        Shader.Shader.Type = FindOrAddType(PointerTable.ShaderTypes, Shader.TypeName);
        if (!Shader.VFTypeName.isNone())
            Shader.Shader.VFType = FindOrAddType(PointerTable.VFTypes, Shader.VFTypeName);
        AddResource(Shader);
        return !Ar.IsError();
    }

    void AddResource(FLegacyShader& Shader) {
        if (Code.ShaderEntries.IsEmpty())
            bShareCode = Shader.bCodeShared;
        if (Shader.bCodeShared != bShareCode) {
            Ar.SetError(ErrorCode::InvalidData, "FShaderResource.bCodeShared");
            return;
        }
        Shader.Shader.ResourceIndex = Code.ShaderEntries.Add(std::move(Shader.Entry));
        Code.ShaderHashes.Add(FShaderCodeHash(Shader.OutputHash));
    }

    FArchive& Ar;
    FShaderMapPointerTable& PointerTable;
    FShaderMapResourceCode& Code;
    bool& bShareCode;
};

}

void SerializeLegacyShaderMapContent(FArchive& Ar, FShaderMapContent& Content, FShaderMapPointerTable& PointerTable, FShaderMapResourceCode& Code,
                                     bool& bShareCode) {
    FLegacyShaderMapContentReader(Ar, PointerTable, Code, bShareCode).Read(Content);
}

}
