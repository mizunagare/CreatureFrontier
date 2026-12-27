#include "CFPlayerCharacter.h"
#include "BaseBuildingComponent.h"
#include "WorkStation.h"
#include "HomeModule.h"
#include "HomeLayout.h"
#include "FarmCropComponent.h"
#include "CreatureCharacter.h"
#include "InventoryComponent.h"
#include "Camera/CameraComponent.h"

void RunFacilityMoveRules(UWorld* World,ACFPlayerCharacter* Hero)
{
    // 隔离逻辑夹具：位置和库存明确设置，不证明真实采集、步行或冷启动恢复。
    Hero->SetActorLocation(FVector(-550,-1100,40));
    Hero->Inventory->Restore({{EFrontierItem::Material,0}});
    const FTransform Original(FRotator::ZeroRotator,FVector(-700,-700,-15),FVector(2,1,.7));
    auto* Site=World->SpawnActorDeferred<AWorkStation>(AWorkStation::StaticClass(),Original,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn,ESpawnActorScaleMethod::OverrideRootScale);
    Site->bPlayerBuilt=true;Site->PersistentId=FGuid::NewGuid();Site->RequiredSpecialty=EWorkSpecialty::Crafting;
    Site->FinishSpawning(Original);
    Site->StoredFood=3;Site->CraftRecipeId=TEXT("Medicine");Site->CraftWork=2.5f;
    Site->Crop->Seeds=2;Site->Crop->bPlanted=true;Site->Crop->GrowthWork=3;
    const FGuid Id=Site->PersistentId;
    auto* Pet=World->SpawnActor<ACreatureCharacter>(FVector(-900,-900,40),FRotator::ZeroRotator);
    Pet->Disposition=ECreatureDisposition::Tamed;Pet->Tamer=Hero->GetController();Pet->WorkSite=Site;Pet->Activity=ECreatureActivity::Rest;
    auto* Builder=Hero->Building.Get();
    auto Aim=[&](FVector Point){Hero->FirstPersonCamera->SetWorldRotation((Point-Hero->FirstPersonCamera->GetComponentLocation()).Rotation());};
    auto State=[&](){return Site->PersistentId==Id && Site->StoredFood==3 && Site->CraftRecipeId==TEXT("Medicine") && Site->CraftWork==2.5f && Site->Crop->Seeds==2 && Site->Crop->bPlanted && Site->Crop->GrowthWork==3 && Pet->WorkSite==Site && Pet->Activity==ECreatureActivity::Rest && Hero->Inventory->Count(EFrontierItem::Material)==0;};
    Builder->Toggle();Aim(Site->GetActorLocation());Builder->ReplaceHome();
    const bool Started=Builder->IsRelocating() && Site->GetActorTransform().Equals(Original) && State();
    Builder->Cancel();const bool Cancelled=!Builder->IsRelocating() && Site->GetActorTransform().Equals(Original) && State();
    Builder->Toggle();Aim(Site->GetActorLocation());Builder->ReplaceHome();
    FString Reason;
    const FTransform Target(FRotator::ZeroRotator,FVector(-400,-700,-15),FVector(2,1,.7));
    auto* Blocker=World->SpawnActorDeferred<AWorkStation>(AWorkStation::StaticClass(),Target,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn,ESpawnActorScaleMethod::OverrideRootScale);
    Blocker->FinishSpawning(Target);
    const bool Occupied=!Builder->ValidatePlacement(Target,Reason) && State() && Site->GetActorTransform().Equals(Original);
    Blocker->Destroy();
    const bool NoDuplicate=Builder->BuildAt(Target)==nullptr && State();
    const bool Valid=Builder->ValidatePlacement(Target,Reason);
    Aim(FVector(-400,-700,-50));Builder->Confirm();
    const bool Moved=!Builder->IsActive() && Site->GetActorTransform().Equals(Target,.1) && State();
    // 独立门扇夹具：门预留到 X=-428，原台面长边半长 100，不能把它再次乘二。
    auto Part=[&](EHomeModuleKind Kind,FTransform Pose,FGuid FloorId)
    {
        auto* Module=World->SpawnActorDeferred<AHomeModule>(AHomeModule::StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        Module->Definition=UHomeModuleDefinition::LoadDefault(Kind);
        Module->PersistentId=FGuid::NewGuid();Module->FloorId=FloorId;
        Module->PaidMaterials=Module->Definition->MaterialCost;Module->DoorState=Kind==EHomeModuleKind::Door?1:0;
        Module->FinishSpawning(Pose);
        return Module;
    };
    auto* Floor=Part(EHomeModuleKind::Floor,FTransform(FVector(0,-800,-40)),FGuid());
    auto* Door=Part(EHomeModuleKind::Door,FTransform(FRotator(0,90,0),FVector(-200,-800,-30)),Floor->PersistentId);
    const auto Records=HomeLayout::Collect(World);
    const auto Shape=AHomeModule::DoorReservation(Door->GetActorTransform());
    const FTransform Outside(FRotator::ZeroRotator,FVector(-600,-800,-15),FVector(2,1,.7));
    const FTransform Inside(FRotator::ZeroRotator,FVector(-500,-800,-15),FVector(2,1,.7));
    const FTransform Rotated(FRotator(0,90,0),FVector(-500,-800,-15),FVector(2,1,.7));
    const auto Body=FBox(FVector(-50),FVector(50));
    Builder->Toggle();Aim(Site->GetActorLocation());Builder->ReplaceHome();
    FString OpenWhy,ClosedWhy,RotatedWhy;
    const bool Layout=HomeLayout::Validate(Records,Reason);
    const bool Clear=Builder->ValidatePlacement(Outside,OpenWhy);
    const bool Refused=!Builder->ValidatePlacement(Inside,ClosedWhy) && ClosedWhy.Contains(TEXT("门扇"));
    const bool Turn=Builder->ValidatePlacement(Rotated,RotatedWhy);
    const bool Swing=Builder->IsRelocating() && State() && Layout && !Shape.Intersect(Body.TransformBy(Outside.ToMatrixWithScale())) &&
        Shape.Intersect(Body.TransformBy(Inside.ToMatrixWithScale())) && !Shape.Intersect(Body.TransformBy(Rotated.ToMatrixWithScale())) && Clear && Refused && Turn;
    UE_LOG(LogTemp,Display,TEXT("CF_FACILITY_DOOR %s layout=%d clear=%d protected=%d rotated=%d outside=%s inside=%s turned=%s reason=%s"),
        Swing?TEXT("PASS"):TEXT("FAIL"),Layout,Clear,Refused,Turn,*OpenWhy,*ClosedWhy,*RotatedWhy,*Reason);
    Builder->Cancel();
    // 独立拆除夹具：原场景的农作数据只用于上面的搬迁回归，下面使用正常单份药品委托。
    Site->StoredFood=0;
    Site->Crop->Seeds=0;
    Site->Crop->bPlanted=false;
    Site->Crop->GrowthWork=0;
    Site->bCraftUsesLocalStock=true;
    Site->CraftInventory->Restore({{EFrontierItem::Material,5}});
    if(!Pet->PersistentId.IsValid())Pet->PersistentId=FGuid::NewGuid();
    auto MakePost=[&]()
    {
        const FTransform Pose(FRotator::ZeroRotator,Pet->GetActorLocation()+FVector(180,0,-55),FVector(2,1,.7));
        auto* Post=World->SpawnActorDeferred<AWorkStation>(AWorkStation::StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn,ESpawnActorScaleMethod::OverrideRootScale);
        Post->RequiredSpecialty=EWorkSpecialty::Transport;
        Post->PersistentId=FGuid::NewGuid();
        Post->bPlayerBuilt=true;
        Post->FinishSpawning(Pose);
        Pet->WorkSite=Post;
        Pet->SetActivity(ECreatureActivity::Work);
        return Post;
    };
    auto* OldPost=MakePost();
    Pet->CarriedFood=2;
    bool Busy=!Pet->BeginCraftRelief(Site,Hero) && Pet->WorkSite==OldPost && Pet->CarriedFood==2;
    Pet->CarriedFood=0;
    Pet->CarriedSeeds=3;
    Busy &= !Pet->BeginCraftRelief(Site,Hero) && Pet->WorkSite==OldPost && Pet->CarriedSeeds==3;
    Pet->CarriedSeeds=0;
    Pet->CargoInventory->Restore({{EFrontierItem::Fiber,2}});
    Busy &= !Pet->BeginCraftRelief(Site,Hero) && Pet->WorkSite==OldPost && Pet->CargoInventory->Count(EFrontierItem::Fiber)==2;
    Pet->CargoInventory->Restore({});
    const bool Accepted=Pet->BeginCraftRelief(Site,Hero) && Site->GetCraftHelper()==Pet && Pet->GetCraftReturnPost()==OldPost;
    const bool Protected=Accepted && !Builder->DismantleStation(Site) && Pet->GetCraftReturnPost()==OldPost &&
        Site->CraftInventory->Count(EFrontierItem::Material)==5 && Hero->Inventory->Count(EFrontierItem::Material)==0;
    const bool PostGone=Protected && Builder->DismantleStation(OldPost) && !Pet->GetCraftReturnPost() &&
        Pet->WorkSite==Site && Pet->Activity==ECreatureActivity::Work && Site->CraftWork==2.5f;
    AWorkStation* NewPost=PostGone?MakePost():nullptr;
    const bool Returned=NewPost && Pet->BeginCraftRelief(Site,Hero) &&
        Site->CraftInventory->Consume(EFrontierItem::Material,5) && Builder->DismantleStation(Site) &&
        Pet->WorkSite==NewPost && !Pet->GetCraftReturnPost() && Pet->Activity==ECreatureActivity::Work &&
        Hero->Inventory->Count(EFrontierItem::Material)==UBaseBuildingComponent::GetCost(EWorkSpecialty::Transport)/2+
            UBaseBuildingComponent::GetCost(EWorkSpecialty::Crafting)/2;
    const bool Relief=Busy && Accepted && Protected && PostGone && Returned;
    UE_LOG(LogTemp,Display,TEXT("CF_FACILITY_HELPER %s busy=%d accepted=%d stock=%d post=%d bench=%d"),
        Relief?TEXT("PASS"):TEXT("FAIL"),Busy,Accepted,Protected,PostGone,Returned);
    const bool Pass=Relief && Started && Cancelled && Occupied && NoDuplicate && Valid && Moved && Swing;
    const TCHAR* Result=Pass?TEXT("PASS"):TEXT("FAIL");
    UE_LOG(LogTemp,Display,TEXT("CF_FACILITY_MOVE_RULES %s started=%d cancelled=%d occupied=%d noDuplicate=%d valid=%d moved=%d feedback=%s"),Result,Started,Cancelled,Occupied,NoDuplicate,Valid,Moved,*Hero->Feedback);
    FPlatformMisc::RequestExitWithStatus(false,Pass?0:1);
}
