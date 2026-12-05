#include "RollbackAdaptiveSmoothingComponent.h"
#include "MoverComponent.h"
#include "Components/SceneComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
namespace {
 TAutoConsoleVariable<float> CThreshold(TEXT("ravs.Threshold"),12.f,TEXT("Correction residual threshold cm"));
 TAutoConsoleVariable<float> COffset(TEXT("ravs.MaxOffset"),180.f,TEXT("Extra visual offset cap cm"));
 TAutoConsoleVariable<float> CGap(TEXT("ravs.MaxGap"),220.f,TEXT("Horizontal total gap target cm"));
 TAutoConsoleVariable<float> CTime(TEXT("ravs.TimeScale"),1.f,TEXT("Decay time multiplier"));
 TAutoConsoleVariable<float> CDeadline(TEXT("ravs.Deadline"),.65f,TEXT("Maximum continuous correction episode seconds"));
 TAutoConsoleVariable<float> CAccel(TEXT("ravs.Accel"),12000.f,TEXT("Correction acceleration cm/s2"));
 Ravs::V XY(FVector V){return {V.X,V.Y};}
}
URollbackAdaptiveSmoothingComponent::URollbackAdaptiveSmoothingComponent(){PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.bStartWithTickEnabled=false;PrimaryComponentTick.TickGroup=TG_PrePhysics;Core.s.mode=0;}
void URollbackAdaptiveSmoothingComponent::Configure(UMoverComponent* M,USceneComponent* Native,USceneComponent* Display,UCapsuleComponent* Root,int32 Mode){
 if(Mover.IsValid())Mover->OnPostSimulationRollback.RemoveDynamic(this,&URollbackAdaptiveSmoothingComponent::OnRollback);
 Mover=M;NativeAnchor=Native;DisplayAnchor=Display;Capsule=Root;PendingRollbacks=0;Core.reset();Core.s.mode=FMath::Clamp(Mode,0,6);
 Core.s.threshold=FMath::Clamp(CThreshold.GetValueOnGameThread(),1.f,100.f);Core.s.maxOffset=FMath::Clamp(COffset.GetValueOnGameThread(),1.f,500.f);Core.s.maxGap=FMath::Clamp(CGap.GetValueOnGameThread(),1.f,600.f);Core.s.timeScale=FMath::Clamp(CTime.GetValueOnGameThread(),.25f,3.f);Core.s.deadline=FMath::Clamp(CDeadline.GetValueOnGameThread(),.1f,1.f);Core.s.accel=FMath::Clamp(CAccel.GetValueOnGameThread(),100.f,50000.f);
 // R6: tuned full candidate from the two-repeat offline grid search.
 if(Core.s.mode==6){Core.s.timeScale=FMath::Clamp(Core.s.timeScale*1.25,.25,3.);Core.s.accel=FMath::Clamp(Core.s.accel*2.,100.,50000.);}
 if(Display)Display->SetRelativeLocation(FVector::ZeroVector);
 if(M&&Mode>0)M->OnPostSimulationRollback.AddUniqueDynamic(this,&URollbackAdaptiveSmoothingComponent::OnRollback);
 SetComponentTickEnabled(Mode>0);
}
void URollbackAdaptiveSmoothingComponent::OnRollback(const FMoverTimeStep&,const FMoverTimeStep&){++PendingRollbacks;}
void URollbackAdaptiveSmoothingComponent::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Fn){
 Super::TickComponent(Dt,Type,Fn); auto* P=Cast<APawn>(GetOwner());
 if(!P||!P->IsLocallyControlled()||P->GetLocalRole()!=ROLE_AutonomousProxy||!NativeAnchor.IsValid()||!DisplayAnchor.IsValid()||!Capsule.IsValid()){Core.reset();PendingRollbacks=0;if(DisplayAnchor.IsValid())DisplayAnchor->SetRelativeLocation(FVector::ZeroVector);return;}
 const FVector N=NativeAnchor->GetComponentLocation(), R=Capsule->GetComponentLocation();
 const auto O=Core.step({XY(N),XY(R),XY(P->GetVelocity()),XY(Intent),Dt,PendingRollbacks});PendingRollbacks=0;
 FVector Offset(O.offset.x,O.offset.y,0); bBlocked=false;
 // Presentation safety: sweep a conservative sphere at capsule centre towards the display position.
 // Spring arm keeps its existing camera collision test; never moves the capsule or changes hit tests.
 if(Core.s.mode>=5 && !Offset.IsNearlyZero()){
  FVector Gap(N.X-R.X,N.Y-R.Y,0), End=Gap+Offset; FHitResult Hit;
  FCollisionQueryParams Params(SCENE_QUERY_STAT(RavsVisualSafety),false,P);
  if(GetWorld()->SweepSingleByProfile(Hit,R,R+End,FQuat::Identity,Capsule->GetCollisionProfileName(),FCollisionShape::MakeSphere(Capsule->GetScaledCapsuleRadius()*.8f),Params)){
   // Fail closed: drop added offset; native presentation may still be separated.
   Offset=FVector::ZeroVector;Core.constrain({});bBlocked=true;
  }
 }
 DisplayAnchor->SetWorldLocation(N+Offset);
}
void URollbackAdaptiveSmoothingComponent::EndPlay(const EEndPlayReason::Type Reason){if(Mover.IsValid())Mover->OnPostSimulationRollback.RemoveDynamic(this,&URollbackAdaptiveSmoothingComponent::OnRollback);Super::EndPlay(Reason);}
