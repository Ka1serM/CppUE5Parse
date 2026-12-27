#pragma once

#include "Engine/Source/Runtime/Core/Serialization/Archive.h"

namespace ue5parse::runtime {

class FArchiveProxy : public FArchive {
public:
    explicit FArchiveProxy(FArchive& InInnerArchive);

    void Serialize(void* Data, int64 Length) override;
    int64 Tell() const override { return InnerArchive.Tell(); }
    int64 TotalSize() const override { return InnerArchive.TotalSize(); }
    void Seek(int64 InPos) override;
    std::span<const std::byte> ReadView(int64 Length) override;
    int64 GetCookedPosition() const override { return InnerArchive.GetCookedPosition(); }
    int64 GetExportChunkPosition() const override { return InnerArchive.GetExportChunkPosition(); }
    FLinkerLoad* GetLinker() override { return InnerArchive.GetLinker(); }
    FUnknownProperties* GetUnknownProperties() override { return InnerArchive.GetUnknownProperties(); }
    FSerializedProperties* GetSerializedProperties() override { return InnerArchive.GetSerializedProperties(); }

    using FArchive::operator<<;
    FArchive& operator<<(FName& Value) override;
    FArchive& operator<<(UObject*& Value) override;
    FArchive& operator<<(FObjectPtr& Value) override;
    FArchive& operator<<(FSoftObjectPath& Value) override;
    FArchive& operator<<(FSoftObjectPtr& Value) override;
    FArchive& operator<<(FWeakObjectPtr& Value) override;

    void ReportErrorTo(FArchive& Ar) const;

protected:
    FArchive& InnerArchive;

private:
    template <class T>
    FArchive& SerializeInner(T& Value) {
        InnerArchive << Value;
        TakeInnerError();
        return *this;
    }
    void TakeInnerError();
};

}
