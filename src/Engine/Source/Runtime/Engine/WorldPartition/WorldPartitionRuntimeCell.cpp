#include "Engine/Source/Runtime/Engine/WorldPartition/WorldPartitionRuntimeCell.h"

#include <algorithm>
#include <span>

#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/WorldDataLayers.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/WorldPartition.h"

namespace ue5parse::runtime {

EDataLayerRuntimeState UWorldPartitionRuntimeCell::GetCellEffectiveWantedState(const AWorldDataLayers* WorldDataLayers,
                                                                               const EWorldPartitionDataLayersLogicOperator DataLayersLogicOperator) const {
    const std::span<const FName> All = DataLayers.DataLayers;
    if (All.empty())
        return EDataLayerRuntimeState::Activated;
    const auto StateOf = [WorldDataLayers](const FName Name) {
        return WorldDataLayers == nullptr ? EDataLayerRuntimeState::Unloaded : WorldDataLayers->GetDataLayerEffectiveRuntimeStateByName(Name);
    };
    const EDataLayerRuntimeState MaxState = DataLayers.bIsFirstDataLayerExternal ? StateOf(All.front()) : EDataLayerRuntimeState::Activated;
    if (MaxState == EDataLayerRuntimeState::Unloaded)
        return EDataLayerRuntimeState::Unloaded;
    const std::span<const FName> Others = DataLayers.bIsFirstDataLayerExternal ? All.subspan(1) : All;
    if (Others.empty())
        return MaxState;
    const auto Activated = [&StateOf](const FName Name) { return StateOf(Name) == EDataLayerRuntimeState::Activated; };
    const auto Loaded = [&StateOf](const FName Name) { return StateOf(Name) != EDataLayerRuntimeState::Unloaded; };
    const auto LoadedOnly = [&StateOf](const FName Name) { return StateOf(Name) == EDataLayerRuntimeState::Loaded; };
    if (DataLayersLogicOperator == EWorldPartitionDataLayersLogicOperator::And) {
        if (std::ranges::all_of(Others, Activated))
            return MaxState;
        return std::ranges::all_of(Others, Loaded) ? EDataLayerRuntimeState::Loaded : EDataLayerRuntimeState::Unloaded;
    }
    if (std::ranges::any_of(Others, Activated))
        return MaxState;
    return std::ranges::any_of(Others, LoadedOnly) ? EDataLayerRuntimeState::Loaded : EDataLayerRuntimeState::Unloaded;
}

}
