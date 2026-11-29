#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/WorldDataLayers.h"

#include <algorithm>

#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayer.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/ExternalDataLayerInstance.h"

namespace ue5parse::runtime {

namespace {

template <typename T>
EDataLayerRuntimeState ResolveEffectiveRuntimeState(const TSet<TObjectPtr<T>>& DataLayers, const FName DataLayerName) {
    for (const T* DataLayer : DataLayers) {
        if (DataLayer == nullptr || !DataLayer->IsRuntime() || DataLayer->GetDataLayerFName() != DataLayerName)
            continue;
        EDataLayerRuntimeState State = DataLayer->GetInitialRuntimeState();
        for (const T* Parent = DataLayer->GetParent(); Parent != nullptr && State != EDataLayerRuntimeState::Unloaded; Parent = Parent->GetParent())
            if (Parent->IsRuntime())
                State = std::min(State, Parent->GetInitialRuntimeState());
        return State;
    }
    return EDataLayerRuntimeState::Unloaded;
}

}

AWorldDataLayers::AWorldDataLayers(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer.DoNotCreateDefaultSubobject(FName("Sprite"))) {
    bAlwaysRelevant = true;
    bReplicates = true;
}

EDataLayerRuntimeState AWorldDataLayers::GetDataLayerEffectiveRuntimeStateByName(const FName DataLayerName) const {
    //! The AWorldDataLayers of an external data layer skips InitializeDataLayerRuntimeStates, so none of its data layers has a state.
    if (RootExternalDataLayerInstance != nullptr)
        return EDataLayerRuntimeState::Unloaded;
    return std::max(ResolveEffectiveRuntimeState(DataLayerInstances, DataLayerName), ResolveEffectiveRuntimeState(WorldDataLayers, DataLayerName));
}

}
