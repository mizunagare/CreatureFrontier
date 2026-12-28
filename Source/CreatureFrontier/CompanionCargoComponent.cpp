#include "CompanionCargoComponent.h"
#include "CompanionApproach.h"
#include "CreatureCharacter.h"
#include "CFPlayerCharacter.h"
#include "HomeModule.h"
#include "WorkStation.h"
#include "ResourceNode.h"
#include "InventoryComponent.h"
#include "CraftingCatalog.h"
#include "FrontierSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Components/CapsuleComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

int32 UCompanionCargoComponent::Count() const
{
    const auto* Pet=Cast<ACreatureCharacter>(GetOwner()); int32 Total=0;
    if(Pet) for(const auto& Entry:Pet->CargoInventory->GetStacks()) Total+=Entry.Value;
    return Total;
}
AHomeModule* UCompanionCargoComponent::GetTarget() const
{ return Cast<AHomeModule>(GetDestination()); }
AActor* UCompanionCargoComponent::GetDestination() const
{
    auto* Target=Destination.Get();
    if(!IsValid(Target) || Target->IsActorBeingDestroyed())return nullptr;
    if(const auto* Crate=Cast<AHomeModule>(Target))
        return !Crate->bPreview && !Crate->bStaged && Crate->GetKind()==EHomeModuleKind::Storage && Crate->PersistentId.IsValid()?Target:nullptr;
    if(const auto* Workshop=Cast<AWorkStation>(Target))
        return Workshop->bPlayerBuilt && Workshop->PersistentId.IsValid() && Workshop->RequiredSpecialty==EWorkSpecialty::Crafting?Target:nullptr;
    return nullptr;
}
bool UCompanionCargoComponent::Assign(AHomeModule* Crate,ACFPlayerCharacter* Hero)
{
    if(!IsValid(Crate) || Crate->bPreview || Crate->bStaged || Crate->GetKind()!=EHomeModuleKind::Storage || !Crate->PersistentId.IsValid())return false;
    return AssignDestination(Crate,Hero);
}
bool UCompanionCargoComponent::AssignWorkshop(AWorkStation* Workshop,ACFPlayerCharacter* Hero)
{
    if(!IsValid(Workshop) || !Workshop->bPlayerBuilt || !Workshop->PersistentId.IsValid() || Workshop->RequiredSpecialty!=EWorkSpecialty::Crafting)return false;
    return AssignDestination(Workshop,Hero);
}
bool UCompanionCargoComponent::AssignDestination(AActor* Crate,ACFPlayerCharacter* Hero)
{
    auto* Pet=Cast<ACreatureCharacter>(GetOwner());
    if(IsPickup() || !Pet || !Pet->HasAuthority() || Pet->Health<=0 || !Hero || Hero->Health<=0 || Pet->Tamer!=Hero->GetController() || Pet->Disposition!=ECreatureDisposition::Tamed ||
        UGameplayStatics::IsGamePaused(this) || !Pet->GetFieldResource() || Pet->CarriedFood>0 || Pet->CarriedSeeds>0 ||
        (Pet->Activity!=ECreatureActivity::Work && !(Pet->Activity==ECreatureActivity::Rest && Pet->bResumeWorkAfterRest)) ||
        !IsValid(Crate) || Crate->IsActorBeingDestroyed() || Crate->GetWorld()!=GetWorld()) return false;
    // 玩家通过八米可见性射线选择目标；之后可以远离这个明确选定的
    // 接收设施，再下达资源任务。
    Pet->ResetGathering(); Pet->StopNavigation();
    Destination=Crate; bOrdered=true; bReturning=Count()>0; Expires=0; Retry=0; bFull=false; return true;
}
void UCompanionCargoComponent::CancelOrder()
{
    PickupLimit=0;PickupRecipe=NAME_None;PickupSiteId.Invalidate();PickupFarm.Reset();Destination.Reset();
    bOrdered=false;bReturning=false;bFull=false;Expires=0;Retry=0;
}
bool UCompanionCargoComponent::ValidateOrder()
{
    auto* Pet=Cast<ACreatureCharacter>(GetOwner());
    if(HasFarmShift() && !ReturnFarm())
    {
        EndPickup();
        if(Pet && Pet->Tamer)
            if(auto* Hero=Cast<ACFPlayerCharacter>(Pet->Tamer->GetPawn()))
                Hero->Feedback=Count()?TEXT("原农圃失效，农工改为跟随，Z取回已采材料"):TEXT("原农圃失效，农工已停止补料并跟随");
        return false;
    }
    if(!bOrdered || (GetDestination() && Pet && IsValid(Pet->GetFieldResource()) && !Pet->GetFieldResource()->IsActorBeingDestroyed())) return true;
    if(Pet) { Pet->StopNavigation(); Pet->SetActivity(ECreatureActivity::Follow); Pet->bResumeWorkAfterRest=false; }
    CancelOrder(); return false;
}
bool UCompanionCargoComponent::CanReceive(EFrontierItem Item) const
{
    const auto* Pet=Cast<ACreatureCharacter>(GetOwner());
    return Pet && bOrdered && GetDestination() && !bReturning && Pet->CarriedFood==0 && Pet->CarriedSeeds==0 && Count()<Capacity &&
        IsGatheredResource(Item) && (!IsPickup() || Count()<PickupDemand());
}
bool UCompanionCargoComponent::Receive(EFrontierItem Item)
{
    auto* Pet=Cast<ACreatureCharacter>(GetOwner()); return CanReceive(Item) && Pet->CargoInventory->AddItem(Item,1);
}
bool UCompanionCargoComponent::TickDelivery(float DeltaSeconds,ACFPlayerCharacter* Hero)
{
    auto* Pet=Cast<ACreatureCharacter>(GetOwner()); auto* Crate=GetDestination();
    if(!bOrdered || !Pet || !Crate || !Hero || Hero->Health<=0 || UGameplayStatics::IsGamePaused(this)) return false;
    const auto* Node=Pet->GetFieldResource();
    const int32 Demand=IsPickup()?PickupDemand():Capacity;
    if(IsPickup() && (!Demand || (!Count() && (!Node || Node->Remaining<=0))))
    {
        const bool ReturningToFarm=FinishSupply();
        Hero->Feedback=ReturningToFarm?TEXT("本趟无需再采，农工正回原农圃"):
            Count()?TEXT("已停止备料，靠近伙伴按Z取回资源"):
            Demand?TEXT("资源采空，伙伴恢复跟随"):TEXT("无需再备料，伙伴恢复跟随");
        return true;
    }
    if(Count()==0) { bReturning=false; bFull=false; Expires=0; Retry=0; return false; }
    if(!bReturning && Count()<Demand && Node && Node->Remaining>0) return false;
    Pet->bGatheringActive=false;
    bReturning=true;
    Retry=FMath::Max(0.f,Retry-DeltaSeconds);
    UInventoryComponent* Inventory=nullptr;
    TMap<EFrontierItem,int32> Items;
    if(Retry<=0)bFull=false;
    if(Retry<=0 && Pet->GetDistanceTo(Crate)<=220)
    {
        FHitResult Hit; FCollisionQueryParams Params(SCENE_QUERY_STAT(CargoUnload),false,Pet);
        if(!GetWorld()->LineTraceSingleByChannel(Hit,Pet->GetActorLocation(),Crate->GetActorLocation()+FVector(0,0,40),ECC_Visibility,Params) || Hit.GetActor()==Crate)
        {
            auto* Box=Cast<AHomeModule>(Crate);
            Inventory=Box?Box->StorageInventory.Get():Cast<AWorkStation>(Crate)->CraftInventory.Get();
            Pet->StopNavigation(); Expires=0;
            for(const auto& Entry:Pet->CargoInventory->GetStacks()) if(Entry.Value>0)
            {
                const int32 ToMove=FMath::Min(Entry.Value,Demand);
                Items.Add(Entry.Key,ToMove);
                if(ToMove>UInventoryComponent::StackLimit-Inventory->Count(Entry.Key))bFull=true;
            }
            if(bFull)Retry=2;
        }
    }
    // 只免去到站后整批装不下的等待消耗，交付、寻路与路径重试仍按原规则计费。
    if(!bFull)Pet->Stamina=FMath::Max(0.f,Pet->Stamina-DeltaSeconds*1.5f);
    if(Pet->Stamina<=0) { Pet->bResumeWorkAfterRest=true; Pet->SetActivity(ECreatureActivity::Rest); Pet->StopNavigation(); return true; }
    if(Retry>0) { Pet->StopNavigation(); return true; }
    if(Inventory)
    {
        if(Pet->CargoInventory->TransferTo(Inventory,Items))
        {
            if(IsPickup())
            {
                const bool Build=PickupSiteId.IsValid();
                const bool ReturningToFarm=FinishSupply();
                Hero->Feedback=ReturningToFarm?TEXT("建材已交到原台，农工正回原农圃\n施工伙伴会来领料"):
                    Count()?TEXT("已按缺口交料，Z取回多余资源"):
                    Build?TEXT("建材已送到原台，采集伙伴恢复跟随\n施工伙伴会来领料，缺料可再派一趟"):
                    TEXT("本趟已交料，伙伴恢复跟随\n原台按E派工，其他原料请另备");
            }
            else { bReturning=false;bFull=false;Hero->Feedback=TEXT("伙伴已把携带批次送入收货库存，不重复获得工作经验"); }
        }
        else { Retry=2; }
        return true;
    }
    if(Expires==0) Expires=GetWorld()->GetTimeSeconds()+8;
    if(GetWorld()->GetTimeSeconds()>Expires) { Expires=0; Retry=2; Pet->StopNavigation(); return true; }
    const double Now=GetWorld()->GetTimeSeconds();if(Now<Pet->NextNavigationUpdate)return true;
    FVector Best=FVector::ZeroVector;const bool Found=FindCompanionApproach(Pet,Crate,Best);
    if(Found)
    {
        if(FParse::Param(FCommandLine::Get(),TEXT("CFHomeExpansionTest")))UE_LOG(LogTemp,Display,TEXT("CF_CARGO_APPROACH complete=1 goal=%s"),*Best.ToString());
        Pet->NavigateTo(Best,15);
    }
    else{Pet->StopNavigation();Pet->NextNavigationUpdate=Now+.4;}
    return true;
}
bool UCompanionCargoComponent::Recover(ACFPlayerCharacter* Hero)
{
    auto* Pet=Cast<ACreatureCharacter>(GetOwner());
    if(!Pet || !Hero || Hero->Health<=0 || UGameplayStatics::IsGamePaused(this) || !Pet->HasAuthority() || Pet->Tamer!=Hero->GetController() ||
        Pet->Disposition!=ECreatureDisposition::Tamed || Hero->GetDistanceTo(Pet)>600 || Count()==0) return false;
    FHitResult Hit; FCollisionQueryParams Params(SCENE_QUERY_STAT(CargoRecover),false,Hero);
    if(GetWorld()->LineTraceSingleByChannel(Hit,Hero->GetPawnViewLocation(),Pet->GetActorLocation(),ECC_Visibility,Params) && Hit.GetActor()!=Pet) return false;
    TMap<EFrontierItem,int32> Items;
    for(const auto& Entry:Pet->CargoInventory->GetStacks()) if(Entry.Value>0) Items.Add(Entry.Key,Entry.Value);
    if(!Pet->CargoInventory->TransferTo(Hero->Inventory,Items)) return false;
    if(IsPickup())EndPickup();
    bReturning=false; bFull=false; Expires=0; Retry=0; Hero->Feedback=TEXT("已取回携带资源，不额外生成物品或经验"); return true;
}
FString UCompanionCargoComponent::Status() const
{
    const auto* Pet=Cast<ACreatureCharacter>(GetOwner()); if(!Pet || (!bOrdered && Count()==0)) return FString();
    const auto* Hero=Pet->Tamer?Cast<ACFPlayerCharacter>(Pet->Tamer->GetPawn()):nullptr;
    const FString State=Pet->Health<=0?TEXT("已倒下，保留携带物"):Hero && Hero->Health<=0?TEXT("主人已倒下，携物暂停"):
        !bOrdered?TEXT("已保留，Z 取回"):Pet->Activity==ECreatureActivity::Rest?TEXT("携物休息中"):
        bFull?(GetTarget()?TEXT("箱子已满，保留当前批次"):TEXT("设施库存已满，保留当前批次")):Retry>0?TEXT("重试路径，保留当前批次"):bReturning?(GetTarget()?TEXT("正在运往储物箱"):TEXT("正在运往制作设施")):
        IsPickup() && !Pet->bGatheringActive?TEXT("前往采集点或受阻"):TEXT("正在采集批次");
    if(IsPickup())
    {
        const int32 Needed=PickupDemand();
        if(Count()>Needed)return FString::Printf(TEXT("本趟带%d份，只需交%d份 | %s"),Count(),Needed,*State);
        const TCHAR* Label=ReturnFarm()?TEXT("补料后回圃"):PickupSiteId.IsValid()?TEXT("工地补料"):TEXT("单趟备料");
        return FString::Printf(TEXT("%s %d/%d | %s"),Label,Count(),Needed,*State);
    }
    return FString::Printf(TEXT("携带 %d/%d | %s | %s"),Count(),Capacity,*State,*UCraftingCatalog::FormatItems(Pet->CargoInventory->GetStacks()));
}
void UCompanionCargoComponent::WriteSnapshot(FCreatureSaveRecord& Record) const
{
    const auto* Pet=Cast<ACreatureCharacter>(GetOwner()); if(!Pet) return;
    for(const auto& Entry:Pet->CargoInventory->GetStacks()) if(Entry.Value>0) Record.CargoItems.Add(Entry.Key,Entry.Value);
    if(!bOrdered) return;
    const auto* Target=GetDestination(); const auto* Source=Pet->GetFieldResource();
    if(!Target || !IsValid(Source) || Source->IsActorBeingDestroyed())
    {
        // 即使目标在本帧 AI 更新前被删除，快照也要规范记录失去目标的任务意图。
        Record.FieldResourceId.Invalidate(); Record.bResumeWorkAfterRest=false;
        Record.Activity=Record.Health>0?ECreatureActivity::Follow:ECreatureActivity::Rest; return;
    }
    if(const auto* Box=Cast<AHomeModule>(Target))Record.DeliveryCrateId=Box->PersistentId;
    else Record.DeliveryWorkshopId=Cast<AWorkStation>(Target)->PersistentId;
    Record.bReturningCargo=bReturning && Count()>0;
    Record.PickupRecipe=PickupRecipe;Record.PickupLimit=PickupLimit;Record.PickupSiteId=PickupSiteId;
    if(const auto* Farm=ReturnFarm())Record.PickupFarmId=Farm->PersistentId;
}
bool UCompanionCargoComponent::ValidateSnapshot(const FCreatureSaveRecord& Record,AHomeModule* Target,const FFacilitySaveRecord* Workshop)
{
    if(!UInventoryComponent::Validate(Record.CargoItems)) return false;
    int32 Total=0;
    for(const auto& Entry:Record.CargoItems)
    { if(!IsGatheredResource(Entry.Key)) return false; Total+=Entry.Value; }
    if(Total>Capacity || (Total>0 && (!Record.bOwned || Record.Disposition!=ECreatureDisposition::Tamed || Record.CarriedFood>0))) return false;
    const bool HasCrate=Record.DeliveryCrateId.IsValid(), HasWorkshop=Record.DeliveryWorkshopId.IsValid();
    if(HasCrate && HasWorkshop)return false;
    if(HasCrate && (!Target || Target->PersistentId!=Record.DeliveryCrateId || Target->GetKind()!=EHomeModuleKind::Storage))return false;
    if(HasWorkshop && (!Workshop || Workshop->Id!=Record.DeliveryWorkshopId || Workshop->Specialty!=EWorkSpecialty::Crafting))return false;
    if(Record.bReturningCargo && (Total==0 || (!HasCrate && !HasWorkshop))) return false;
    if((HasCrate || HasWorkshop) && (!Record.bOwned || Record.Health<=0 || Record.CarriedSeeds>0 || Record.ConstructionModuleId.IsValid() ||
        Record.Disposition!=ECreatureDisposition::Tamed || Record.CarriedFood>0 || !Record.FieldResourceId.IsValid() ||
        Record.WorkSiteId.IsValid() || !Record.WorkSiteName.IsNone() ||
        (Record.Activity!=ECreatureActivity::Work && !(Record.Activity==ECreatureActivity::Rest && Record.bResumeWorkAfterRest)))) return false;
    return true;
}
void UCompanionCargoComponent::RestoreSnapshot(const FCreatureSaveRecord& Record,AHomeModule* Target,AWorkStation* Workshop,AWorkStation* Farm)
{
    auto* Pet=Cast<ACreatureCharacter>(GetOwner()); Pet->CargoInventory->Restore(Record.CargoItems);
    Destination=Record.DeliveryWorkshopId.IsValid()?static_cast<AActor*>(Workshop):static_cast<AActor*>(Target);
    PickupLimit=Record.PickupLimit;PickupRecipe=Record.PickupRecipe;PickupSiteId=Record.PickupSiteId;
    PickupFarm=Farm;
    bOrdered=Record.DeliveryCrateId.IsValid() || Record.DeliveryWorkshopId.IsValid(); bReturning=Record.bReturningCargo; bFull=false; Expires=0; Retry=0;
}
