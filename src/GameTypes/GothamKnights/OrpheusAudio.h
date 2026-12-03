#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "OrpheusAudio.generated.h"

namespace ue5parse::runtime {

//! Gotham Knights saves the sound bank id, 8 unknown bytes, the bank size and the Wwise sound bank after the properties.
UCLASS()
class UOrpheusBank : public UObject {
    GENERATED_BODY()
public:
    explicit UOrpheusBank(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError())
            return;
        int64 Size = 0;
        Ar << SoundBankId;
        Ar.SkipBytes(8);
        Ar << Size;
        if (Size < 0 || Size > Ar.GetRemaining()) {
            Ar.SetError(ErrorCode::ReadPastEnd, "UOrpheusBank.SoundBank");
            return;
        }
        SoundBank.SetNum(static_cast<int32>(Size));
        Ar.Serialize(SoundBank.GetData(), Size);
    }

    uint32 SoundBankId = 0;
    TArray<uint8> SoundBank;
};

//! Gotham Knights saves the Wwise event id after the properties.
UCLASS()
class UOrpheusEvent : public UObject {
    GENERATED_BODY()
public:
    explicit UOrpheusEvent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (!Ar.IsError())
            Ar << AudioEventId;
    }

    uint32 AudioEventId = 0;
};

}
