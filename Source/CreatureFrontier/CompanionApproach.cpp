#include "CompanionApproach.h"
#include "CreatureCharacter.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Components/CapsuleComponent.h"
#include "HomeModule.h"
#include "ResourceNode.h"
bool FindCompanionApproach(ACreatureCharacter* Pet,AActor* Target,FVector& Out)
{
    if(!IsValid(Pet) || !IsValid(Target) || Pet->GetWorld()!=Target->GetWorld())return false;
    auto* World=Pet->GetWorld();auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);double Best=DBL_MAX;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CompanionApproach),false,Pet);const auto* Shape=Pet->GetCapsuleComponent();
    const auto* Site=Cast<AHomeModule>(Target);const bool Construction=Site && Site->bUnderConstruction;
    const bool Gathering=Target->IsA<AResourceNode>();
    const auto Anchor=Construction?Site->ConstructionAnchor():Target->GetActorLocation();
    const double Radius=Construction && Site->GetKind()==EHomeModuleKind::Floor && !Site->FloorId.IsValid()?270:170;
    for(int32 Index=0;Nav && Index<8;++Index)
    {
        const auto Candidate=Anchor+FVector(FMath::Cos(Index*PI/4)*Radius,FMath::Sin(Index*PI/4)*Radius,0);FNavLocation Floor;
        if(!Nav->ProjectPointToNavigation(Candidate,Floor,FVector(35,35,80)))continue;
        const auto Center=Floor.Location+FVector(0,0,Shape->GetScaledCapsuleHalfHeight());FHitResult Hit;
        if(Construction && !Site->ClearsCompletedPawn(Pet,Center))continue;
        const auto Point=Construction?Site->ConstructionPoint(Center):Target->GetActorLocation();
        if(FVector::Dist(Center,Point)>210 || World->OverlapBlockingTestByChannel(Center,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Shape->GetScaledCapsuleRadius()-1,Shape->GetScaledCapsuleHalfHeight()-1),Query))continue;
        // 采集必须看见资源本身，不能用制作台交货时的抬高射线替代。
        const FVector Sight=Gathering?Point:Point+FVector(0,0,40);
        if(World->LineTraceSingleByChannel(Hit,Center,Sight,ECC_Visibility,Query) && Hit.GetActor()!=Target)continue;
        if(Gathering && FVector::Dist2D(Pet->GetActorLocation(),Center)<30)continue;
        const auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(World,Pet->GetActorLocation(),Floor.Location,Pet);
        if(!Path || !Path->IsValid() || Path->IsPartial())continue;
        if(Path->GetPathLength()<Best){Best=Path->GetPathLength();Out=Floor.Location;}
    }
    return Best<DBL_MAX;
}
