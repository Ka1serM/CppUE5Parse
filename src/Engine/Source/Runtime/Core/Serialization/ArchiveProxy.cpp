#include "Engine/Source/Runtime/Core/Serialization/ArchiveProxy.h"

namespace ue5parse::runtime {

FArchiveProxy::FArchiveProxy(FArchive& InInnerArchive) : InnerArchive(InInnerArchive) {
    CopyStateFrom(InInnerArchive);
}

void FArchiveProxy::Serialize(void* Data, int64 Length) {
    InnerArchive.Serialize(Data, Length);
    TakeInnerError();
}

void FArchiveProxy::Seek(int64 InPos) {
    InnerArchive.Seek(InPos);
    TakeInnerError();
}

std::span<const std::byte> FArchiveProxy::ReadView(int64 Length) {
    const std::span<const std::byte> View = InnerArchive.ReadView(Length);
    TakeInnerError();
    return View;
}

FArchive& FArchiveProxy::operator<<(FName& Value) {
    return SerializeInner(Value);
}

FArchive& FArchiveProxy::operator<<(UObject*& Value) {
    return SerializeInner(Value);
}

FArchive& FArchiveProxy::operator<<(FObjectPtr& Value) {
    return SerializeInner(Value);
}

FArchive& FArchiveProxy::operator<<(FSoftObjectPath& Value) {
    return SerializeInner(Value);
}

FArchive& FArchiveProxy::operator<<(FSoftObjectPtr& Value) {
    return SerializeInner(Value);
}

FArchive& FArchiveProxy::operator<<(FWeakObjectPtr& Value) {
    return SerializeInner(Value);
}

void FArchiveProxy::ReportErrorTo(FArchive& Ar) const {
    if (IsError())
        Ar.SetError(GetError().code, GetError().where);
}

void FArchiveProxy::TakeInnerError() {
    if (InnerArchive.IsError())
        SetError(InnerArchive.GetError().code, InnerArchive.GetError().where);
}

}
