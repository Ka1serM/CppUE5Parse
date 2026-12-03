#pragma once

#include <functional>
#include <memory>

#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"
#include "Engine/Source/Runtime/Engine/Engine/CollisionQueryParams.h"
#include "Engine/Source/Runtime/Engine/Engine/EngineTypes.h"
#include "Engine/Source/Runtime/Engine/Engine/LatentActionManager.h"
#include "Engine/Source/Runtime/Engine/Particles/WorldPSCPool.h"
#include "Engine/Source/Runtime/Engine/TickTaskManagerInterface.h"
#include "Engine/Source/Runtime/Engine/TimerManager.h"

#include "World.generated.h"

namespace ue5parse::runtime {

class AActor;
class AController;
class AGameModeBase;
class AGameStateBase;
class AParticleEventManager;
class APhysicsVolume;
class APawn;
class APlayerController;
class AWorldSettings;
class UContentBundleManager;
class UDemoNetDriver;
class ULevel;
class ULevelStreaming;
class UMaterialParameterCollection;
class UMaterialParameterCollectionInstance;
class UNetDriver;
class UWorldComposition;

namespace EWorldType {

enum Type : int32 { None, Game, Editor, PIE, EditorPreview, GamePreview, GameRPC, Inactive };

}

struct FActorSpawnParameters {
    FName Name;
    AActor* Template = nullptr;
    AActor* Owner = nullptr;
    APawn* Instigator = nullptr;
    ULevel* OverrideLevel = nullptr;
    ESpawnActorCollisionHandlingMethod SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::Undefined;
    ESpawnActorScaleMethod TransformScaleMethod = ESpawnActorScaleMethod::MultiplyWithRoot;
    bool bRemoteOwned = false;
    bool bNoFail = false;
    bool bDeferConstruction = false;
    EObjectFlags ObjectFlags = RF_Transactional;
};

USTRUCT()
struct FLevelViewportInfo {
    GENERATED_BODY()
    UPROPERTY()
    FVector CamPosition = FVector(0, 0, 0);
    UPROPERTY()
    FRotator CamRotation = FRotator(0, 0, 0);
    UPROPERTY()
    float CamOrthoZoom = 0;
    UPROPERTY()
    bool CamUpdated = false;

    friend FArchive& operator<<(FArchive& Ar, FLevelViewportInfo& Info) {
        Info.CamUpdated = true;
        return Ar << Info.CamPosition << Info.CamRotation << Info.CamOrthoZoom;
    }
};

UCLASS()
class UWorld : public UObject {
    GENERATED_BODY()
public:
    UPROPERTY()
    TObjectPtr<ULevel> PersistentLevel = nullptr;
    UPROPERTY()
    TArray<TObjectPtr<ULevelStreaming>> StreamingLevels;
    UPROPERTY()
    TObjectPtr<UNetDriver> NetDriver = nullptr;
    UPROPERTY()
    TArray<TObjectPtr<ULevel>> Levels;
    UPROPERTY()
    TObjectPtr<AGameStateBase> GameState = nullptr;
    UPROPERTY()
    TObjectPtr<AGameModeBase> AuthorityGameMode = nullptr;
    UPROPERTY()
    TArray<TObjectPtr<UMaterialParameterCollectionInstance>> ParameterCollectionInstances;
    UPROPERTY()
    FString StreamingLevelsPrefix;
    UPROPERTY()
    TObjectPtr<AParticleEventManager> MyParticleEventManager = nullptr;
    UPROPERTY()
    TObjectPtr<APhysicsVolume> DefaultPhysicsVolume = nullptr;
    UPROPERTY()
    TObjectPtr<UWorldComposition> WorldComposition = nullptr;
    UPROPERTY()
    TObjectPtr<UDemoNetDriver> DemoNetDriver = nullptr;
    UPROPERTY()
    uint32 LWILastAssignedUID = 0;
    UPROPERTY()
    TObjectPtr<UContentBundleManager> ContentBundleManager = nullptr;

    TArray<UObject*> ExtraReferencedObjects;
    EWorldType::Type WorldType = EWorldType::None;
    double TimeSeconds = 0;
    double RealTimeSeconds = 0;
    float DeltaTimeSeconds = 0;
    bool bBegunPlay = false;
    bool bDropDetail = false;

    ~UWorld() override;
    void Serialize(FArchive& Ar) override;
    UWorld* GetWorld() const override { return const_cast<UWorld*>(this); }
    const TArray<TObjectPtr<ULevelStreaming>>& GetStreamingLevels() const { return StreamingLevels; }

    static UWorld* CreateWorld(EWorldType::Type InWorldType, FName WorldName = FName());
    void AddLevel(ULevel* Level);
    void InitializeActor(AActor* Actor);
    void BeginPlay();
    bool HasBegunPlay() const { return bBegunPlay; }
    bool IsGameWorld() const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview; }

    AActor* SpawnActor(UClass* Class, const FTransform* Transform, const FActorSpawnParameters& SpawnParameters = FActorSpawnParameters());
    template <class T>
    T* SpawnActor(UClass* Class, const FTransform& Transform, const FActorSpawnParameters& SpawnParameters = FActorSpawnParameters()) {
        return Cast<T>(SpawnActor(Class, &Transform, SpawnParameters));
    }
    bool DestroyActor(AActor* Actor, bool bNetForce = false);
    uint64 AddOnActorSpawnedHandler(std::function<void(AActor*)> Handler);
    void RemoveOnActorSpawnedHandler(uint64 Handle);

    void Tick(ELevelTick TickType, float DeltaSeconds);

    AGameStateBase* GetGameState() const { return GameState; }
    void SetGameState(AGameStateBase* NewGameState) { GameState = NewGameState; }
    AGameModeBase* GetAuthGameMode() const { return AuthorityGameMode; }
    AWorldSettings* GetWorldSettings() const;
    bool IsPaused() const;
    FString GetMapName() const;

    void AddController(AController* Controller);
    void RemoveController(AController* Controller);
    const TArray<AController*>& GetControllers() const { return ControllerList; }
    const TArray<APlayerController*>& GetPlayerControllers() const { return PlayerControllerList; }
    APlayerController* GetFirstPlayerController() const { return PlayerControllerList.Num() > 0 ? PlayerControllerList[0] : nullptr; }

    double GetTimeSeconds() const { return TimeSeconds; }
    double GetRealTimeSeconds() const { return RealTimeSeconds; }
    float GetDeltaSeconds() const { return DeltaTimeSeconds; }
    ENetMode GetNetMode() const;
    FTimerManager& GetTimerManager() { return TimerManager; }
    FWorldPSCPool& GetPSCPool() { return PSCPool; }
    FLatentActionManager& GetLatentActionManager() { return LatentActionManager; }
    FTickTaskManager& GetTickTaskManager() { return TickTaskManager; }
    TArray<AActor*> GetActors() const;
    UMaterialParameterCollectionInstance* GetParameterCollectionInstance(const UMaterialParameterCollection* Collection);
    bool LineTraceMultiByChannel(TArray<FHitResult>& OutHits, const FVector& Start, const FVector& End, ECollisionChannel TraceChannel,
                                 const FCollisionQueryParams& Params) const;

private:
    void SerializeLegacy(FArchive& Ar);

    FTimerManager TimerManager;
    FWorldPSCPool PSCPool;
    FLatentActionManager LatentActionManager;
    FTickTaskManager TickTaskManager;
    TArray<AController*> ControllerList;
    TArray<APlayerController*> PlayerControllerList;
    std::vector<std::pair<uint64, std::function<void(AActor*)>>> ActorSpawnedHandlers;
    uint64 NextActorSpawnedHandle = 0;
};

}
