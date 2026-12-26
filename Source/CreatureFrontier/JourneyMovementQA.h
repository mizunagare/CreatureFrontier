#pragma once

#include "CoreMinimal.h"
#include "HomeScenario.h"
#include "CFPlayerCharacter.h"
#include "CreatureCharacter.h"
#include "InputRoutingQA.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "UnrealClient.h"

// 家园连续旅程共用真实输入、导航和位移检查；本类不直接设置角色位置。
struct FJourneyMovementQA
{
    UWorld* World=nullptr;
    ACFPlayerCharacter* Hero=nullptr;
    TWeakObjectPtr<ACreatureCharacter> Pet;
    TWeakObjectPtr<UHomeMovementProbe> Input;
    TArray<FVector> Route;
    FGuid PetId;
    FString Root;
    TSet<FString> Photos;
    bool Read=false,Preview=false;
    int32 Phase=-1,Point=0;
    double Deadline=0,At=0,ShotUntil=0,ProgressAt=0,LastTime=0,HeroTravel=0,PetTravel=0,NextDiagnostic=0;
    FVector LastH,LastP,VelocityH,VelocityP,Anchor;
    void Face(FVector Target)
    {const auto R=(Target-Hero->FirstPersonCamera->GetComponentLocation()).Rotation();Hero->SetActorRotation(FRotator(0,R.Yaw,0));Hero->GetController()->SetControlRotation(R);Hero->FirstPersonCamera->SetWorldRotation(R);}
    bool Photo(const TCHAR* Name,FVector Target)
    {if(!Preview || Photos.Contains(Name))return false;Photos.Add(Name);Face(Target);FScreenshotRequest::RequestScreenshot(Root/(FString(Name)+TEXT(".png")),false,false);ShotUntil=FPlatformTime::Seconds()+.2;return true;}
    bool Plan(FVector Goal,int32 Next)
    {
        auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);FNavLocation Ground;
        if(!Nav || !Nav->ProjectPointToNavigation(Goal,Ground,FVector(60,60,160)))return false;
        auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(World,Hero->GetActorLocation(),Ground.Location,Hero);
        if(!Path || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num()<2)return false;
        Route=Path->PathPoints;Point=1;Anchor=Hero->GetActorLocation();ProgressAt=World->GetTimeSeconds();Phase=Next;return CFInputQA::Press(Hero,EKeys::LeftShift);
    }
    int32 Move()
    {
        const auto Here=Hero->GetActorLocation();while(Point<Route.Num() && FVector::Dist2D(Here,Route[Point])<16)++Point;
        if(Point==Route.Num()){Input->Direction=FVector::ZeroVector;if(Hero->GetVelocity().Size2D()>3)return 0;CFInputQA::Release(Hero,EKeys::LeftShift);return 1;}
        const auto D=(Route[Point]-Here).GetSafeNormal2D();Input->Direction=D;Face(Here+D*500+FVector(0,0,64));
        if(FVector::Dist2D(Here,Anchor)>20){Anchor=Here;ProgressAt=World->GetTimeSeconds();}return World->GetTimeSeconds()-ProgressAt>5?-1:0;
    }
    bool Motion(const ACharacter* Pawn,FVector Before,FVector Velocity,double Delta) const
    {
        const auto* M=Pawn->GetCharacterMovement();const auto P=Pawn->GetActorLocation();
        return M && Delta>=0 && FMath::IsFinite(Delta) && !P.ContainsNaN() && Pawn->GetActorEnableCollision() && M->MovementMode!=MOVE_None &&
            FVector::Dist2D(Before,P)<=FMath::Max(static_cast<double>(M->GetMaxSpeed()),Velocity.Size2D())*Delta+3 &&
            FMath::Abs(P.Z-Before.Z)<=FMath::Max(FMath::Abs(Pawn->GetVelocity().Z),FMath::Abs(Velocity.Z))*Delta+.5*FMath::Abs(World->GetGravityZ())*Delta*Delta+M->MaxStepHeight+3;
    }
};
