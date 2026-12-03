#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/Engine/Components/StaticMeshComponent.h"
#include "Engine/Source/Runtime/Engine/Engine/Level.h"
#include "Engine/Source/Runtime/Engine/Engine/StaticMesh.h"
#include "Engine/Source/Runtime/Engine/Engine/StaticMeshActor.h"
#include "Engine/Source/Runtime/Engine/Engine/World.h"
#include "GameTypes/RocketLeague/StaticMeshComponent_TA.h"
#include "Test.h"
#include "UE3PackageBuilder.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;
using ue3test::PackageBuilder;
using ue3test::Writer;

constexpr std::uint64_t legacyHasStack = 0x0000000002000000;

//! Writes a UE3 object with the tags that a map test needs, and the template index first for a component.
class MapObjectWriter {
public:
    MapObjectWriter(PackageBuilder& package, bool bComponent) : package(package) {
        if (bComponent)
            out.put<std::int32_t>(0);
        out.put<std::int32_t>(-1);
    }

    //! A UE3 state frame of version 845 with no node and no states.
    static MapObjectWriter withStateFrame(PackageBuilder& package) {
        MapObjectWriter object(package, false);
        object.out.bytes.clear();
        object.out.put<std::int32_t>(0);
        object.out.put<std::int32_t>(0);
        object.out.put<std::int32_t>(0);
        object.out.put<std::int16_t>(0);
        object.out.put<std::int32_t>(0);
        object.out.put<std::int32_t>(-1);
        return object;
    }

    void objectProperty(std::string_view name, std::int32_t value) {
        tag(name, "ObjectProperty", sizeof(value));
        out.put(value);
    }

    void floatProperty(std::string_view name, float value) {
        tag(name, "FloatProperty", sizeof(value));
        out.put(value);
    }

    void boolProperty(std::string_view name, bool value) {
        tag(name, "BoolProperty", 0);
        out.put<std::uint8_t>(value ? 1 : 0);
    }

    void objectArrayProperty(std::string_view name, const std::vector<std::int32_t>& values) {
        tag(name, "ArrayProperty", static_cast<std::int32_t>(sizeof(std::int32_t) * (values.size() + 1)));
        out.put(static_cast<std::int32_t>(values.size()));
        for (std::int32_t value : values)
            out.put(value);
    }

    void vectorProperty(std::string_view name, float x, float y, float z) {
        structTag(name, "Vector", 12);
        out.put(x);
        out.put(y);
        out.put(z);
    }

    void rotatorProperty(std::string_view name, std::int32_t pitch, std::int32_t yaw, std::int32_t roll) {
        structTag(name, "Rotator", 12);
        out.put(pitch);
        out.put(yaw);
        out.put(roll);
    }

    Writer& end() {
        package.putName(out, "None");
        return out;
    }

private:
    void tag(std::string_view name, std::string_view type, std::int32_t size) {
        package.putName(out, name);
        package.putName(out, type);
        out.put(size);
        out.put<std::int32_t>(0);
    }

    void structTag(std::string_view name, std::string_view structName, std::int32_t size) {
        tag(name, "StructProperty", size);
        package.putName(out, structName);
    }

    PackageBuilder& package;
    Writer out;
};

void putLegacyURL(Writer& out) {
    out.string("unreal");
    out.string("");
    out.string("MyMap");
    out.string("");
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(7777);
    out.put<std::int32_t>(1);
}

//! A UE3 map of version 845: a world, its level, a static mesh actor with a transform, and its static mesh component.
std::vector<std::byte> writeMap(std::uint64_t actorFlags) {
    PackageBuilder package;
    const std::int32_t worldClass = package.addClass("Engine", "World");
    const std::int32_t levelClass = package.addClass("Engine", "Level");
    const std::int32_t actorClass = package.addClass("Engine", "StaticMeshActor");
    const std::int32_t componentClass = package.addClass("Engine", "StaticMeshComponent");
    const std::int32_t meshClass = package.addClass("Engine", "StaticMesh");
    const std::int32_t world = package.addExport(worldClass, 0, "TheWorld");
    const std::int32_t level = package.addExport(levelClass, world, "PersistentLevel");
    const std::int32_t actor = package.addExport(actorClass, level, "StaticMeshActor_0", actorFlags);
    const std::int32_t component = package.addExport(componentClass, actor, "StaticMeshComponent_7");
    const std::int32_t mesh = package.addExport(meshClass, 0, "MyMesh");

    MapObjectWriter worldObject(package, false);
    Writer& worldOut = worldObject.end();
    worldOut.put(level);
    worldOut.put<std::int32_t>(0);
    worldOut.zeros(4 * 28);
    worldOut.put<std::int32_t>(0);
    worldOut.put<std::int32_t>(0);
    package.setExportData(world, worldOut.bytes);

    MapObjectWriter levelObject(package, false);
    Writer& levelOut = levelObject.end();
    levelOut.put<std::int32_t>(0);
    levelOut.put<std::int32_t>(1);
    levelOut.put(actor);
    putLegacyURL(levelOut);
    levelOut.put<std::int32_t>(0);
    levelOut.put<std::int32_t>(0);
    package.setExportData(level, levelOut.bytes);

    MapObjectWriter actorObject = (actorFlags & legacyHasStack) != 0 ? MapObjectWriter::withStateFrame(package) : MapObjectWriter(package, false);
    actorObject.objectProperty("StaticMeshComponent", component);
    actorObject.objectArrayProperty("Components", {component});
    actorObject.vectorProperty("Location", 100, 200, 300);
    actorObject.rotatorProperty("Rotation", 0, 16384, 0);
    actorObject.vectorProperty("DrawScale3D", 2, 2, 2);
    package.setExportData(actor, actorObject.end().bytes);

    MapObjectWriter componentObject(package, true);
    componentObject.objectProperty("StaticMesh", mesh);
    componentObject.vectorProperty("Translation", 10, 0, 0);
    Writer& componentOut = componentObject.end();
    componentOut.put<std::int32_t>(0);
    package.setExportData(component, componentOut.bytes);

    MapObjectWriter meshObject(package, false);
    package.setExportData(mesh, meshObject.end().bytes);
    return package.build();
}

struct LoadedPackage {
    std::unique_ptr<ue5parse::FileProvider> provider;
    std::unique_ptr<rt::FRuntime> runtime;
};

LoadedPackage mountPackage(EGame game, std::string fileName, std::vector<std::byte> bytes) {
    LoadedPackage loaded;
    std::vector<std::pair<std::string, std::vector<std::byte>>> sources;
    sources.emplace_back(std::move(fileName), std::move(bytes));
    loaded.provider = ue3test::mountFiles(game, std::move(sources));
    if (loaded.provider != nullptr)
        loaded.runtime = std::make_unique<rt::FRuntime>(*loaded.provider);
    return loaded;
}

void checkMap(std::uint64_t actorFlags) {
    LoadedPackage loaded = mountPackage(EGame::GAME_UE3_0, "MyMap.udk", writeMap(actorFlags));
    REQUIRE(loaded.runtime != nullptr);
    rt::UWorld* world = rt::LoadObject<rt::UWorld>(nullptr, rt::FString("MyMap.TheWorld"));
    REQUIRE(world != nullptr);
    REQUIRE(world->PersistentLevel != nullptr);
    REQUIRE(world->PersistentLevel->Actors.Num() == 1);
    auto* actor = rt::Cast<rt::AStaticMeshActor>(world->PersistentLevel->Actors[0]);
    REQUIRE(actor != nullptr);
    rt::UStaticMeshComponent* component = actor->StaticMeshComponent;
    REQUIRE(component != nullptr);
    CHECK(component->GetName() == rt::FString("StaticMeshComponent_7"));
    CHECK(actor->GetRootComponent() == component);
    CHECK(actor->GetComponents().Num() == 1);
    REQUIRE(component->GetStaticMesh() != nullptr);
    CHECK(component->GetStaticMesh()->GetName() == rt::FString("MyMesh"));
    CHECK(component->GetRelativeLocation().Equals(rt::FVector(100, 220, 300), 1e-3));
    CHECK(component->GetRelativeRotation().Equals(rt::FRotator(0, 90, 0), 1e-3));
    CHECK(component->GetRelativeScale3D().Equals(rt::FVector(2, 2, 2), 1e-3));
}

}

TEST(ue3MapLoadsTheActorsOfItsLevelWithTheirTransforms) {
    checkMap(0);
}

TEST(ue3MapReadsTheStateFrameOfAnActorWithAStack) {
    checkMap(legacyHasStack);
}

TEST(ue3RocketLeagueComponentReadsItsTemplateAndItsOwnData) {
    PackageBuilder package;
    const std::int32_t staticMeshClass = package.addClass("TAGame", "StaticMeshComponent_TA");
    const std::int32_t antennaClass = package.addClass("TAGame", "AntennaComponent_TA");
    const std::int32_t staticMesh = package.addExport(staticMeshClass, 0, "MyStaticMeshComponent");
    const std::int32_t antenna = package.addExport(antennaClass, 0, "MyAntenna");
    MapObjectWriter staticMeshObject(package, true);
    staticMeshObject.boolProperty("bUnknownToTheRuntime", true);
    Writer& staticMeshOut = staticMeshObject.end();
    staticMeshOut.put<std::uint32_t>(1);
    package.setExportData(staticMesh, staticMeshOut.bytes);
    MapObjectWriter antennaObject(package, true);
    antennaObject.floatProperty("Length", 2);
    package.setExportData(antenna, antennaObject.end().bytes);

    LoadedPackage loaded = mountPackage(EGame::GAME_UE3_0, "MyComponents.upk", package.build());
    REQUIRE(loaded.runtime != nullptr);
    auto* component = rt::LoadObject<rt::UStaticMeshComponent_TA>(nullptr, rt::FString("MyComponents.MyStaticMeshComponent"));
    REQUIRE(component != nullptr);
    CHECK(component->bIgnoreScriptAttach);
    rt::UObject* antennaObjectLoaded = rt::LoadObject<rt::UObject>(nullptr, rt::FString("MyComponents.MyAntenna"));
    REQUIRE(antennaObjectLoaded != nullptr);
    CHECK(antennaObjectLoaded->GetClass()->GetName() == rt::FString("AntennaComponent_TA"));
}
