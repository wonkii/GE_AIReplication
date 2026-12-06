#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MoverSimulationTypes.h"
#include "RavsCore.h"
#include "RollbackAdaptiveSmoothingComponent.generated.h"
class UMoverComponent;
class USceneComponent;
class UCapsuleComponent;
UCLASS(ClassGroup=(Custom))
class GE_AIREPLICATION_API URollbackAdaptiveSmoothingComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 URollbackAdaptiveSmoothingComponent();
 void Configure(UMoverComponent* M,USceneComponent* Native,USceneComponent* Display,UCapsuleComponent* Root,int32 Mode);
 void SetIntent(const FVector& V){Intent=V;}
 virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 const Ravs::Output& GetOutput() const{return Core.out;}
 const Ravs::Settings& GetSettings() const{return Core.s;}
 int32 GetMode() const{return Core.s.mode;}
 bool WasBlocked() const{return bBlocked;}
 bool IsCameraCorrectionEligible() const{return Core.sinceRollback<=Core.s.gate || Core.out.limited || Core.out.deadlineHit || bBlocked;}
private:
 UFUNCTION() void OnRollback(const FMoverTimeStep& Step,const FMoverTimeStep& Invalidated);
 TWeakObjectPtr<UMoverComponent> Mover;
 TWeakObjectPtr<USceneComponent> NativeAnchor,DisplayAnchor;
 TWeakObjectPtr<UCapsuleComponent> Capsule;
 Ravs::Core Core;
 FVector Intent=FVector::ZeroVector;
 int32 PendingRollbacks=0;
 bool bBlocked=false;
};
