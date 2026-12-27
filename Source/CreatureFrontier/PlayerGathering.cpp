#include "CFPlayerCharacter.h"
#include "ResourceNode.h"
#include "Camera/CameraComponent.h"
#include "BaseBuildingComponent.h"
#include "Kismet/GameplayStatics.h"
#include "CraftingCatalog.h"
#include "ResourceDefinition.h"
#include "InventoryComponent.h"
#include "ResearchComponent.h"

AResourceNode* ACFPlayerCharacter::TraceResource() const
{
    FHitResult Hit; FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerResource),false,this);
    const FVector Start=FirstPersonCamera->GetComponentLocation();
    GetWorld()->LineTraceSingleByChannel(Hit,Start,Start+FirstPersonCamera->GetForwardVector()*340,ECC_Visibility,Params);
    return Cast<AResourceNode>(Hit.GetActor());
}
void ACFPlayerCharacter::GatherAimedResource()
{
    if(!HasAuthority() || Health<=0 || UGameplayStatics::IsGamePaused(this) || IsBackpackOpen() || IsHelpVisible() || IsJournalOpen() || Building->IsActive()) return;
    if(auto* Node=TraceResource())
    {
        const bool NewSample=Node->Definition && Node->Definition->Discovery==EFrontierResearch::CrystalSample && !Research->Has(EFrontierResearch::CrystalSample);
        if(Node->TryHarvest(this,this)) Feedback=NewSample?Research->GetHint():TEXT("采集了1份")+UCraftingCatalog::ItemName(Node->Definition->OutputItem)+TEXT("，来自共享储量");
        else if(!Node->Definition || !Node->Definition->IsValidDefinition())Feedback=TEXT("资源暂不可用");
        else if(Node->Remaining<=0)Feedback=Node->GetStatus();
        else if(GetDistanceTo(Node)>300)Feedback=TEXT("请靠近资源，距离需在3米内");
        else if(!Node->CanReach(this,300))Feedback=TEXT("采集受阻，请侧移到资源旁再按住M");
        else if(Inventory->Count(Node->Definition->OutputItem)>=UInventoryComponent::StackLimit)
            Feedback=UCraftingCatalog::ItemName(Node->Definition->OutputItem)+TEXT("已满，先存入箱子或制作台");
        else if(Node->HarvestCooldown>0)Feedback=TEXT("资源正在恢复，保持瞄准并按住M");
        else Feedback=TEXT("未能采集，资源未扣除");
    }
    else Feedback=TEXT("瞄准3米内资源，按住M采集，松开停止");
}
