#include "HomeModule.h"
#include "HomePassageNavigation.h"
#include "AI/Navigation/NavigationRelevantData.h"
#include "AI/Navigation/NavigationDataResolution.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/PointLightComponent.h"
#include "InventoryComponent.h"
#include "CFPlayerCharacter.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "HomeLayout.h"
#include "ConstructionSupply.h"
#include "WorkStation.h"
#include "CreatureCharacter.h"
#include "CompanionConstructionComponent.h"
#include "CompanionCargoComponent.h"
#include "EngineUtils.h"

void AHomeModule::ClearConstructionSource()
{
    // 取消、换台或完工后，旧的采集单不能跟着同一编号去补下一次改建。已采材料仍由采集者携带。
    if(ConstructionSourceKind==FConstructionSupply::WorkshopKind && PersistentId.IsValid() && GetWorld())
        for(TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
            if(It->Cargo->PickupSite()==PersistentId)It->Cargo->EndPickup();
    ConstructionCrateId.Invalidate();
    ConstructionSourceKind=0;
}

void UHomePassageNavigation::CalcAndCacheBounds() const
{
    // 覆盖门框及两侧各半格，避免邻接的箱子与食槽把实际能走的通道合并成障碍。
    Bounds=FBox::BuildAABB(GetOwner()->GetActorLocation()+FVector(0,0,130),FVector(200,200,170));
}

void UHomePassageNavigation::GetNavigationData(FNavigationRelevantData& Data) const
{
    Data.Modifiers.SetNavMeshResolution(ENavigationDataResolution::High);
}

bool UHomeModuleDefinition::IsValidDefinition() const
{
    if(static_cast<uint8>(Kind)>=static_cast<uint8>(EHomeModuleKind::Count) || MaterialCost<2 || MaterialCost>100 ||
        static_cast<uint8>(RequiredResearch)>static_cast<uint8>(EFrontierResearch::CrystalStudy) || !FMath::IsFinite(LanternLumens) || LanternLumens<0 || LanternLumens>50000 ||
        (Kind==EHomeModuleKind::Lantern && LanternLumens<=0)) return false;
    for(const auto& Cost:ExtraCosts) if(Cost.Key==EFrontierItem::Material || Cost.Key>=EFrontierItem::Count || Cost.Value<=0 || Cost.Value>999) return false;
    return true;
}

UHomeModuleDefinition* UHomeModuleDefinition::LoadDefault(EHomeModuleKind Kind)
{
    if(static_cast<uint8>(Kind)>=static_cast<uint8>(EHomeModuleKind::Count)) return nullptr;
    if(Kind==EHomeModuleKind::Stairs) return LoadObject<UHomeModuleDefinition>(nullptr,TEXT("/Game/Home/DA_Stairs.DA_Stairs"));
    if(Kind==EHomeModuleKind::Fence) return LoadObject<UHomeModuleDefinition>(nullptr,TEXT("/Game/Home/DA_Fence.DA_Fence"));
    if(Kind==EHomeModuleKind::Window) return LoadObject<UHomeModuleDefinition>(nullptr,TEXT("/Game/Home/DA_Window.DA_Window"));
    if(Kind==EHomeModuleKind::Door) return LoadObject<UHomeModuleDefinition>(nullptr,TEXT("/Game/Home/DA_Door.DA_Door"));
    const TCHAR* Name=Kind==EHomeModuleKind::Floor?TEXT("DA_Floor"):Kind==EHomeModuleKind::Wall?TEXT("DA_Wall"):Kind==EHomeModuleKind::Doorway?TEXT("DA_Doorway"):Kind==EHomeModuleKind::Roof?TEXT("DA_Roof"):Kind==EHomeModuleKind::Lantern?TEXT("DA_Lantern"):TEXT("DA_Storage");
    return LoadObject<UHomeModuleDefinition>(nullptr,*FString::Printf(TEXT("/Game/Home/%s.%s"),Name,Name));
}
TArray<FHomePart> AHomeModule::Parts(EHomeModuleKind Kind)
{
    if(Kind==EHomeModuleKind::Floor || Kind==EHomeModuleKind::Roof) return {{FVector::ZeroVector,FVector(200,200,10)}};
    if(Kind==EHomeModuleKind::Stairs)
    {
        // 底端先留50厘米平坦入口，分开地基与首级抬升，避免合成40厘米的导航断阶。
        // 16级实体踏步，级高20厘米；上升320厘米后接相邻二层楼板，不使用隐形斜坡。
        TArray<FHomePart> Steps;
        for(int32 Index=0;Index<16;++Index)Steps.Add({FVector(-150+(Index+.5)*21.875,0,(Index+1)*10.),FVector(10.9375,100,(Index+1)*10.)});
        return Steps;
    }
    if(Kind==EHomeModuleKind::Wall) return {{FVector(0,0,150),FVector(200,10,150)}};
    // 两立柱和两横梁均参与实体碰撞与导航，不作为屋顶承重墙。
    if(Kind==EHomeModuleKind::Fence) return {{FVector(-190,0,65),FVector(10,10,65)}, {FVector(190,0,65),FVector(10,10,65)}, {FVector(0,0,40),FVector(180,7,10)}, {FVector(0,0,100),FVector(180,7,10)}};
    // 四块实体围成180×100厘米的开放窗洞；不是玻璃贴图，也不关闭整面墙的碰撞。
    if(Kind==EHomeModuleKind::Window) return {{FVector(-145,0,150),FVector(55,10,150)}, {FVector(145,0,150),FVector(55,10,150)}, {FVector(0,0,60),FVector(90,10,60)}, {FVector(0,0,260),FVector(90,10,40)}};
    if(Kind==EHomeModuleKind::Lantern) return {{FVector(0,0,45),FVector(12,12,45)}, {FVector(0,0,105),FVector(25,25,20)}};
    if(Kind==EHomeModuleKind::Storage) return {{FVector(0,0,40),FVector(45,35,40)}, {FVector(0,0,85),FVector(48,38,5)}, {FVector(48,0,60),FVector(3,8,10)}};
    if(Kind==EHomeModuleKind::Door) return {{FVector(-155,0,150),FVector(45,10,150)}, {FVector(155,0,150),FVector(45,10,150)}, {FVector(0,0,275),FVector(110,10,25)}, {FVector(0,0,125),FVector(109,8,124)}};
    return {{FVector(-155,0,150),FVector(45,10,150)}, {FVector(155,0,150),FVector(45,10,150)}, {FVector(0,0,275),FVector(110,10,25)}};
}
AHomeModule::AHomeModule()
{
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    StorageInventory=CreateDefaultSubobject<UInventoryComponent>(TEXT("StorageInventory"));
    LanternLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("LanternLight")); LanternLight->SetupAttachment(RootComponent);
    LanternLight->SetRelativeLocation(FVector(0,0,105)); LanternLight->SetMobility(EComponentMobility::Movable);
    LanternLight->SetIntensityUnits(ELightUnits::Lumens); LanternLight->SetIntensity(0); LanternLight->SetAttenuationRadius(650);
    LanternLight->SetLightColor(FLinearColor(1,.72f,.35f)); LanternLight->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Materials/M_CreaturePalette.M_CreaturePalette"));
    for(int32 Index=0;Index<4;++Index)
    {
        auto* Mesh=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Part%d"),Index));
        Mesh->SetupAttachment(RootComponent); Mesh->SetStaticMesh(Cube.Object); Mesh->SetMaterial(0,Material.Object);
        Mesh->SetMobility(EComponentMobility::Movable); Meshes.Add(Mesh);
    }
}
void AHomeModule::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if(!Palette) Palette=Meshes[0]->CreateDynamicMaterialInstance(0);
    if(Palette && Definition) Palette->SetVectorParameterValue(TEXT("Tint"),Definition->Color);
    // 从基础材质创建独立实例，避免从共享MID创建而意外改写门框。
    if(!DoorLeafPalette && Palette) DoorLeafPalette=UMaterialInstanceDynamic::Create(Palette->GetMaterial(),this);
    if(DoorLeafPalette && Definition) DoorLeafPalette->SetVectorParameterValue(TEXT("Tint"),Definition->DoorLeafColor);
    // 新工地使用有实体碰撞的脚手架；改建保留旧墙。高处模块的供料箱位于下层。
    const TArray<FHomePart> Geometry=ConstructionOriginalDefinition?Parts(ConstructionOriginalDefinition->Kind):bUnderConstruction?ConstructionParts(GetKind(),FloorId.IsValid()):Parts(GetKind());
    if(bUnderConstruction && Palette)Palette->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.65f,.38f,.08f));
    // 保留原组件，按楼梯踏步或施工轮廓需要补充，不销毁可复用组件。
    while(Meshes.Num()<Geometry.Num())
    {
        auto* Mesh=NewObject<UStaticMeshComponent>(this,*FString::Printf(TEXT("StepPart%d"),Meshes.Num()));
        Mesh->SetupAttachment(RootComponent);Mesh->SetStaticMesh(Meshes[0]->GetStaticMesh());
        Mesh->SetMobility(EComponentMobility::Movable);Mesh->RegisterComponent();Meshes.Add(Mesh);
    }
    LanternLight->SetIntensity(Definition?Definition->LanternLumens:0);
    LanternLight->SetVisibility(GetKind()==EHomeModuleKind::Lantern && !bPreview && !bStaged);
    for(int32 Index=0;Index<Meshes.Num();++Index)
    {
        auto* Mesh=Meshes[Index].Get(); const bool Used=Geometry.IsValidIndex(Index);
        Mesh->SetVisibility(Used); Mesh->SetHiddenInGame(!Used);
        Mesh->SetCastShadow(GetKind()!=EHomeModuleKind::Lantern);
        Mesh->SetCanEverAffectNavigation(Used && !bPreview && !bStaged);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        Mesh->SetCollisionEnabled(Used && !bPreview && !bStaged?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
        Mesh->SetRelativeRotation(FRotator::ZeroRotator);
        if(Used) { Mesh->SetRelativeLocation(Geometry[Index].Center); Mesh->SetRelativeScale3D(Geometry[Index].Extent/50); }
        if(Used && GetKind()==EHomeModuleKind::Door && Index==3 && DoorState==2)
        { Mesh->SetRelativeLocation(FVector(-110,110,125)); Mesh->SetRelativeRotation(FRotator(0,90,0)); }
        if(Palette) Mesh->SetMaterial(0,GetKind()==EHomeModuleKind::Door && Index==3 && DoorLeafPalette?DoorLeafPalette.Get():Palette.Get());
    }
    // 改建期间仍按旧构件处理；预览、暂存、封回实墙时不保留入口的细分请求。
    const auto VisibleKind=ConstructionOriginalDefinition?ConstructionOriginalDefinition->Kind:GetKind();
    const bool Passage=!bPreview && !bStaged && (!bUnderConstruction || ConstructionOriginalDefinition) &&
        (VisibleKind==EHomeModuleKind::Doorway || VisibleKind==EHomeModuleKind::Door);
    auto* Detail=FindComponentByClass<UHomePassageNavigation>();
    if(Passage && !Detail)
    {
        Detail=NewObject<UHomePassageNavigation>(this,NAME_None,RF_Transient);
        Detail->RegisterComponent();
    }
    else if(!Passage && Detail)Detail->DestroyComponent();
}
void AHomeModule::ActivateInWorld()
{
    bStaged=false; SetActorEnableCollision(true); OnConstruction(GetActorTransform());
}
void AHomeModule::SetPreviewTint(bool Valid)
{
    if(Palette && bPreview) Palette->SetVectorParameterValue(TEXT("Tint"),Valid?FLinearColor(.08f,.8f,.15f):FLinearColor(.9f,.04f,.02f));
    if(DoorLeafPalette && bPreview) DoorLeafPalette->SetVectorParameterValue(TEXT("Tint"),Valid?FLinearColor(.08f,.8f,.15f):FLinearColor(.9f,.04f,.02f));
}
AHomeModule* AHomeModule::TraceConstruction(ACFPlayerCharacter* Hero)
{
    if(!Hero)return nullptr;FHitResult Hit;FCollisionQueryParams Query(SCENE_QUERY_STAT(ConstructionAim),false,Hero);
    const auto Start=Hero->FirstPersonCamera->GetComponentLocation();
    Hero->GetWorld()->LineTraceSingleByChannel(Hit,Start,Start+Hero->FirstPersonCamera->GetForwardVector()*800,ECC_Visibility,Query);
    auto* Site=Cast<AHomeModule>(Hit.GetActor());return Site && Site->bUnderConstruction && !Site->bPreview && !Site->bStaged?Site:nullptr;
}
bool AHomeModule::SupportsConstruction(EHomeModuleKind Kind)
{
    return Kind==EHomeModuleKind::Floor || Kind==EHomeModuleKind::Roof || Kind==EHomeModuleKind::Wall ||
        Kind==EHomeModuleKind::Window || Kind==EHomeModuleKind::Doorway || Kind==EHomeModuleKind::Door || Kind==EHomeModuleKind::Fence || Kind==EHomeModuleKind::Stairs;
}
TArray<FHomePart> AHomeModule::ConstructionParts(EHomeModuleKind Kind,bool ElevatedFloor)
{
    // 门工地保留可通行门洞，料箱放在立柱脚下；围护合拢时伙伴仍须穿门取料。
    if(Kind==EHomeModuleKind::Door)
        return {{FVector(-155,0,150),FVector(45,10,150)},{FVector(155,0,150),FVector(45,10,150)},
            {FVector(0,0,275),FVector(110,10,25)},{FVector(-155,0,12),FVector(35,25,12)}};
    // 楼梯工地只有低矮实体边框和料箱，不提前生成可通往上层的踏步。
    if(Kind==EHomeModuleKind::Stairs)
        return {{FVector(-195,0,12),FVector(5,100,8)},{FVector(195,0,12),FVector(5,100,8)},
            {FVector(0,-95,12),FVector(190,5,8)},{FVector(0,95,12),FVector(190,5,8)},
            {FVector(0,0,12),FVector(35,25,12)}};
    // 地面施工框和料盘落在地基厚度内，顶部不高于完工地板。
    // 保留四边及中间料盘的实体碰撞；预览、读档、开关门仍按实际几何检查净空。
    if(Kind==EHomeModuleKind::Floor && !ElevatedFloor)
        return {{FVector(-195,0,-1),FVector(5,200,9)},{FVector(195,0,-1),FVector(5,200,9)},
            {FVector(0,-195,-1),FVector(190,5,9)},{FVector(0,195,-1),FVector(190,5,9)},
            {FVector::ZeroVector,FVector(35,25,10)}};
    if(Kind==EHomeModuleKind::Roof || (Kind==EHomeModuleKind::Floor && ElevatedFloor))
        return {{FVector(-195,0,0),FVector(5,200,8)},{FVector(195,0,0),FVector(5,200,8)},
            {FVector(0,-195,0),FVector(190,5,8)},{FVector(0,195,0),FVector(190,5,8)},
            {FVector(0,0,22-HomeLayout::StoreyHeight),FVector(35,25,12)}};
    return {{FVector(-160,0,50),FVector(10,10,50)},{FVector(160,0,50),FVector(10,10,50)},
        {FVector(0,0,90),FVector(160,10,8)},{FVector(0,0,12),FVector(35,25,12)}};
}
FVector AHomeModule::ConstructionAnchor() const
{
    return GetActorLocation()-FVector(0,0,GetKind()==EHomeModuleKind::Roof || (GetKind()==EHomeModuleKind::Floor && FloorId.IsValid())?HomeLayout::StoreyHeight-10:0);
}
FVector AHomeModule::ConstructionPoint(const FVector& From) const
{
    if(GetKind()!=EHomeModuleKind::Floor || FloorId.IsValid())return ConstructionAnchor();
    // 地面地板从边缘施工；工人不能站在尚未出现的平台上，也不扩大施工接触距离。
    const auto Local=GetActorTransform().InverseTransformPosition(From);
    return GetActorTransform().TransformPosition(FVector(FMath::Clamp(Local.X,-200.,200.),FMath::Clamp(Local.Y,-200.,200.),0));
}
bool AHomeModule::ClearsCompletedPawn(const ACharacter* Pawn,const FVector& Center) const
{
    if(!Pawn || !Definition)return false;const auto* Shape=Pawn->GetCapsuleComponent();if(!Shape)return false;
    const FVector Local=GetActorTransform().InverseTransformPosition(Center);
    const double Radius=Shape->GetScaledCapsuleRadius(),Segment=Shape->GetScaledCapsuleHalfHeight()-Radius;
    // 判断真实直立胶囊与完工模块的实体，不把当前门洞开口当作安全施工站位。
    // 木门还要求工人避开最终门扇预留区，否则会反复站在完工校验必拒绝的位置。
    const auto Geometry=GetKind()==EHomeModuleKind::Door?PlacementParts(GetKind()):Parts(GetKind());
    for(const auto& Part:Geometry)
    {
        const FVector Delta=(Local-Part.Center).GetAbs()-Part.Extent-FVector(1);
        const double X=FMath::Max(0.,Delta.X),Y=FMath::Max(0.,Delta.Y),Z=FMath::Max(0.,Delta.Z-Segment);
        if(X*X+Y*Y+Z*Z<Radius*Radius)return false;
    }
    return true;
}
FString AHomeModule::ConstructionStatus(const ACFPlayerCharacter* Viewer) const
{
    const FString Target=ConstructionOriginalDefinition?ConstructionOriginalDefinition->DisplayName.ToString()+TEXT("→")+Definition->DisplayName.ToString():TEXT("待建")+(Definition?Definition->DisplayName.ToString():TEXT("模块"));
    const bool High=GetKind()==EHomeModuleKind::Roof || (GetKind()==EHomeModuleKind::Floor && FloorId.IsValid());
    const TCHAR* Cancel=ConstructionOriginalDefinition && GetKind()==EHomeModuleKind::Door?TEXT("门框可通行 | X取消装门并退料"):
        ConstructionOriginalDefinition?TEXT("旧墙仍承重 | X取消恢复旧墙并退料"):
        GetKind()==EHomeModuleKind::Floor?TEXT("未完工不承重 | F取消任务 | X取消并退料"):GetKind()==EHomeModuleKind::Stairs?TEXT("未完工不能通行 | F取消任务 | X取消并退料"):High?TEXT("从下层施工 | F取消任务 | X取消并退料"):TEXT("F取消伙伴任务 | X取消施工并退回已交材料");
    const ACreatureCharacter* Worker=nullptr;
    for(TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)if(It->Construction->GetSite()==this){Worker=*It;break;}
    const auto Supply=FConstructionSupply::Resolve(*this);
    const int32 Stock=Supply.Available();
    const bool FromBench=Supply.Kind==FConstructionSupply::WorkshopKind;
    FString State=TEXT("尚未派工"),Action;
    // 提示只读取真实任务、携物、需求与料源库存，不维护另一套施工状态。
    if(!Worker)
    {
        const auto Selected=FConstructionSupply::Inspect(Viewer?Viewer->GetConstructionSupply():nullptr);
        if(Selected.Actor && Definition)
        {
            const int32 Available=Selected.Available();
            const int32 Short=FMath::Max(0,Definition->MaterialCost-StorageInventory->Count(EFrontierItem::Material)-Available);
            if(Selected.Kind==FConstructionSupply::WorkshopKind)
                State+=Selected.OrderShort<0?TEXT(" | 所选台委托配方不可用"):
                    Short?FString::Printf(TEXT(" | 所选台还差%d份材料"),Short+Selected.OrderShort):TEXT(" | 所选台备料充足");
            else State+=Short?FString::Printf(TEXT(" | 所选箱还差%d份材料"),Short):TEXT(" | 所选箱备料充足");
            Action=High?TEXT("瞄准下层料盘按E派工"):TEXT("瞄准此处按E派工");
        }
        else Action=High?TEXT("V选箱或制作台，再瞄下层料盘按E派工"):TEXT("瞄准料箱按V（也可选制作台），工地E派工");
    }
    else
    {
        if(Worker->FeedingSite.IsValid()){State=TEXT("伙伴进食中，保留施工任务");Action=FromBench?TEXT("可向制作台补料，无需重新派工"):TEXT("可向原箱补料，无需重新派工");}
        else if(Worker->Activity==ECreatureActivity::Rest){State=TEXT("伙伴休息中，满足需求后复工");Action=TEXT("J喂食 | P治疗 | 原任务保留");}
        else if(Worker->Cargo->Count()>0){State=FromBench?FString::Printf(TEXT("伙伴携料%d | 制作台可用%d"),Worker->Cargo->Count(),Stock):FString::Printf(TEXT("伙伴携料%d | 箱内材料%d"),Worker->Cargo->Count(),Stock);Action=TEXT("等待伙伴实际交付材料");}
        else if(ConstructionWork>=6 && !Worker->Construction->GetFinishWaitReason().IsEmpty())
        {
            State=TEXT("等待完工 | 已停工，条件满足后自动完成");
            Action=Worker->Construction->GetFinishWaitReason();
        }
        else if(Definition && StorageInventory->Count(EFrontierItem::Material)>=Definition->MaterialCost)
        {State=Worker->Construction->IsWorking()?TEXT("伙伴正在施工"):TEXT("材料已齐，等待施工站位");Action=TEXT("无需补料，保持工地净空");}
        else if(!Supply.Actor){State=TEXT("未指定有效料源");Action=TEXT("V选箱或制作台，再瞄工地E改派");}
        else if(FromBench)
        {
            State=Stock?FString::Printf(TEXT("制作台可用%d | 委托留%d"),Stock,Supply.Reserved):
                FString::Printf(TEXT("缺料等待 | 制作台可用0，委托留%d"),Supply.Reserved);
            Action=Stock?TEXT("等待伙伴取料，请留出通路"):Supply.Reserved?
                TEXT("瞄准原台按C，再E补料或Shift+回车撤单"):TEXT("瞄准原台按C再按E补料，自动继续");
            if(!Stock)
            {
                const auto* Workshop=Cast<AWorkStation>(Supply.Actor);
                const auto* Collector=UCompanionCargoComponent::Collector(Workshop);
                if(Collector && Collector->Cargo->PickupSite()==PersistentId)
                    Action=Collector->Cargo->Status();
                else if(!Supply.OrderShort && !Collector && Workshop && !Workshop->GetCraftHelper() && Supply.Demand().SingleSite==PersistentId)
                    Action=TEXT("原台C再E存料，或V选台\nL选跟随或空圃农工，对材料点Shift+E");
            }
        }
        else if(Definition && StorageInventory->Count(EFrontierItem::Material)<Definition->MaterialCost && Stock==0){State=TEXT("缺料等待 | 原箱材料0");Action=TEXT("E开原箱存材料，自动继续");}
        else {State=FString::Printf(TEXT("施工任务进行中 | 箱内材料%d"),Stock);Action=TEXT("等待伙伴靠近，保持工地净空");}
    }
    return FString::Printf(TEXT("%s | 材料%d/%d | 施工%.1f/6\n%s\n%s\n%s"),
        *Target,StorageInventory->Count(EFrontierItem::Material),Definition?Definition->MaterialCost:0,ConstructionWork,
        *State,*Action,Cancel);
}
