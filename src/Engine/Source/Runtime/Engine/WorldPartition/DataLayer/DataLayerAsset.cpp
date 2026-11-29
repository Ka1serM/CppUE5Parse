#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerAsset.h"

#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerInstance.h"

namespace ue5parse::runtime {

bool UDataLayerAsset::IsPrivate() const {
    return GetTypedOuter<UDataLayerInstance>() != nullptr;
}

}
