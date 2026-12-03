#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Component.h"
#include "Engine/Source/Runtime/Engine/Components/StaticMeshComponent.h"

#include "RocketLeagueComponents.generated.h"

namespace ue5parse::runtime {

//! The components of Rocket League that add nothing to the binary data of their UE3 base class.
UCLASS()
class UAntennaComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UParameterDispenser_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UActivateAnimSeriesComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UActionQueue_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UAkPlaySoundComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UAnimateParametersComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UApplyVelocityHitHandler_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UArenaSoundManager_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UAudioFieldSideComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UAudioMixStateComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UAudioParamsSuperSonicComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UAudioParamsSuperSonicReplayComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UAudioPriorityComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UAudioSlomoReplayComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UAudioSpectatorMixComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UAvatarDownloadMap : public UComponent { GENERATED_BODY() };
UCLASS()
class UBall_Breakout_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBallCamTarget_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBallLocationComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBallPossessionComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBallSlomoComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBallStaleTimerComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBallTrajectoryComponent_Mesh_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBallTrajectoryComponent_Spline_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBallTrajectoryComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBall_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UBTAction_Face : public UComponent { GENERATED_BODY() };
UCLASS()
class UBTComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UBTLockCollection : public UComponent { GENERATED_BODY() };
UCLASS()
class UBTMoveModifier_Boost : public UComponent { GENERATED_BODY() };
UCLASS()
class UCacheTimer_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UCameraAttachmentComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UCamera_GameEditor_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCameraStateBlender_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UCameraStateSelector_Priority_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCameraStateSelector_RandomSequence_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCamera_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCarComponent_AirControl_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCarMeshComponentBase_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCarMeshComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCarPreviewAnim_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCarPreviewMeshComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCarTrajectoryComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCarJointSpinner_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCanvasTextureComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UClientConnectionTracker_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCrowdSoundManagerBase_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UCrowdSoundManager_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UDemoExplosionHandler_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UDefaultHitHandler_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UDistributionFloatShakeParameter_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UDistributionFloatSpeed_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UDistributionVectorConstantCurveParticleParameter : public UComponent { GENERATED_BODY() };
UCLASS()
class UEndRoundComponent_KnockOut_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEndRoundComponent_Rugby_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEndRoundComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEndRoundComponent_TrainingEditor_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioBaseComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioBlowoffComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioREVComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioRevSimBoost_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioRevSimBoostLevel_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioRevSimGearManager_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioRevSimLimiter_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioRevSimResistance_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioRevSimReverse_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UEngineAudioRevSimVelocitySync_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UExplosionComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UExplosionPreviewer_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UFXActor_BallBreakout_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGoal_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGameEvent_FTE_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGameEvent_GodBall_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGameEventProductAssetCache_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGameEvent_Soccar_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGameInfo_GFxMenu_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGameMusicComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGameObserver_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGameServerPinger_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UGFxNameplatesManager_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGFxTourList_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UGroupComponent_ORS : public UComponent { GENERATED_BODY() };
UCLASS()
class UImpactEffectsComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UInterpComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class ULightBarComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class ULensFlareComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class ULocalPlayerAudioParamsComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UMapSelector_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UMenuSequencer_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UNameplateComponentCar_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UNameplateComponentMatinee_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UNameplateComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UNameplateMeshComponent_TA : public UStaticMeshComponent { GENERATED_BODY() };
UCLASS()
class UOnlineClubCache_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UOnlineLegalText_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UOnlineMessageComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UOnlineProductStore_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UOnlineResource_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UOtherPlayerProfile_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UOverlayMaterialsHitHandler_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UPartyMessageQueue_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UPitchTekDrawingComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UPostMatchCelebrationPreviewer_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UProductAssetCache_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UProductLoader_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UProductTransactions_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UPsyNetServiceSubscriptions_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UPsyNetWordFilter_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UParticleSystemComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UPointLightComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class URecentPlayers_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class URegionPinger_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UReservationBeacon_X : public UComponent { GENERATED_BODY() };
UCLASS()
class URetryDelayer_X : public UComponent { GENERATED_BODY() };
UCLASS()
class URocketPassBundleContainer_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class USampleHistory_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class USampleRecordSettings_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UServerPerformanceTracker_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UServerPlayerTracker_X : public UComponent { GENERATED_BODY() };
UCLASS()
class USkeletalMeshComponent_NoSlomo_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class USkeletalMeshComponent_SplitBody_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class USkeletalMeshComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class USkelControlBlendTargetComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class USimpleSpringComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class USkyLightVolumeComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class USpecialPickup_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class USphereCollisionShape_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UScriptedTextureComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UShopTabs_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UStatGraphSystem_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UStatGraph_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UShakeComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UTeamDemoAudioComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UTeamNameComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UTargetIndicator_TA : public UStaticMeshComponent { GENERATED_BODY() };
UCLASS()
class UThrottleShakeComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UThrottleStateComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UTickActorComponent_X : public UComponent { GENERATED_BODY() };
UCLASS()
class UUserSettingObserver_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UUserSettingObserverEventCache_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UVanityQuery_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UVehicleSim_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UWheelAssetGenerator_1Wheel_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UWheelAssetGenerator_4Wheels_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UWheelAssetGenerator_FrontWheels_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UWheelAssetGenerator_RightWheels_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UWheelAssetSettings_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UWheelSkelMeshMAT_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UWheelSpeedComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UWheel_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class URotateComponent_TA : public UComponent { GENERATED_BODY() };
UCLASS()
class UViralItemFXComponent_TA : public UComponent { GENERATED_BODY() };

}
