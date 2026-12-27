#include "HomeBuildingComponent.h"
#include "ConstructionSupply.h"
#include "CreatureCharacter.h"
#include "CompanionConstructionComponent.h"
#include "CompanionCargoComponent.h"
#include "HomeModule.h"
#include "HomeLayout.h"
#include "CFPlayerCharacter.h"
#include "WorkStation.h"
#include "ResourceNode.h"
#include "Engine/OverlapResult.h"
#include "InventoryComponent.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Components/StaticMeshComponent.h"
#include "ResearchComponent.h"
#include "CraftingCatalog.h"
#include "Components/CapsuleComponent.h"
#include "PlayerPaceComponent.h"
#include "GameFramework/PlayerController.h"

namespace
{
// 同一格可能同时压到棚柱、固定工作台和路过的角色。优先说明不能靠等候清空的障碍。
FString PlacementObstacle(const TArray<FOverlapResult>& Hits,const ACFPlayerCharacter* Hero)
{
    bool Station=false,Resource=false,Scenery=false,Self=false;
    for(const auto& Hit:Hits)
    {
        const auto* Actor=Hit.GetActor();
        if(const auto* Bench=Cast<AWorkStation>(Actor))
        {
            if(!Bench->bPlayerBuilt)return TEXT("与固定工作台重叠，请换个位置");
            Station=true;
        }
        else if(Actor==Hero)Self=true;
        else if(Actor && Actor->IsA<AResourceNode>())Resource=true;
        else if(!Actor || !Actor->IsA<APawn>())Scenery=true;
    }
    if(Resource)return TEXT("与资源点重叠，请换个位置");
    if(Scenery)return TEXT("与地形或场景物件重叠，请换个位置");
    if(Station)return TEXT("与自建设施重叠，请移开设施或换位");
    if(Self)return TEXT("你站在建造范围内，请先退开");
    return TEXT("有生物占位，请等它离开再建造");
}

// 直接改装和先派工都要给门扇留出活动区。排单后仍按真实门框通行，完工时再全面复核。
FString DoorObstacle(ACFPlayerCharacter* Hero,const FTransform& Transform,const FCollisionQueryParams& Params)
{
    const auto Reserved=AHomeModule::DoorReservation(Transform);
    TArray<FOverlapResult> Hits;
    if(!Hero->GetWorld()->OverlapMultiByObjectType(Hits,Reserved.GetCenter(),FQuat::Identity,
        FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),FCollisionShape::MakeBox(Reserved.GetExtent()),Params))return {};
    for(const auto& Hit:Hits)
        if(const auto* Bench=Cast<AWorkStation>(Hit.GetActor());
            Bench && Bench->bPlayerBuilt && Bench->RequiredSpecialty==EWorkSpecialty::Crafting)
            return TEXT("制作台挡住门扇，未扣料\n按8切回设施，瞄准台子按Insert搬迁");
    return TEXT("门扇需要留出空间，未扣料\n")+PlacementObstacle(Hits,Hero);
}

FHomeModuleRecord Candidate(UHomeModuleDefinition* Definition,const FTransform& Transform,FGuid FloorId)
{
    FHomeModuleRecord Record; Record.Id=FGuid::NewGuid(); Record.Definition=Definition; Record.Transform=Transform; Record.FloorId=FloorId; Record.PaidMaterials=Definition?Definition->MaterialCost:0; if(Definition) {Record.PaidExtraItems=Definition->ExtraCosts;Record.DoorState=Definition->Kind==EHomeModuleKind::Door?1:0;} return Record;
}
}
void UHomeBuildingComponent::StartPreview()
{
    Cancel();
    const FTransform Transform;
    Preview=GetWorld()->SpawnActorDeferred<AHomeModule>(AHomeModule::StaticClass(),Transform,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(Preview) { Preview->bPreview=true; Preview->Definition=UHomeModuleDefinition::LoadDefault(Selected); Preview->FinishSpawning(Transform); }
    UpdatePreview();
}
void UHomeBuildingComponent::Cancel() { PendingReplacement.Reset(); if(IsValid(Preview)) Preview->Destroy(); Preview=nullptr; bValid=false; }
void UHomeBuildingComponent::EndPlay(const EEndPlayReason::Type Reason) { Cancel(); Super::EndPlay(Reason); }
void UHomeBuildingComponent::Cycle()
{
    Selected=static_cast<EHomeModuleKind>((static_cast<int32>(Selected)+1)%static_cast<int32>(EHomeModuleKind::Count)); StartPreview();
}
void UHomeBuildingComponent::Rotate() { PendingReplacement.Reset(); YawStep=(YawStep+1)%4; UpdatePreview(); }
bool UHomeBuildingComponent::ValidatePlacement(const FTransform& Transform,FGuid FloorId,FString& Reason,bool Plan,const AHomeModule* Completing) const
{
    const auto* Hero=Cast<ACFPlayerCharacter>(GetOwner()); auto* Definition=UHomeModuleDefinition::LoadDefault(Selected);
    if(!Hero || !Hero->HasAuthority() || Hero->Health<=0 || UGameplayStatics::IsGamePaused(this)) { Reason=TEXT("需要玩家存活且世界未暂停"); return false; }
    if(!Definition || !Definition->IsValidDefinition()){Reason=TEXT("模块定义不可用");return false;}
    if(Plan && !AHomeModule::SupportsConstruction(Selected))
    {Reason=TEXT("伙伴施工支持地板、屋顶、楼梯、墙类和栅栏；其他模块松开右Shift直接建造");return false;}
    if(!Hero->Research->Has(Definition->RequiredResearch)) { Reason=TEXT("尚未解锁，请在基地研究实际采集的水晶样本"); return false; }
    for(const auto& Cost:Definition->ExtraCosts) if(Hero->Inventory->Count(Cost.Key)<Cost.Value) { Reason=TEXT("需要")+UCraftingCatalog::FormatItems(Definition->ExtraCosts); return false; }
    if(!Plan)
    {
        const int32 Missing=Definition->MaterialCost-Hero->Inventory->Count(EFrontierItem::Material);
        if(Missing>0)
        {
            Reason=FString::Printf(TEXT("背包还差%d份材料"),Missing);
            if(AHomeModule::SupportsConstruction(Selected))Reason+=TEXT("，按住右Shift规划工地");
            return false;
        }
    }
    if(!Completing && FVector::Dist(Hero->GetActorLocation(),Transform.GetLocation())>800) { Reason=TEXT("距离过远（限8米）"); return false; }
    auto Layout=HomeLayout::Collect(GetWorld());if(Completing)Layout.RemoveAll([Completing](const FHomeModuleRecord& R){return R.Id==Completing->PersistentId;});
    auto Proposed=Candidate(Definition,Transform,FloorId);
    // 规划与保存使用同一待建记录，门扇／楼梯预留空间也必须看到实际脚手架。
    if(Plan && !Completing){Proposed.bUnderConstruction=true;Proposed.PaidMaterials=0;}
    Layout.Add(Proposed);
    if(!HomeLayout::Validate(Layout,Reason)) return false;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(HomePlacement),false);
    // 规范吸附点允许地板与墙接触，以及垂直转角连接。
    // 其他碰撞仍然生效，尤其是角色、设施及预设掩体。
    for(TActorIterator<AHomeModule> It(GetWorld());It;++It) Params.AddIgnoredActor(*It);
    const auto Objects=FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects);
    auto Geometry=AHomeModule::PlacementParts(Selected);
    if(Plan && !Completing)Geometry.Append(AHomeModule::ConstructionParts(Selected,FloorId.IsValid()));
    TArray<FOverlapResult> Hits;
    for(const auto& Part:Geometry)
    {
        const FVector Position=Transform.GetLocation()+Transform.GetRotation().RotateVector(Part.Center);
        if(GetWorld()->OverlapMultiByObjectType(Hits,Position,Transform.GetRotation(),Objects,FCollisionShape::MakeBox(Part.Extent-FVector(1)),Params))
        {
            Reason=Completing && Selected==EHomeModuleKind::Door &&
                Hits.ContainsByPredicate([Hero](const auto& Hit){return Hit.GetActor()==Hero;})?
                TEXT("你挡住了门扇，退开后自动装门"):PlacementObstacle(Hits,Hero);
            return false;
        }
    }
    if(!HomeLayout::ValidateTerrain(GetWorld(),Proposed,Reason)) return false;
    Reason=Plan && !Completing?TEXT("可以建造：左键放施工架，暂不扣料"):TEXT("可以建造，支撑有效且空间畅通");
    return true;
}
AHomeModule* UHomeBuildingComponent::BuildAt(const FTransform& Transform,FGuid FloorId)
{
    auto* Hero=Cast<ACFPlayerCharacter>(GetOwner()); FString Reason;
    if(!ValidatePlacement(Transform,FloorId,Reason)) { if(Hero) Hero->Feedback=Reason; return nullptr; }
    auto* Definition=UHomeModuleDefinition::LoadDefault(Selected);
    auto* Module=GetWorld()->SpawnActorDeferred<AHomeModule>(AHomeModule::StaticClass(),Transform,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Module) return nullptr;
    Module->Definition=Definition; Module->PersistentId=FGuid::NewGuid(); Module->FloorId=FloorId; Module->PaidMaterials=Definition->MaterialCost; Module->DoorState=Selected==EHomeModuleKind::Door?1:0; Module->FinishSpawning(Transform);
    Module->PaidExtraItems=Definition->ExtraCosts;
    auto Costs=Definition->ExtraCosts; Costs.Add(EFrontierItem::Material,Definition->MaterialCost);
    if(!Hero->Inventory->Transact(Costs,{})) { Module->Destroy(); return nullptr; }
    Hero->Feedback=TEXT("房屋模块已建造 | X 拆除 | 移除最后支撑前请先拆屋顶"); return Module;
}
AHomeModule* UHomeBuildingComponent::QueueAt(const FTransform& Transform,FGuid FloorId)
{
    auto* Hero=Cast<ACFPlayerCharacter>(GetOwner());FString Reason;
    if(!AHomeModule::SupportsConstruction(Selected))
    {if(Hero)Hero->Feedback=TEXT("伙伴施工支持地板、屋顶、楼梯、木墙、开放窗墙、木门、门框和栅栏；其他模块仍直接建造");return nullptr;}
    if(!ValidatePlacement(Transform,FloorId,Reason,true)){if(Hero)Hero->Feedback=Reason;return nullptr;}
    auto* Module=GetWorld()->SpawnActorDeferred<AHomeModule>(AHomeModule::StaticClass(),Transform,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Module)return nullptr;Module->Definition=UHomeModuleDefinition::LoadDefault(Selected);Module->PersistentId=FGuid::NewGuid();Module->FloorId=FloorId;Module->bUnderConstruction=true;Module->DoorState=Selected==EHomeModuleKind::Door?1:0;Module->FinishSpawning(Transform);
    Hero->Feedback=Hero->GetConstructionSupply()?TEXT("已放施工架，退出建造后瞄准工地按E派工"):
        TEXT("已放施工架，未扣料。退出后V选箱或制作台，工地E派工");
    return Module;
}
bool UHomeBuildingComponent::CompleteConstruction(AHomeModule* Module,FString* WaitReason)
{
    if(WaitReason)WaitReason->Reset();
    if(!IsValid(Module) || !Module->bUnderConstruction || Module->bPreview || Module->bStaged || Module->GetWorld()!=GetWorld() || !Module->Definition ||
        Module->ConstructionWork<6 || Module->StorageInventory->Count(EFrontierItem::Material)!=Module->Definition->MaterialCost)return false;
    TGuardValue<EHomeModuleKind> Guard(Selected,Module->GetKind());FString Reason;
    if(!ValidatePlacement(Module->GetActorTransform(),Module->FloorId,Reason,true,Module))
    {
        if(WaitReason)*WaitReason=Reason;
        else if(auto* Hero=Cast<ACFPlayerCharacter>(GetOwner()))Hero->Feedback=TEXT("施工暂不能完工：")+Reason;
        return false;
    }
    auto* Hero=CastChecked<ACFPlayerCharacter>(GetOwner());const auto Before=Hero->Inventory->GetStacks();
    const int32 Refund=Module->ConstructionOriginalDefinition?Module->PaidMaterials/2:0;
    if(Module->ConstructionOriginalDefinition && !Hero->Inventory->GrantItems({{EFrontierItem::Material,Refund}}))
    {
        if(WaitReason)
        {
            const int32 Short=Refund-(UInventoryComponent::StackLimit-Hero->Inventory->Count(EFrontierItem::Material));
            *WaitReason=FString::Printf(TEXT("退料%d份，背包还需腾出%d份材料空间"),Refund,Short);
        }
        else Hero->Feedback=TEXT("改建暂不能完工：请腾出背包接收旧墙一半材料，工地材料和旧墙均保留");
        return false;
    }
    if(!Module->StorageInventory->Consume(EFrontierItem::Material,Module->Definition->MaterialCost)){Hero->Inventory->Restore(Before);return false;}
    Module->ConstructionOriginalDefinition=nullptr;
    Module->PaidMaterials=Module->Definition->MaterialCost;Module->bUnderConstruction=false;Module->ConstructionWork=0;Module->ClearConstructionSource();Module->OnConstruction(Module->GetActorTransform());
    Hero->Feedback=FString::Printf(TEXT("%s已完工，消耗%d份材料"),*Module->Definition->DisplayName.ToString(),Module->PaidMaterials);
    if(Refund>0)Hero->Feedback+=Module->GetKind()==EHomeModuleKind::Door?
        FString::Printf(TEXT("\n门框退料%d份，瞄准木门按E开关"),Refund):
        FString::Printf(TEXT("\n旧墙退料%d份，已放入背包"),Refund);
    return true;
}
bool UHomeBuildingComponent::Dismantle(AHomeModule* Module)
{
    auto* Hero=Cast<ACFPlayerCharacter>(GetOwner());
    if(!Hero || !Hero->HasAuthority() || Hero->Health<=0 || UGameplayStatics::IsGamePaused(this) || !IsValid(Module) || Module->IsActorBeingDestroyed() || Module->bPreview || !Module->Definition || Hero->GetDistanceTo(Module)>600) return false;
    if(Module->bUnderConstruction)
    {
        const int32 Supplied=Module->StorageInventory->Count(EFrontierItem::Material);
        if(Supplied>0 && !Module->StorageInventory->TransferTo(Hero->Inventory,{{EFrontierItem::Material,Supplied}})){Hero->Feedback=TEXT("请腾出背包空间接收全部已交施工材料");return false;}
        // 退款成功才结束这处任务，不能让下一帧把主动取消误报成工作目标丢失。
        int32 InTransit=0;
        // 撤销工人时会联动结束补料，先记录另一位伙伴已经采到的实物。
        if(Module->PersistentId.IsValid())
            for(TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
                if(It->Cargo->PickupSite()==Module->PersistentId)InTransit+=It->CargoInventory->Count(EFrontierItem::Material);
        for(TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
        {
            if(It->Construction->GetSite()!=Module)continue;
            InTransit+=It->CargoInventory->Count(EFrontierItem::Material);
            It->Construction->Cancel();
            It->bResumeWorkAfterRest=false;
            if(It->Activity==ECreatureActivity::Work && It->Health>0)It->SetActivity(ECreatureActivity::Follow);
        }
        const bool Reverting=Module->ConstructionOriginalDefinition!=nullptr;
        const bool RestoreFrame=Reverting && Module->GetKind()==EHomeModuleKind::Door;
        if(Reverting)
        {
            Module->Definition=Module->ConstructionOriginalDefinition;Module->ConstructionOriginalDefinition=nullptr;
            Module->DoorState=0;
            Module->bUnderConstruction=false;Module->ConstructionWork=0;Module->ClearConstructionSource();Module->OnConstruction(Module->GetActorTransform());
        }
        else Module->Destroy();
        Hero->Feedback=FString::Printf(TEXT("%s，已退回%d份材料"),
            RestoreFrame?TEXT("已取消装门并恢复门框"):Reverting?TEXT("已取消改建并恢复原墙"):TEXT("已取消施工"),Supplied);
        if(InTransit)Hero->Feedback+=FString::Printf(TEXT("\n伙伴仍携带%d份，瞄准伙伴按Z取回"),InTransit);
        return true;
    }
    for(TActorIterator<AHomeModule> It(GetWorld());It;++It)if(It->bUnderConstruction && It->ConstructionSourceKind==FConstructionSupply::CrateKind && It->ConstructionCrateId==Module->PersistentId)
    {Hero->Feedback=TEXT("该箱仍是施工料源，请先取消施工或换料源");return false;}
    if(Module->GetKind()==EHomeModuleKind::Stairs)
        for(TActorIterator<ACharacter> It(GetWorld());It;++It)
        {
            const auto* Shape=It->GetCapsuleComponent();if(!Shape || !It->GetActorEnableCollision())continue;
            const auto Point=Module->GetActorTransform().InverseTransformPosition(It->GetActorLocation());
            const double Radius=Shape->GetScaledCapsuleRadius(),Feet=Point.Z-Shape->GetScaledCapsuleHalfHeight();
            if(FMath::Abs(Point.X)<200+Radius && FMath::Abs(Point.Y)<100+Radius && Feet>=-3 && Feet<323)
            {Hero->Feedback=TEXT("楼梯上有生物，请全部离开踏步和出入口后再拆除");return false;}
        }
    if(Module->GetKind()==EHomeModuleKind::Storage)
        for(const auto& Stack:Module->StorageInventory->GetStacks()) if(Stack.Value>0) { Hero->Feedback=TEXT("拆除前请清空储物箱"); return false; }
    for(const auto& Cost:Module->PaidExtraItems) if(Cost.Key==EFrontierItem::Material || Cost.Key>=EFrontierItem::Count || Cost.Value<=0 || Cost.Value>999) return false;
    auto Layout=HomeLayout::Collect(GetWorld()); Layout.RemoveAll([Module](const FHomeModuleRecord& Record){return Record.Id==Module->PersistentId;});
    FString Reason;
    if(!HomeLayout::Validate(Layout,Reason)) { Hero->Feedback=TEXT("无法移除支撑：")+Reason; return false; }
    for(TActorIterator<AWorkStation> It(GetWorld());It;++It) if(It->bPlayerBuilt && !HomeLayout::SupportsFacility(It->GetActorTransform(),Layout))
    { Hero->Feedback=TEXT("拆地板前请先移动或拆除其支撑的室内设施"); return false; }
    TMap<EFrontierItem,int32> Refunds={{EFrontierItem::Material,Module->PaidMaterials/2}};
    for(const auto& Cost:Module->PaidExtraItems) if(Cost.Value>=2) Refunds.Add(Cost.Key,Cost.Value/2);
    if(Module->PaidMaterials<2 || Module->PaidMaterials>100 || !Hero->Inventory->GrantItems(Refunds)) { Hero->Feedback=TEXT("请为全部拆除返还物腾出背包空间"); return false; }
    Module->Destroy(); Hero->Feedback=TEXT("已拆除房屋模块，返还一半材料"); return true;
}
AHomeModule* UHomeBuildingComponent::QueueWallReplacement(AHomeModule* Module)
{
    auto* Hero=Cast<ACFPlayerCharacter>(GetOwner());
    auto Reject=[Hero](const FString& Reason)->AHomeModule*{if(Hero)Hero->Feedback=Reason;return nullptr;};
    auto* Target=UHomeModuleDefinition::LoadDefault(Selected);
    if(!IsInGameThread() || !Hero || !Hero->HasAuthority() || Hero->Health<=0 || UGameplayStatics::IsGamePaused(this) || !IsValid(Module) || Module->IsActorBeingDestroyed() ||
        Module->GetWorld()!=GetWorld() || Module->bPreview || Module->bStaged || Module->bUnderConstruction || !Module->Definition ||
        !HomeLayout::CanRenovate(Module->GetKind(),Selected) || Hero->GetDistanceTo(Module)>600 || !Target ||
        Target->Kind!=Selected || !Target->IsValidDefinition() || !Hero->Research->Has(Target->RequiredResearch) ||
        !Target->ExtraCosts.IsEmpty() || !Module->PaidExtraItems.IsEmpty())
        return Reject(TEXT("伙伴改建需瞄准6米内的木墙、开放窗墙或门框\n伙伴只能在已有门框上装木门"));
    // 施工扣料或取消退款后，库存可保留零数量材料键；非零材料和其他键仍拒绝。
    for(const auto& Stack:Module->StorageInventory->GetStacks())
        if(Stack.Key!=EFrontierItem::Material || Stack.Value!=0)return Reject(TEXT("原墙记录无效，未安排改建"));
    auto Layout=HomeLayout::Collect(GetWorld());auto* Record=Layout.FindByPredicate([Module](const FHomeModuleRecord& R){return R.Id==Module->PersistentId;});
    if(!Record || !HomeLayout::IsCanonical(*Record))return Reject(TEXT("原墙记录无效，未安排改建"));
    Record->ConstructionOriginalDefinition=Record->Definition;Record->Definition=Target;Record->bUnderConstruction=true;
    const bool FitDoor=Selected==EHomeModuleKind::Door;
    if(FitDoor)
    {
        Record->DoorState=1;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(HomeFitDoor),false);
        for(TActorIterator<AHomeModule> It(GetWorld());It;++It)Params.AddIgnoredActor(*It);
        const FString Blocker=DoorObstacle(Hero,Record->Transform,Params);
        if(!Blocker.IsEmpty())return Reject(Blocker);
    }
    FString Reason;if(!HomeLayout::Validate(Layout,Reason) || !HomeLayout::ValidateTerrain(GetWorld(),*Record,Reason))return Reject(Reason);
    // 旧墙实体保留，目标空间到真正完工时再次检查，不提前撤销支撑或结算退款。
    Module->ConstructionOriginalDefinition=Module->Definition;Module->Definition=Target;Module->bUnderConstruction=true;
    Module->DoorState=Record->DoorState;
    Module->OnConstruction(Module->GetActorTransform());
    if(FitDoor)
    {
        Hero->Feedback=Hero->GetConstructionSupply()?
            TEXT("门框仍通行，规划不扣料\n料源已选，B退出后瞄准门柱按E派工\nX取消装门，保留门框"):
            TEXT("门框仍通行，规划不扣料\nB退出，V选料源，瞄准门柱按E派工\nX取消装门，保留门框");
        return Module;
    }
    Hero->Feedback=Hero->GetConstructionSupply()?
        TEXT("旧墙继续承重，规划不扣料\n料源已选，B退出后瞄准旧墙按E派工\nX取消改建并恢复旧墙"):
        TEXT("旧墙继续承重，规划不扣料\nB退出，V选料源，瞄准旧墙按E派工\nX取消改建并恢复旧墙");
    return Module;
}
AHomeModule* UHomeBuildingComponent::ReplaceWall(AHomeModule* Module)
{
    auto* Hero=Cast<ACFPlayerCharacter>(GetOwner());
    auto Reject=[Hero](const FString& Reason)->AHomeModule*{if(Hero)Hero->Feedback=Reason;return nullptr;};
    const auto IsWall=[](EHomeModuleKind Kind){return Kind==EHomeModuleKind::Wall || Kind==EHomeModuleKind::Window || Kind==EHomeModuleKind::Doorway || Kind==EHomeModuleKind::Door;};
    if(!IsInGameThread() || !Hero || !Hero->HasAuthority() || Hero->Health<=0 || UGameplayStatics::IsGamePaused(this) ||
       !IsValid(Module) || Module->GetWorld()!=GetWorld() || Module->IsActorBeingDestroyed() || Module->bPreview || Module->bStaged ||
       Module->bUnderConstruction || !Module->Definition || !IsWall(Module->GetKind()) || !IsWall(Selected) || Hero->GetDistanceTo(Module)>600)
        return Reject(TEXT("请在存活且未暂停时，选择6米内的墙类模块进行替换"));
    if(Module->GetKind()==Selected)return Reject(TEXT("同类模块无需替换"));
    auto* Definition=UHomeModuleDefinition::LoadDefault(Selected);
    if(!Definition || !Definition->IsValidDefinition() || !Hero->Research->Has(Definition->RequiredResearch))
        return Reject(TEXT("替换定义缺失或尚未解锁"));
    auto Layout=HomeLayout::Collect(GetWorld());
    auto* Old=Layout.FindByPredicate([Module](const FHomeModuleRecord& Record){return Record.Id==Module->PersistentId;});
    if(!Old || !HomeLayout::IsCanonical(*Old))return Reject(TEXT("原模块记录无效，未进行替换"));
    const auto RefundRecord=*Old;
    auto Proposed=Candidate(Definition,Module->GetActorTransform(),Module->FloorId);
    Proposed.Id=Module->PersistentId;
    *Old=Proposed;
    FString Reason;
    if(!HomeLayout::Validate(Layout,Reason) || !HomeLayout::ValidateTerrain(GetWorld(),Proposed,Reason))return Reject(Reason);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(HomeReplace),false);
    for(TActorIterator<AHomeModule> It(GetWorld());It;++It)Params.AddIgnoredActor(*It);
    const auto Transform=Module->GetActorTransform();
    const auto Objects=FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects);
    if(Selected==EHomeModuleKind::Door || Module->GetKind()==EHomeModuleKind::Door)
    {
        const FString Blocker=DoorObstacle(Hero,Transform,Params);
        if(!Blocker.IsEmpty())return Reject(Blocker);
    }
    for(const auto& Part:AHomeModule::PlacementParts(Selected))
        if(GetWorld()->OverlapAnyTestByObjectType(Transform.TransformPosition(Part.Center),Transform.GetRotation(),Objects,FCollisionShape::MakeBox(Part.Extent-FVector(1)),Params))
            return Reject(TEXT("替换后实体空间被地形、设施或生物占用"));
    auto Costs=Definition->ExtraCosts;Costs.Add(EFrontierItem::Material,Definition->MaterialCost);
    TMap<EFrontierItem,int32> Refunds={{EFrontierItem::Material,RefundRecord.PaidMaterials/2}};
    for(const auto& Cost:RefundRecord.PaidExtraItems)if(Cost.Value>=2)Refunds.Add(Cost.Key,Cost.Value/2);
    // 先构造无碰撞暂存实体；背包事务失败时，旧实体及其持久身份完全保留。
    auto* Replacement=GetWorld()->SpawnActorDeferred<AHomeModule>(AHomeModule::StaticClass(),Transform,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Replacement)return Reject(TEXT("无法创建替换模块"));
    Replacement->bStaged=true;Replacement->Definition=Definition;Replacement->PersistentId=Proposed.Id;
    Replacement->FloorId=Proposed.FloorId;Replacement->PaidMaterials=Proposed.PaidMaterials;
    Replacement->PaidExtraItems=Proposed.PaidExtraItems;Replacement->DoorState=Proposed.DoorState;Replacement->FinishSpawning(Transform);
    const auto Before=Hero->Inventory->GetStacks();
    if(!Hero->Inventory->Transact(Costs,Refunds)){Replacement->Destroy();return Reject(TEXT("替换需要足额材料及返还物资的背包空间"));}
    if(!Module->Destroy()){Hero->Inventory->Restore(Before);Replacement->Destroy();return Reject(TEXT("旧模块不能移除，替换已取消"));}
    Replacement->ActivateInWorld();
    Hero->Feedback=Selected==EHomeModuleKind::Door ?
        FString::Printf(TEXT("木门已装好，退回%d份材料\n按B退出建造，瞄准木门按E开关"),RefundRecord.PaidMaterials/2) :
        TEXT("墙体已原位替换，保留支撑并返还旧模块一半材料");
    return Replacement;
}
void UHomeBuildingComponent::UpdatePreview()
{
    auto* Hero=Cast<ACFPlayerCharacter>(GetOwner()); if(!Hero || !Preview) return;
    FHitResult Hit; FCollisionQueryParams Params(SCENE_QUERY_STAT(HomeAim),false,Hero); Params.AddIgnoredActor(Preview);
    const FVector Start=Hero->FirstPersonCamera->GetComponentLocation();
    if(!GetWorld()->LineTraceSingleByChannel(Hit,Start,Start+Hero->FirstPersonCamera->GetForwardVector()*800,ECC_Visibility,Params))
    {
        if(PendingReplacement.IsValid())UE_LOG(LogTemp,Display,TEXT("CF_HOME_REPLACE_CANCEL_TRACE miss target=%s camera=%s direction=%s"),*GetNameSafe(PendingReplacement.Get()),*Start.ToString(),*Hero->FirstPersonCamera->GetForwardVector().ToString());
        PendingReplacement.Reset(); Status=TEXT("请瞄准8米内地面或房屋地板"); bValid=false; Preview->SetActorHiddenInGame(true); return;
    }
    if(PendingReplacement.IsValid() && (Hit.GetActor()!=PendingReplacement.Get() || Selected!=PendingKind || IsConstructionInput()!=bPendingConstruction || GetWorld()->GetTimeSeconds()>ReplacementDeadline))
    {
        UE_LOG(LogTemp,Verbose,TEXT("CF_HOME_REPLACE_CANCEL_TRACE target=%s hit=%s kind=%d pendingKind=%d time=%.3f deadline=%.3f camera=%s direction=%s"),
            *GetNameSafe(PendingReplacement.Get()),*GetNameSafe(Hit.GetActor()),static_cast<int32>(Selected),static_cast<int32>(PendingKind),GetWorld()->GetTimeSeconds(),ReplacementDeadline,
            *Start.ToString(),*Hero->FirstPersonCamera->GetForwardVector().ToString());
        PendingReplacement.Reset();
    }
    FVector Center(FMath::GridSnap(Hit.ImpactPoint.X,400.),FMath::GridSnap(Hit.ImpactPoint.Y,400.),-40);
    const auto Layout=HomeLayout::Collect(GetWorld()); SupportingFloor=FGuid();
    auto* Aimed=Cast<AHomeModule>(Hit.GetActor());
    // 木地板瞄准承重墙上半部，向上一层吸附；不把已存在的屋顶静默替换掉。
    if(Selected==EHomeModuleKind::Floor && Aimed && !Aimed->bPreview &&
        (Aimed->GetKind()==EHomeModuleKind::Wall || Aimed->GetKind()==EHomeModuleKind::Door || Aimed->GetKind()==EHomeModuleKind::Doorway || Aimed->GetKind()==EHomeModuleKind::Window || Aimed->GetKind()==EHomeModuleKind::Roof))
    {
        for(const auto& Record:Layout)if(Record.Id==Aimed->FloorId && Hit.ImpactPoint.Z>Record.Transform.GetLocation().Z+160)
        {SupportingFloor=Record.Id;Center=Record.Transform.GetLocation()+FVector(0,0,HomeLayout::StoreyHeight);break;}
    }
    if(Selected!=EHomeModuleKind::Floor)
    {
        if(Aimed && !Aimed->bPreview)
        {
            SupportingFloor=Aimed->GetKind()==EHomeModuleKind::Floor?Aimed->PersistentId:Aimed->FloorId;
            for(const auto& Record:Layout) if(Record.Id==SupportingFloor) Center=Record.Transform.GetLocation();
        }
        else SupportingFloor=HomeLayout::FindFloor(Hit.ImpactPoint,Layout,-40+FMath::GridSnap(Hit.ImpactPoint.Z+30,HomeLayout::StoreyHeight));
        for(const auto& Record:Layout)if(Record.Id==SupportingFloor)Center=Record.Transform.GetLocation();
        if(!SupportingFloor.IsValid()) { Status=TEXT("请瞄准可支撑的地板、墙或门框"); bValid=false; Preview->SetActorHiddenInGame(true); return; }
    }
    const bool Wall=Selected==EHomeModuleKind::Wall || Selected==EHomeModuleKind::Doorway || Selected==EHomeModuleKind::Door || Selected==EHomeModuleKind::Window || Selected==EHomeModuleKind::Fence;
    FVector Position=Center;
    if(Wall)
    {
        if(YawStep%2==0) Position.Y+=Hit.ImpactPoint.Y>=Center.Y?200:-200;
        else Position.X+=Hit.ImpactPoint.X>=Center.X?200:-200;
        Position.Z=Center.Z+10;
    }
    else if(Selected==EHomeModuleKind::Roof)Position.Z=Center.Z+HomeLayout::StoreyHeight;
    else if(Selected==EHomeModuleKind::Stairs)Position.Z=Center.Z+10;
    if(Selected==EHomeModuleKind::Lantern || Selected==EHomeModuleKind::Storage) Position=FVector(FMath::GridSnap(Hit.ImpactPoint.X,100.),FMath::GridSnap(Hit.ImpactPoint.Y,100.),Center.Z+10);
    Placement=FTransform(FRotator(0,Selected==EHomeModuleKind::Stairs?YawStep*90:Wall?(YawStep%2)*90:0,0),Position);
    // 瞄准同一安装位时只显示旧实体；不要让第二扇红门遮住刚装好的门。
    if(Selected==EHomeModuleKind::Door && Aimed && !Aimed->bUnderConstruction && !Aimed->bPreview &&
        Aimed->GetActorLocation().Equals(Position,.1) && (Aimed->GetKind()==EHomeModuleKind::Door ||
        Aimed->GetKind()==EHomeModuleKind::Doorway || Aimed->GetKind()==EHomeModuleKind::Wall || Aimed->GetKind()==EHomeModuleKind::Window))
    {
        bValid=false;
        Preview->SetActorHiddenInGame(true);
        Status=Aimed->GetKind()==EHomeModuleKind::Door?TEXT("这里已有木门，按B退出后用E开关"):
            PendingReplacement.IsValid()?(bPendingConstruction?TEXT("保持右Shift，再按Insert确认装门"):TEXT("保持瞄准，再按Insert确认改装")):
            Aimed->GetKind()==EHomeModuleKind::Doorway?TEXT("瞄准门柱，右Shift+Insert请伙伴装门"):TEXT("按Insert查看改装费用和退料");
        return;
    }
    bValid=ValidatePlacement(Placement,SupportingFloor,Status,IsConstructionInput());
    Preview->SetActorTransform(Placement); Preview->SetActorHiddenInGame(PendingReplacement.IsValid()); Preview->SetPreviewTint(bValid);
    if(PendingReplacement.IsValid())Status=bPendingConstruction?TEXT("伙伴改建待确认；保持右Shift，再按Insert，移开视线取消"):TEXT("原位替换待确认；再按Insert确认，移开视线取消");
}
bool UHomeBuildingComponent::IsConstructionInput() const
{const auto* Hero=Cast<ACFPlayerCharacter>(GetOwner());const auto* Controller=Hero?Cast<APlayerController>(Hero->GetController()):nullptr;return Controller && Controller->IsInputKeyDown(EKeys::RightShift);}
void UHomeBuildingComponent::Confirm() { PendingReplacement.Reset(); UpdatePreview(); if(bValid){if(IsConstructionInput())QueueAt(Placement,SupportingFloor);else BuildAt(Placement,SupportingFloor);} }
void UHomeBuildingComponent::ConfirmAimedReplacement()
{
    auto* Hero=Cast<ACFPlayerCharacter>(GetOwner());
    if(!Hero || !IsValid(Preview) || Hero->Health<=0 || !Hero->HasAuthority() || UGameplayStatics::IsGamePaused(this)){PendingReplacement.Reset();return;}
    FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(HomeReplaceAim),false,Hero);Params.AddIgnoredActor(Preview);
    const FVector Start=Hero->FirstPersonCamera->GetComponentLocation();
    const bool Visible=GetWorld()->LineTraceSingleByChannel(Hit,Start,Start+Hero->FirstPersonCamera->GetForwardVector()*600,ECC_Visibility,Params);
    auto* Target=Visible?Cast<AHomeModule>(Hit.GetActor()):nullptr;
    const auto Wall=[](EHomeModuleKind Kind){return Kind==EHomeModuleKind::Wall || Kind==EHomeModuleKind::Window || Kind==EHomeModuleKind::Door || Kind==EHomeModuleKind::Doorway;};
    if(!Target || Target->bPreview || !Wall(Target->GetKind()) || !Wall(Selected) || Target->GetKind()==Selected)
    {PendingReplacement.Reset();Hero->Feedback=TEXT("替换：选择不同墙类，瞄准6米内旧墙实体，再按Insert");return;}
    const bool Plan=IsConstructionInput();
    if(Plan && !HomeLayout::CanRenovate(Target->GetKind(),Selected))
    {
        PendingReplacement.Reset();
        Hero->Feedback=TEXT("伙伴只能给开放门框装门\n其余木门改装请松开右Shift，按Insert");
        return;
    }
    if(PendingReplacement.Get()==Target && PendingKind==Selected && bPendingConstruction==Plan && GetWorld()->GetTimeSeconds()<=ReplacementDeadline)
    {PendingReplacement.Reset();if(Plan)QueueWallReplacement(Target);else ReplaceWall(Target);UpdatePreview();return;}
    auto* Definition=UHomeModuleDefinition::LoadDefault(Selected);
    if(!Definition || !Definition->IsValidDefinition()){PendingReplacement.Reset();return;}
    auto Costs=Definition->ExtraCosts;Costs.Add(EFrontierItem::Material,Definition->MaterialCost);
    TMap<EFrontierItem,int32> Refunds={{EFrontierItem::Material,Target->PaidMaterials/2}};
    for(const auto& Cost:Target->PaidExtraItems)if(Cost.Value>=2)Refunds.Add(Cost.Key,Cost.Value/2);
    PendingReplacement=Target;PendingKind=Selected;bPendingConstruction=Plan;ReplacementDeadline=GetWorld()->GetTimeSeconds()+5;
    if(Plan && Definition->ExtraCosts.IsEmpty() && Target->PaidExtraItems.IsEmpty())
    {
        const bool FitDoor=Selected==EHomeModuleKind::Door;
        Hero->Feedback=FString::Printf(TEXT("%s：%s | 需%d份材料\n%s，完工退料%d份\n保持右Shift，5秒内再按Insert确认"),
            FitDoor?TEXT("伙伴装门"):TEXT("伙伴改建"),*Definition->DisplayName.ToString(),Definition->MaterialCost,
            FitDoor?TEXT("门框仍通行"):TEXT("旧墙仍承重"),Target->PaidMaterials/2);
        return;
    }
    // 确认动作单独占一行，不能让费用和按键在不同窗口宽度下挤掉「瞄准」。
    Hero->Feedback=FString::Printf(TEXT("%s：%s\n需%s，完工返还%s\n保持瞄准，5秒内再按%s确认"),
        Plan?TEXT("伙伴改建"):TEXT("直接替换"),*Definition->DisplayName.ToString(),
        *UCraftingCatalog::FormatItems(Costs),*UCraftingCatalog::FormatItems(Refunds),Plan?TEXT("右Shift+Insert"):TEXT("Insert"));
}
FString UHomeBuildingComponent::GetHint() const
{
    const auto* Definition=UHomeModuleDefinition::LoadDefault(Selected);
    TMap<EFrontierItem,int32> Costs;
    if(Definition) { Costs=Definition->ExtraCosts; Costs.Add(EFrontierItem::Material,Definition->MaterialCost); }
    if(Definition && Selected==EHomeModuleKind::Door)
        return FString::Printf(TEXT("房屋 %s | %s\nV选择 | 9旋转 | 8设施\n旧墙或门框按Insert直接改装\n门柱右Shift+Insert请伙伴装门\n左键新建 | 右Shift+左键施工架\n右键/B退出 | X拆除或取消改建\n%s"),*Definition->DisplayName.ToString(),*UCraftingCatalog::FormatItems(Costs),*Status);
    return FString::Printf(TEXT("房屋 %s | %s\nV选择 | 9旋转 | 8设施\nInsert替换 | 右Shift+Insert伙伴改建\n左键放置 | 右Shift+左键施工架\n右键/B取消 | X拆除或取消改建\n%s"),Definition?*Definition->DisplayName.ToString():TEXT("不可用"),*UCraftingCatalog::FormatItems(Costs),*Status);
}
