#include <utility>

#include "CppUE5Parse/Provider/FileProvider.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayer.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerInstancePrivate.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerInstanceWithAsset.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/ExternalDataLayerInstance.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/WorldDataLayers.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/WorldPartition.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/WorldPartitionRuntimeCell.h"
#include "Test.h"

namespace {

using ue5parse::EGame;
using ue5parse::FName;
namespace rt = ue5parse::runtime;
using State = rt::EDataLayerRuntimeState;
using Operator = rt::EWorldPartitionDataLayersLogicOperator;

ue5parse::MountedGame emptyGame() {
    ue5parse::MountOptions options;
    options.game = EGame::GAME_UE5_5;
    auto mounted = ue5parse::mount(std::move(options));
    UE5PARSE_CHECK(mounted.has_value());
    return std::move(*mounted);
}

struct Fixture {
    ue5parse::FileProvider provider{emptyGame()};
    rt::FRuntime runtime{provider};
    rt::AWorldDataLayers* layers = rt::NewObject<rt::AWorldDataLayers>(rt::GetTransientPackage());
    rt::UWorldPartitionRuntimeLevelStreamingCell* cell = rt::NewObject<rt::UWorldPartitionRuntimeLevelStreamingCell>(rt::GetTransientPackage());

    rt::UDataLayerInstanceWithAsset* add(const char* name, State state, rt::EDataLayerType type = rt::EDataLayerType::Runtime) {
        auto* asset = rt::NewObject<rt::UDataLayerAsset>(rt::GetTransientPackage());
        asset->DataLayerType = type;
        auto* instance = rt::NewObject<rt::UDataLayerInstanceWithAsset>(layers, nullptr, FName(name));
        instance->DataLayerAsset = asset;
        instance->InitialRuntimeState = state;
        layers->DataLayerInstances.Add(instance);
        return instance;
    }

    State cellState(std::initializer_list<const char*> names, Operator logic = Operator::Or, bool external = false) {
        cell->DataLayers.DataLayers.Empty();
        for (const char* name : names)
            cell->DataLayers.DataLayers.Add(FName(name));
        cell->DataLayers.bIsFirstDataLayerExternal = external;
        return cell->GetCellEffectiveWantedState(layers, logic);
    }
};

}

TEST(dataLayerCellWithoutDataLayersIsActivated) {
    Fixture f;
    CHECK(f.cellState({}) == State::Activated);
    CHECK(f.cell->GetCellEffectiveWantedState(nullptr, Operator::Or) == State::Activated);
}

TEST(dataLayerCellUsesOrAndAndOperators) {
    Fixture f;
    f.add("Active", State::Activated);
    f.add("Loaded", State::Loaded);
    f.add("Unloaded", State::Unloaded);
    CHECK(f.cellState({"Active", "Unloaded"}) == State::Activated);
    CHECK(f.cellState({"Loaded", "Unloaded"}) == State::Loaded);
    CHECK(f.cellState({"Unloaded"}) == State::Unloaded);
    CHECK(f.cellState({"Active", "Unloaded"}, Operator::And) == State::Unloaded);
    CHECK(f.cellState({"Active", "Loaded"}, Operator::And) == State::Loaded);
    CHECK(f.cellState({"Active"}, Operator::And) == State::Activated);
    CHECK(f.cellState({"Missing"}) == State::Unloaded);
}

TEST(dataLayerStateIsTheMinimumOverRuntimeParents) {
    Fixture f;
    rt::UDataLayerInstanceWithAsset* parent = f.add("Parent", State::Loaded);
    rt::UDataLayerInstanceWithAsset* child = f.add("Child", State::Activated);
    child->Parent = parent;
    CHECK(f.cellState({"Child"}) == State::Loaded);
    parent->DataLayerAsset->DataLayerType = rt::EDataLayerType::Editor;
    CHECK(f.cellState({"Child"}) == State::Activated);
}

TEST(dataLayerEditorAndPrivateDataLayersHaveNoState) {
    Fixture f;
    f.add("Editor", State::Activated, rt::EDataLayerType::Editor);
    CHECK(f.cellState({"Editor"}) == State::Unloaded);
    auto* instance = rt::NewObject<rt::UDataLayerInstancePrivate>(f.layers, nullptr, FName("Private"));
    instance->DataLayerAsset = rt::NewObject<rt::UDataLayerAsset>(instance);
    instance->InitialRuntimeState = State::Activated;
    f.layers->DataLayerInstances.Add(instance);
    CHECK(f.cellState({"Private"}) == State::Unloaded);
}

TEST(dataLayerExternalDataLayerCapsTheCellState) {
    Fixture f;
    f.add("External", State::Loaded);
    f.add("Active", State::Activated);
    CHECK(f.cellState({"External", "Active"}, Operator::Or, true) == State::Loaded);
    CHECK(f.cellState({"External"}, Operator::Or, true) == State::Loaded);
    CHECK(f.cellState({"Missing", "Active"}, Operator::Or, true) == State::Unloaded);
}

TEST(dataLayerExternalWorldDataLayersHasNoState) {
    Fixture f;
    f.add("Active", State::Activated);
    f.layers->RootExternalDataLayerInstance = rt::NewObject<rt::UExternalDataLayerInstance>(f.layers);
    CHECK(f.cellState({"Active"}) == State::Unloaded);
}

TEST(dataLayerUE5_0DataLayersResolveTheirParents) {
    Fixture f;
    auto* parent = rt::NewObject<rt::UDataLayer>(f.layers, nullptr, FName("DataLayer_Parent"));
    parent->bIsRuntime = true;
    parent->InitialRuntimeState = State::Activated;
    auto* child = rt::NewObject<rt::UDataLayer>(f.layers, nullptr, FName("DataLayer_Child"));
    child->bIsRuntime = true;
    child->InitialRuntimeState = State::Activated;
    child->Parent = parent;
    f.layers->WorldDataLayers.Add(parent);
    f.layers->WorldDataLayers.Add(child);
    CHECK(f.cellState({"DataLayer_Child"}) == State::Activated);
    parent->InitialRuntimeState = State::Unloaded;
    CHECK(f.cellState({"DataLayer_Child"}) == State::Unloaded);
    child->bIsRuntime = false;
    CHECK(f.cellState({"DataLayer_Child"}) == State::Unloaded);
}
