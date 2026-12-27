#include "HomeModule.h"
#include "CFPlayerCharacter.h"
#include "Camera/CameraComponent.h"
#include "Engine/OverlapResult.h"
#include "CreatureCharacter.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"

TArray<FHomePart> AHomeModule::PlacementParts(EHomeModuleKind Kind)
{
    auto Result=Parts(Kind);
    // 预留整个转动范围的保守包围盒，不允许后来把设施建进活动空间。
    if(Kind==EHomeModuleKind::Door)Result.Add({FVector(0,110,125),FVector(119,119,125)});
    // 每级踏步上方留两米净空，放置时同时检查头顶；实体渲染仍只使用踏步本身。
    if(Kind==EHomeModuleKind::Stairs)
    {
        Result.Add({FVector(-175,0,100),FVector(25,100,100)});
        for(const auto& Step:Parts(Kind))Result.Add({Step.Center+FVector(0,0,Step.Extent.Z+100),FVector(Step.Extent.X,100,100)});
    }
    return Result;
}
FBox AHomeModule::DoorReservation(const FTransform& Transform)
{return FBox(FVector(-118,-8,1),FVector(118,228,249)).TransformBy(Transform.ToMatrixWithScale());}
AHomeModule* AHomeModule::TraceDoor(ACFPlayerCharacter* Hero)
{
    if(!IsValid(Hero) || !Hero->FirstPersonCamera)return nullptr;
    FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(HomeDoorSight),false,Hero);
    const FVector Start=Hero->FirstPersonCamera->GetComponentLocation();
    if(!Hero->GetWorld()->LineTraceSingleByChannel(Hit,Start,Start+Hero->FirstPersonCamera->GetForwardVector()*800,ECC_Visibility,Params))return nullptr;
    auto* Door=Cast<AHomeModule>(Hit.GetActor());
    return Door && Door->GetKind()==EHomeModuleKind::Door && !Door->bPreview && !Door->bStaged && !Door->bUnderConstruction?Door:nullptr;
}
namespace
{
// 只在拒绝操作后短时复核，门边清空即撤下旧警告，不抢占后来操作的反馈。
void WatchDoorNotice(TWeakObjectPtr<AHomeModule> Door,TWeakObjectPtr<ACFPlayerCharacter> Player,FString Notice,int32 Ticks)
{
    FTimerHandle Check;
    Player->GetWorldTimerManager().SetTimer(Check,[Door,Player,Notice,Ticks]()
    {
        if(!Player.IsValid() || Player->Feedback!=Notice)return;
        if(Door.IsValid() && Ticks>0)
        {
            FCollisionQueryParams Params(SCENE_QUERY_STAT(HomeDoorNotice),false,Door.Get());
            const auto Center=Door->GetActorTransform().TransformPosition(FVector(0,110,125));
            if(Door->GetWorld()->OverlapAnyTestByObjectType(Center,Door->GetActorQuat(),
                FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),FCollisionShape::MakeBox(FVector(118,118,124)),Params))
            {
                WatchDoorNotice(Door,Player,Notice,Ticks-1);
                return;
            }
        }
        Player->Feedback.Reset();
    },.4f,false);
}
}
bool AHomeModule::ToggleDoor(ACFPlayerCharacter* Hero)
{
    if(!HasAuthority() || !IsValid(Hero) || !Hero->HasAuthority() || Hero->Health<=0 || Hero->GetWorld()!=GetWorld() ||
        IsActorBeingDestroyed() || bPreview || bStaged || bUnderConstruction || !PersistentId.IsValid() || GetKind()!=EHomeModuleKind::Door ||
        (DoorState!=1 && DoorState!=2) || UGameplayStatics::IsGamePaused(this))return false;
    if(Hero->GetDistanceTo(this)>300 || TraceDoor(Hero)!=this)
    {Hero->Feedback=TEXT("开关门需要瞄准3米内可见的实体门");return false;}
    FCollisionQueryParams Params(SCENE_QUERY_STAT(HomeDoorSweep),false,this);
    const FVector Center=GetActorTransform().TransformPosition(FVector(0,110,125));
    TArray<FOverlapResult> Hits;
    if(GetWorld()->OverlapMultiByObjectType(Hits,Center,GetActorQuat(),FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),FCollisionShape::MakeBox(FVector(118,118,124)),Params))
    {
        if(Hits.ContainsByPredicate([Hero](const FOverlapResult& Hit){return Hit.GetActor()==Hero;}))
            Hero->Feedback=TEXT("你挡住了门扇，退开后再按E");
        else if(Hits.ContainsByPredicate([Hero](const FOverlapResult& Hit)
        {
            const auto* Pet=Cast<ACreatureCharacter>(Hit.GetActor());
            return Pet && Hero->GetController() && Pet->Tamer==Hero->GetController();
        }))
            Hero->Feedback=TEXT("伙伴还在门边，等它走开再按E");
        else Hero->Feedback=TEXT("门扇被挡住了，清空门边再按E");
        WatchDoorNotice(this,Hero,Hero->Feedback,9);
        return false;
    }
    DoorState=DoorState==1?2:1;
    // 首版瞬时切换实际实体姿态；移动网格沿用引擎导航脏区更新，不隐藏碰撞。
    OnConstruction(GetActorTransform());
    Hero->Feedback=DoorState==2?TEXT("门已打开，伙伴可实际通行"):TEXT("门已关闭，门扇保持真实阻挡");
    return true;
}
