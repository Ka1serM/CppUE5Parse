#pragma once

#include <string>
#include <utility>
#include <vector>

#include "CppUE5Parse/GameTypes/RED/REDLocalizeText.h"
#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "REDBinaryObject.generated.h"

namespace ue5parse::runtime {

//! The binary objects of Arc System Works keep their data twice, as big endian and as little endian bulk data.
UCLASS()
class UREDBinaryObject : public UObject {
    GENERATED_BODY()
public:
    explicit UREDBinaryObject(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError())
            return;
        DataBE.Serialize(Ar);
        DataLE.Serialize(Ar);
    }

    FByteBulkData DataBE;
    FByteBulkData DataLE;
};

UCLASS()
class UREDLipSyncData : public UREDBinaryObject {
    GENERATED_BODY()
public:
    explicit UREDLipSyncData(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

UCLASS()
class UREDLibraryTextData : public UREDBinaryObject {
    GENERATED_BODY()
public:
    explicit UREDLibraryTextData(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

UCLASS()
class UREDLocalizeTextData : public UREDBinaryObject {
    GENERATED_BODY()
public:
    explicit UREDLocalizeTextData(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError() || DataLE.GetPayloadSize() == 0)
            return;
        Result<std::vector<std::byte>> Bytes = DataLE.Read();
        if (!Bytes)
            return;
        for (std::pair<std::string, std::string>& Entry : decodeREDLocalizeText(*Bytes))
            LocalizedText.FindOrAdd(FString(Entry.first)) = FString(Entry.second);
    }

    TMap<FString, FString> LocalizedText;
};

}
