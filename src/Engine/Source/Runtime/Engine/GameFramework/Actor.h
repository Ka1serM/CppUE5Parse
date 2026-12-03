#pragma once

#include <functional>

#include "Engine/Source/Runtime/CoreUObject/Templates/SubclassOf.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/ScriptDelegates.h"
#include "Engine/Source/Runtime/Engine/Components/SceneComponent.h"
#include "Engine/Source/Runtime/Engine/Engine/EngineTypes.h"
#include "Engine/Source/Runtime/Engine/Engine/TimerHandle.h"
#include "Engine/Source/Runtime/InputCore/InputCoreTypes.h"

#include "Actor.generated.h"

namespace ue5parse::runtime {

class AController;
class APawn;
class AActor;
class UDamageType;
class UPrimitiveComponent;
class UChildActorComponent;
class UHLODLayer;
class UInputComponent;
class ULevel;
class UWorld;
struct FMinimalViewInfo;

UENUM()
enum class EActorUpdateOverlapsMethod : uint8 { UseConfigDefault, AlwaysUpdate, OnlyUpdateMovable, NeverUpdate };

DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_FiveParams(FTakeAnyDamageSignature, AActor, OnTakeAnyDamage, AActor*, DamagedActor, float, Damage, const UDamageType*,
                                                     DamageType, AController*, InstigatedBy, AActor*, DamageCauser);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_NineParams(FTakePointDamageSignature, AActor, OnTakePointDamage, AActor*, DamagedActor, float, Damage, AController*,
                                                     InstigatedBy, FVector, HitLocation, UPrimitiveComponent*, FHitComponent, FName, BoneName, FVector,
                                                     ShotFromDirection, const UDamageType*, DamageType, AActor*, DamageCauser);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_SevenParams(FTakeRadialDamageSignature, AActor, OnTakeRadialDamage, AActor*, DamagedActor, float, Damage,
                                                      const UDamageType*, DamageType, FVector, Origin, const FHitResult&, HitInfo, AController*, InstigatedBy,
                                                      AActor*, DamageCauser);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_TwoParams(FActorBeginOverlapSignature, AActor, OnActorBeginOverlap, AActor*, OverlappedActor, AActor*, OtherActor);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_TwoParams(FActorEndOverlapSignature, AActor, OnActorEndOverlap, AActor*, OverlappedActor, AActor*, OtherActor);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_FourParams(FActorHitSignature, AActor, OnActorHit, AActor*, SelfActor, AActor*, OtherActor, FVector, NormalImpulse,
                                                     const FHitResult&, Hit);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_OneParam(FActorBeginCursorOverSignature, AActor, OnBeginCursorOver, AActor*, TouchedActor);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_OneParam(FActorEndCursorOverSignature, AActor, OnEndCursorOver, AActor*, TouchedActor);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_TwoParams(FActorOnClickedSignature, AActor, OnClicked, AActor*, TouchedActor, FKey, ButtonPressed);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_TwoParams(FActorOnReleasedSignature, AActor, OnReleased, AActor*, TouchedActor, FKey, ButtonReleased);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_TwoParams(FActorOnInputTouchBeginSignature, AActor, OnInputTouchBegin, ETouchIndex::Type, FingerIndex, AActor*,
                                                    TouchedActor);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_TwoParams(FActorOnInputTouchEndSignature, AActor, OnInputTouchEnd, ETouchIndex::Type, FingerIndex, AActor*,
                                                    TouchedActor);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_TwoParams(FActorBeginTouchOverSignature, AActor, OnInputTouchEnter, ETouchIndex::Type, FingerIndex, AActor*,
                                                    TouchedActor);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_TwoParams(FActorEndTouchOverSignature, AActor, OnInputTouchLeave, ETouchIndex::Type, FingerIndex, AActor*,
                                                    TouchedActor);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_OneParam(FActorDestroyedSignature, AActor, OnDestroyed, AActor*, DestroyedActor);
DECLARE_DYNAMIC_MULTICAST_SPARSE_DELEGATE_TwoParams(FActorEndPlaySignature, AActor, OnEndPlay, AActor*, Actor, EEndPlayReason::Type, EndPlayReason);

UCLASS()
class AActor : public UObject {
    GENERATED_BODY()
public:
    explicit AActor(const FObjectInitializer& ObjectInitializer);

    UPROPERTY()
    FActorTickFunction PrimaryActorTick;
    UPROPERTY(Replicated)
    bool bHidden = false;
    UPROPERTY()
    bool bLocallyHidden = false;
    UPROPERTY(Replicated)
    bool bTearOff = false;
    UPROPERTY()
    bool bExchangedRoles = false;
    UPROPERTY()
    bool bReplicates = false;
    UPROPERTY(ReplicatedUsing = OnRep_ReplicateMovement)
    bool bReplicateMovement = false;
    UPROPERTY()
    bool bAllowTickBeforeBeginPlay = false;
    UPROPERTY()
    bool bIsEditorOnlyActor = false;
    UPROPERTY()
    bool bActorEnableCollision = true;
    UPROPERTY()
    bool bActorIsBeingDestroyed = false;
    UPROPERTY()
    bool bAllowReceiveTickEventOnDedicatedServer = true;
    UPROPERTY()
    bool bFindCameraComponentWhenViewTarget = true;
    UPROPERTY()
    float InitialLifeSpan = 0;
    UPROPERTY()
    float CustomTimeDilation = 1.0f;
    UPROPERTY(Replicated)
    TEnumAsByte<ENetRole> RemoteRole = ROLE_None;
    UPROPERTY(ReplicatedUsing = OnRep_AttachmentReplication)
    FRepAttachment AttachmentReplication;
    UPROPERTY(ReplicatedUsing = OnRep_ReplicatedMovement)
    FRepMovement ReplicatedMovement;
    UPROPERTY(ReplicatedUsing = OnRep_Owner)
    TObjectPtr<AActor> Owner = nullptr;
    UPROPERTY(Replicated)
    TEnumAsByte<ENetRole> Role = ROLE_Authority;
    UPROPERTY()
    TObjectPtr<APawn> Instigator = nullptr;
    UPROPERTY()
    TArray<TObjectPtr<AActor>> Children;
    UPROPERTY()
    TObjectPtr<USceneComponent> RootComponent = nullptr;
    UPROPERTY()
    FTimerHandle TimerHandle_LifeSpanExpired;
    UPROPERTY()
    TArray<FName> Tags;
    UPROPERTY()
    FActorDestroyedSignature OnDestroyed;
    UPROPERTY()
    FActorEndPlaySignature OnEndPlay;
    UPROPERTY()
    TArray<TObjectPtr<UActorComponent>> InstanceComponents;
    UPROPERTY()
    TArray<TObjectPtr<UActorComponent>> BlueprintCreatedComponents;

    UPROPERTY()
    TArray<TObjectPtr<UActorComponent>> SerializedComponents;
    UPROPERTY()
    uint8 bNetTemporary : 1 = 0;
    UPROPERTY()
    uint8 bNetStartup : 1 = 0;
    UPROPERTY()
    uint8 bOnlyRelevantToOwner : 1 = 0;
    UPROPERTY()
    uint8 bAlwaysRelevant : 1 = 0;
    UPROPERTY()
    uint8 bReplicateInstigator : 1 = 0;
    UPROPERTY()
    uint8 bCallPreReplication : 1 = true;
    UPROPERTY()
    uint8 bCallPreReplicationForReplay : 1 = true;
    UPROPERTY()
    uint8 bForceNetAddressable : 1 = 0;
    UPROPERTY()
    uint8 bNetLoadOnClient : 1 = true;
    UPROPERTY()
    uint8 bNetUseOwnerRelevancy : 1 = 0;
    UPROPERTY()
    uint8 bRelevantForNetworkReplays : 1 = true;
    UPROPERTY()
    uint8 bRelevantForLevelBounds : 1 = true;
    UPROPERTY()
    uint8 bReplayRewindable : 1 = 0;
    UPROPERTY()
    uint8 bAutoDestroyWhenFinished : 1 = 0;
    UPROPERTY()
    uint8 bCanBeDamaged : 1 = true;
    UPROPERTY()
    uint8 bPendingKillPending : 1 = 0;
    UPROPERTY()
    uint8 bBlockInput : 1 = false;
    UPROPERTY()
    uint8 bCollideWhenPlacing : 1 = 0;
    UPROPERTY()
    uint8 bGenerateOverlapEventsDuringLevelStreaming : 1 = false;
    UPROPERTY()
    uint8 bIgnoresOriginShifting : 1 = 0;
    UPROPERTY()
    uint8 bEnableAutoLODGeneration : 1 = true;
    UPROPERTY()
    uint8 bCanBeInCluster : 1 = 0;
    UPROPERTY()
    uint8 bReplicateUsingRegisteredSubObjectList : 1 = false;
    UPROPERTY()
    uint8 bAsyncPhysicsTickEnabled : 1 = false;
    UPROPERTY()
    EActorUpdateOverlapsMethod UpdateOverlapsMethodDuringLevelStreaming = EActorUpdateOverlapsMethod::UseConfigDefault;
    UPROPERTY()
    EActorUpdateOverlapsMethod DefaultUpdateOverlapsMethodDuringLevelStreaming = EActorUpdateOverlapsMethod::OnlyUpdateMovable;
    UPROPERTY()
    int32 RayTracingGroupId = -1;
    UPROPERTY()
    FName NetDriverName = FName("GameNetDriver");
    UPROPERTY()
    TEnumAsByte<ENetDormancy> NetDormancy = DORM_Awake;
    UPROPERTY()
    ESpawnActorCollisionHandlingMethod SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    UPROPERTY()
    TEnumAsByte<EAutoReceiveInput::Type> AutoReceiveInput = EAutoReceiveInput::Disabled;
    UPROPERTY()
    int32 InputPriority = 0;
    UPROPERTY()
    TObjectPtr<UInputComponent> InputComponent = nullptr;
    UPROPERTY()
    TEnumAsByte<EInputConsumeOptions> InputConsumeOption_DEPRECATED = ICO_ConsumeAll;
    UPROPERTY()
    float NetUpdateTime = 0;
    UPROPERTY()
    float NetCullDistanceSquared = 225000000.0f;
    UPROPERTY()
    float NetUpdateFrequency = 100.0f;
    UPROPERTY()
    float MinNetUpdateFrequency = 2.0f;
    UPROPERTY()
    float NetPriority = 1.0f;
    UPROPERTY()
    EPhysicsReplicationMode PhysicsReplicationMode = EPhysicsReplicationMode::Default;
    UPROPERTY()
    TObjectPtr<UHLODLayer> HLODLayer = nullptr;
    UPROPERTY()
    TArray<FName> Layers;
    UPROPERTY()
    TWeakObjectPtr<AActor> ParentComponentActor_DEPRECATED;
    UPROPERTY()
    TWeakObjectPtr<UChildActorComponent> ParentComponent;
    UPROPERTY()
    uint8 bActorSeamlessTraveled : 1 = false;
    UPROPERTY()
    FTakeAnyDamageSignature OnTakeAnyDamage;
    UPROPERTY()
    FTakePointDamageSignature OnTakePointDamage;
    UPROPERTY()
    FTakeRadialDamageSignature OnTakeRadialDamage;
    UPROPERTY()
    FActorBeginOverlapSignature OnActorBeginOverlap;
    UPROPERTY()
    FActorEndOverlapSignature OnActorEndOverlap;
    UPROPERTY()
    FActorBeginCursorOverSignature OnBeginCursorOver;
    UPROPERTY()
    FActorEndCursorOverSignature OnEndCursorOver;
    UPROPERTY()
    FActorOnClickedSignature OnClicked;
    UPROPERTY()
    FActorOnReleasedSignature OnReleased;
    UPROPERTY()
    FActorOnInputTouchBeginSignature OnInputTouchBegin;
    UPROPERTY()
    FActorOnInputTouchEndSignature OnInputTouchEnd;
    UPROPERTY()
    FActorBeginTouchOverSignature OnInputTouchEnter;
    UPROPERTY()
    FActorEndTouchOverSignature OnInputTouchLeave;
    UPROPERTY()
    FActorHitSignature OnActorHit;
    UPROPERTY()
    TArray<TWeakObjectPtr<UActorComponent>> ReplicatedComponents;

    void PostInitProperties() override;
    void Serialize(FArchive& Ar) override;
    void PostLoad() override;
    UWorld* GetWorld() const override;
    int32 GetFunctionCallspace(UFunction* Function, FFrame* Stack) override;

    const TArray<UActorComponent*>& GetComponents() const { return OwnedComponents; }
    void AddOwnedComponent(UActorComponent* Component);
    void RemoveOwnedComponent(UActorComponent* Component);
    template <class T>
    T* FindComponentByClass() const {
        return static_cast<T*>(FindComponentByClass(T::StaticClass()));
    }
    UActorComponent* FindComponentByClass(const UClass* ComponentClass) const;
    USceneComponent* GetRootComponent() const { return RootComponent; }
    virtual FVector GetVelocity() const;
    bool SetRootComponent(USceneComponent* NewRootComponent);
    UActorComponent* CreateComponentFromTemplate(UActorComponent* Template, FName InName);
    static void ForEachComponentOfActorClassDefault(const UClass* ActorClass, const UClass* ComponentClass,
                                                    const std::function<bool(const UActorComponent*)>& Func);

    UFUNCTION(BlueprintCallable)
    UActorComponent* GetComponentByClass(TSubclassOf<UActorComponent> ComponentClass) const;
    UFUNCTION(BlueprintCallable)
    TArray<UActorComponent*> K2_GetComponentsByClass(TSubclassOf<UActorComponent> ComponentClass) const;
    UFUNCTION(BlueprintCallable)
    TArray<UActorComponent*> GetComponentsByTag(TSubclassOf<UActorComponent> ComponentClass, FName Tag) const;
    UFUNCTION(BlueprintCallable)
    USceneComponent* K2_GetRootComponent() const { return RootComponent; }
    UFUNCTION(BlueprintCallable)
    UActorComponent* AddComponent(FName TemplateName, bool bManualAttachment, const FTransform& RelativeTransform, UObject* ComponentTemplateContext,
                                  bool bDeferredFinish);
    UFUNCTION(BlueprintCallable)
    UActorComponent* AddComponentByClass(TSubclassOf<UActorComponent> Class, bool bManualAttachment, const FTransform& RelativeTransform, bool bDeferredFinish);
    UFUNCTION(BlueprintCallable)
    void FinishAddComponent(UActorComponent* Component, bool bManualAttachment, const FTransform& RelativeTransform);

    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult);
    virtual void GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const;

    void PostSpawnInitialize(const FTransform& SpawnTransform, AActor* InOwner, APawn* InInstigator, bool bRemoteOwned, bool bNoFail, bool bDeferConstruction,
                             ESpawnActorScaleMethod TransformScaleMethod);
    void FinishSpawning(const FTransform& Transform, bool bIsDefaultTransform = false);
    bool ExecuteConstruction(const FTransform& Transform, bool bIsDefaultTransform);
    void PostActorConstruction();
    void RegisterAllComponents();
    void UnregisterAllComponents();
    void InitializeComponents();
    void UninitializeComponents();
    virtual void PostInitializeComponents();
    bool IsActorInitialized() const { return bActorInitialized; }
    void DispatchBeginPlay(bool bFromLevelStreaming = false);
    bool HasActorBegunPlay() const { return ActorHasBegunPlay == EActorBeginPlayState::HasBegunPlay; }
    bool IsActorBeginningPlay() const { return ActorHasBegunPlay == EActorBeginPlayState::BeginningPlay; }
    virtual void PostNetInit();
    virtual void OnSubobjectCreatedFromReplication(UObject* NewSubobject);
    virtual void OnSubobjectDestroyFromReplication(UObject* Subobject);
    void PreNetReceive() override {}
    void PostNetReceive() override {}
    UFUNCTION()
    virtual void OnRep_ReplicatedMovement();
    UFUNCTION()
    virtual void OnRep_AttachmentReplication();
    UFUNCTION()
    virtual void OnRep_ReplicateMovement() {}
    UFUNCTION()
    virtual void OnRep_Owner() {}
    UFUNCTION()
    virtual void OnRep_Instigator() {}
    virtual void PostNetReceiveLocationAndRotation();
    bool Destroy(bool bNetForce = false);
    virtual void Destroyed();
    virtual void Reset();
    virtual void FellOutOfWorld(const UDamageType& DamageType);
    virtual void OutsideWorldBounds();
    virtual void EndPlay(EEndPlayReason::Type EndPlayReason);
    void RouteEndPlay(EEndPlayReason::Type EndPlayReason);
    virtual void LifeSpanExpired();
    virtual void TickActor(float DeltaTime, ELevelTick TickType, FActorTickFunction& ThisTickFunction);
    virtual void Tick(float DeltaSeconds);
    void RegisterAllActorTickFunctions(bool bRegister, bool bDoComponents);
    virtual void RegisterActorTickFunctions(bool bRegister);
    void AddTickPrerequisiteActor(AActor* PrerequisiteActor);
    void AddTickPrerequisiteComponent(UActorComponent* PrerequisiteComponent);

    UFUNCTION(BlueprintCallable)
    void SetLifeSpan(float InLifespan);
    UFUNCTION(BlueprintCallable)
    float GetLifeSpan() const;
    UFUNCTION(BlueprintCallable)
    FTimerHandle K2_GetLifeSpanTimer() const { return TimerHandle_LifeSpanExpired; }
    UFUNCTION(BlueprintCallable)
    void K2_DestroyActor();
    UFUNCTION(BlueprintCallable)
    bool IsActorBeingDestroyed() const { return bActorIsBeingDestroyed; }
    UFUNCTION(BlueprintCallable)
    void SetActorTickEnabled(bool bEnabled);
    UFUNCTION(BlueprintCallable)
    bool IsActorTickEnabled() const { return PrimaryActorTick.IsTickFunctionEnabled(); }
    UFUNCTION(BlueprintCallable)
    void SetActorTickInterval(float TickInterval);
    UFUNCTION(BlueprintCallable)
    float GetGameTimeSinceCreation() const;
    UFUNCTION(BlueprintCallable)
    float GetActorTimeDilation() const;
    UFUNCTION(BlueprintCallable)
    bool IsSpawnedActor() const;

    UFUNCTION(BlueprintImplementableEvent)
    void UserConstructionScript();
    UFUNCTION(BlueprintImplementableEvent)
    void ReceiveBeginPlay();
    UFUNCTION(BlueprintImplementableEvent)
    void ReceiveEndPlay(TEnumAsByte<EEndPlayReason::Type> EndPlayReason);
    UFUNCTION(BlueprintImplementableEvent)
    void ReceiveTick(float DeltaSeconds);
    UFUNCTION(BlueprintImplementableEvent)
    void ReceiveDestroyed();
    UFUNCTION(BlueprintImplementableEvent)
    void K2_OnReset();
    UFUNCTION(BlueprintImplementableEvent)
    void ReceiveActorBeginOverlap(AActor* OtherActor);
    UFUNCTION(BlueprintImplementableEvent)
    void ReceiveAnyDamage(float Damage, UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);
    UFUNCTION(BlueprintImplementableEvent)
    void ReceivePointDamage(float Damage, UDamageType* DamageType, FVector HitLocation, FVector HitNormal, UPrimitiveComponent* HitComponent, FName BoneName,
                            FVector ShotFromDirection, AController* InstigatedBy, AActor* DamageCauser, const FHitResult& HitInfo);

    const FTransform& GetActorTransform() const;
    FVector GetActorLocation() const;
    FRotator GetActorRotation() const;
    FQuat GetActorQuat() const;
    bool SetActorLocation(const FVector& NewLocation, bool bSweep = false, FHitResult* OutSweepHitResult = nullptr,
                          ETeleportType Teleport = ETeleportType::None);
    bool SetActorRotation(FRotator NewRotation, ETeleportType Teleport = ETeleportType::None);
    bool SetActorRotation(const FQuat& NewRotation, ETeleportType Teleport = ETeleportType::None);
    bool SetActorLocationAndRotation(FVector NewLocation, FRotator NewRotation, bool bSweep = false, FHitResult* OutSweepHitResult = nullptr,
                                     ETeleportType Teleport = ETeleportType::None);
    bool SetActorTransform(const FTransform& NewTransform, bool bSweep = false, FHitResult* OutSweepHitResult = nullptr,
                           ETeleportType Teleport = ETeleportType::None);
    void AddActorWorldOffset(FVector DeltaLocation, bool bSweep = false, FHitResult* OutSweepHitResult = nullptr, ETeleportType Teleport = ETeleportType::None);
    void AddActorWorldRotation(const FQuat& DeltaRotation, bool bSweep = false, FHitResult* OutSweepHitResult = nullptr,
                               ETeleportType Teleport = ETeleportType::None);
    void AddActorLocalOffset(FVector DeltaLocation, bool bSweep = false, FHitResult* OutSweepHitResult = nullptr, ETeleportType Teleport = ETeleportType::None);
    void AddActorLocalRotation(const FQuat& DeltaRotation, bool bSweep = false, FHitResult* OutSweepHitResult = nullptr,
                               ETeleportType Teleport = ETeleportType::None);
    void SetActorRelativeScale3D(FVector NewRelativeScale) {
        if (RootComponent != nullptr)
            RootComponent->SetRelativeScale3D(NewRelativeScale);
    }
    void SetActorRelativeLocation(FVector NewRelativeLocation, bool bSweep = false, FHitResult* OutSweepHitResult = nullptr,
                                  ETeleportType Teleport = ETeleportType::None);

    UFUNCTION(BlueprintCallable)
    FVector K2_GetActorLocation() const { return GetActorLocation(); }
    UFUNCTION(BlueprintCallable)
    FRotator K2_GetActorRotation() const { return GetActorRotation(); }
    UFUNCTION(BlueprintCallable)
    FTransform GetTransform() const { return GetActorTransform(); }
    UFUNCTION(BlueprintCallable)
    FVector GetActorForwardVector() const;
    UFUNCTION(BlueprintCallable)
    FVector GetActorRightVector() const;
    UFUNCTION(BlueprintCallable)
    FVector GetActorUpVector() const;
    UFUNCTION(BlueprintCallable)
    FVector GetActorScale3D() const;
    UFUNCTION(BlueprintCallable)
    void SetActorScale3D(FVector NewScale3D);
    UFUNCTION(BlueprintCallable)
    bool K2_SetActorLocation(FVector NewLocation, bool bSweep, FHitResult& SweepHitResult, bool bTeleport);
    UFUNCTION(BlueprintCallable)
    bool K2_SetActorRotation(FRotator NewRotation, bool bTeleportPhysics);
    UFUNCTION(BlueprintCallable)
    bool K2_SetActorLocationAndRotation(FVector NewLocation, FRotator NewRotation, bool bSweep, FHitResult& SweepHitResult, bool bTeleport);
    UFUNCTION(BlueprintCallable)
    bool K2_SetActorTransform(const FTransform& NewTransform, bool bSweep, FHitResult& SweepHitResult, bool bTeleport);
    UFUNCTION(BlueprintCallable)
    void K2_AddActorWorldOffset(FVector DeltaLocation, bool bSweep, FHitResult& SweepHitResult, bool bTeleport);
    UFUNCTION(BlueprintCallable)
    void K2_AddActorWorldRotation(FRotator DeltaRotation, bool bSweep, FHitResult& SweepHitResult, bool bTeleport);
    UFUNCTION(BlueprintCallable)
    void K2_AddActorLocalOffset(FVector DeltaLocation, bool bSweep, FHitResult& SweepHitResult, bool bTeleport);
    UFUNCTION(BlueprintCallable)
    void K2_AddActorLocalRotation(FRotator DeltaRotation, bool bSweep, FHitResult& SweepHitResult, bool bTeleport);
    UFUNCTION(BlueprintCallable)
    void K2_SetActorRelativeLocation(FVector NewRelativeLocation, bool bSweep, FHitResult& SweepHitResult, bool bTeleport);
    UFUNCTION(BlueprintCallable)
    bool K2_TeleportTo(FVector DestLocation, FRotator DestRotation);
    UFUNCTION(BlueprintCallable)
    float GetDistanceTo(AActor* OtherActor) const;
    UFUNCTION(BlueprintCallable)
    float GetSquaredDistanceTo(AActor* OtherActor) const;
    UFUNCTION(BlueprintCallable)
    float GetHorizontalDistanceTo(AActor* OtherActor) const;
    UFUNCTION(BlueprintCallable)
    float GetSquaredHorizontalDistanceTo(AActor* OtherActor) const;

    bool AttachToComponent(USceneComponent* Parent, const FAttachmentTransformRules& AttachmentRules, FName SocketName = FName());
    bool AttachToActor(AActor* ParentActor, const FAttachmentTransformRules& AttachmentRules, FName SocketName = FName());
    void DetachFromActor(const FDetachmentTransformRules& DetachmentRules);
    UFUNCTION(BlueprintCallable)
    bool K2_AttachToComponent(USceneComponent* Parent, FName SocketName, EAttachmentRule LocationRule, EAttachmentRule RotationRule, EAttachmentRule ScaleRule,
                              bool bWeldSimulatedBodies);
    UFUNCTION(BlueprintCallable)
    bool K2_AttachToActor(AActor* ParentActor, FName SocketName, EAttachmentRule LocationRule, EAttachmentRule RotationRule, EAttachmentRule ScaleRule,
                          bool bWeldSimulatedBodies);
    UFUNCTION(BlueprintCallable)
    void K2_DetachFromActor(EDetachmentRule LocationRule, EDetachmentRule RotationRule, EDetachmentRule ScaleRule);
    UFUNCTION(BlueprintCallable)
    AActor* GetAttachParentActor() const;
    UFUNCTION(BlueprintCallable)
    FName GetAttachParentSocketName() const;
    UFUNCTION(BlueprintCallable)
    void GetAttachedActors(TArray<AActor*>& OutActors, bool bResetArray, bool bRecursivelyIncludeAttachedActors) const;
    UFUNCTION(BlueprintCallable)
    AActor* GetParentActor() const { return nullptr; }

    bool IsHidden() const { return bHidden; }
    bool IsEditorOnly() const { return bIsEditorOnlyActor; }
    UFUNCTION(BlueprintCallable)
    virtual void SetActorHiddenInGame(bool bNewHidden);
    UFUNCTION(BlueprintCallable)
    bool GetHiddenInGame() const { return bHidden; }
    UFUNCTION(BlueprintCallable)
    void SetActorLocallyHidden(bool NewHidden, FName Tag);
    UFUNCTION(BlueprintCallable)
    bool GetLocallyHidden() const { return bLocallyHidden; }
    UFUNCTION(BlueprintCallable)
    void SetActorEnableCollision(bool bNewActorEnableCollision) { bActorEnableCollision = bNewActorEnableCollision; }
    UFUNCTION(BlueprintCallable)
    bool GetActorEnableCollision() const { return bActorEnableCollision; }
    UFUNCTION(BlueprintCallable)
    bool ActorHasTag(FName Tag) const { return Tag != FName() && Tags.Contains(Tag); }

    UFUNCTION(BlueprintCallable)
    AActor* GetOwner() const { return Owner; }
    virtual void SetOwner(AActor* NewOwner);
    UFUNCTION(BlueprintCallable)
    APawn* GetInstigator() const { return Instigator; }
    void SetInstigator(APawn* InInstigator) { Instigator = InInstigator; }
    UFUNCTION(BlueprintCallable)
    AController* GetInstigatorController() const;
    UFUNCTION(BlueprintCallable)
    bool HasAuthority() const { return Role == ROLE_Authority; }
    UFUNCTION(BlueprintCallable)
    TEnumAsByte<ENetRole> GetLocalRole() const { return Role; }
    TEnumAsByte<ENetRole> GetRemoteRole() const { return RemoteRole; }
    ENetMode GetNetMode() const;
    void ExchangeNetRoles(bool bRemoteOwned);
    UFUNCTION(BlueprintCallable)
    void FlushNetDormancy() {}
    UFUNCTION(BlueprintCallable)
    void SetReplicates(bool bInReplicates) { bReplicates = bInReplicates; }

    ULevel* GetLevel() const;
    const FString& GetSerializedActorLabel() const { return ActorLabel; }
    bool GetSerializedActorGuids(FGuid& OutActorGuid, FGuid& OutInstanceGuid) const;

protected:
    enum class EActorBeginPlayState : uint8 { HasNotBegunPlay, BeginningPlay, HasBegunPlay };
    virtual void BeginPlay();
    void ApplySpawnTransform(const FTransform& SpawnTransform, ESpawnActorScaleMethod TransformScaleMethod);

    //! The UE3 component that becomes the UE5 root component, from the scene components that the UE3 actor lists in Components.
    virtual USceneComponent* GetLegacyRootComponent(const TArray<USceneComponent*>& LegacyComponents) const;

    TArray<UActorComponent*> OwnedComponents;
    //! UE 4.3 saves its transient OwnedComponents property in blueprint class default objects and skips it on load.
    UPROPERTY(Transient, DuplicateTransient)
    TArray<TObjectPtr<UActorComponent>> OwnedComponents_DEPRECATED;
    FString ActorLabel;
    FGuid ActorGuid;
    FGuid ActorInstanceGuid;
    bool bHasSerializedActorGuids = false;
    EActorBeginPlayState ActorHasBegunPlay = EActorBeginPlayState::HasNotBegunPlay;
    bool bActorInitialized = false;
    bool bHasFinishedSpawning = false;
    bool bHasDeferredSpawnTransform = false;
    FTransform DeferredSpawnTransform;
    bool bActorWantsDestroyDuringBeginPlay = false;
    bool bRunningUserConstructionScript = false;
    double CreationTime = 0;

private:
    FTransform GetLegacyActorTransform(FArchive& Ar) const;
    void SerializeLegacyComponents(FArchive& Ar);
};

}
