#include "TransportReach.h"
#include "WorkStation.h"
#include "EngineUtils.h"

FString TransportReach::Describe(UWorld* World,const FVector& Location)
{
    bool HasPost=false;
    for(TActorIterator<AWorkStation> It(World);It;++It)
    {
        if(It->IsActorBeingDestroyed() || It->RequiredSpecialty!=EWorkSpecialty::Transport)continue;
        HasPost=true;
        if(static_cast<float>(FVector::Dist(It->GetActorLocation(),Location))<=Radius)
            return TEXT("运输站直线10米内 | 仍需派工并留路");
    }
    return HasPost?TEXT("超出运输站直线10米 | 请靠近站点"):TEXT("附近无运输站 | 自动运送需建站派工");
}
