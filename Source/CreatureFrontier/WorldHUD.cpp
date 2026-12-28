#include "CFHUD.h"
#include "TransportReach.h"
#include "FrontierChinese.h"
#include "CFPlayerCharacter.h"
#include "CreatureCharacter.h"
#include "CreatureDefinition.h"
#include "CompanionPersonalityComponent.h"
#include "CompanionMemoryComponent.h"
#include "CompanionCargoComponent.h"
#include "CreatureAffinity.h"
#include "PlayerEquipmentComponent.h"
#include "PlayerPaceComponent.h"
#include "CaptureComponent.h"
#include "InventoryComponent.h"
#include "BaseBuildingComponent.h"
#include "WildEncounter.h"
#include "WorkStation.h"
#include "ConstructionSupply.h"
#include "ResourceNode.h"
#include "ResourceDefinition.h"
#include "ResearchComponent.h"
#include "StorageInteractionComponent.h"
#include "HomeModule.h"
#include "FarmCropComponent.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "FrontierOrientation.h"
#include "Camera/CameraComponent.h"

void ACFHUD::DrawWorldHUD(ACFPlayerCharacter* Player)
{
    const auto Green=FLinearColor(.5f,.95f,.65f),Blue=FLinearColor(.65f,.85f,1),Yellow=FLinearColor(1,.85f,.35f);
    int32 Companions=0,Working=0;for(TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)if(It->Tamer==Player->GetController()){++Companions;if(It->Activity==ECreatureActivity::Work)++Working;}
    DrawHUDPanel(Layout.Vitals,{
        {FString::Printf(TEXT("生命 %.0f/100 | 材料 %d"),Player->Health,Player->Inventory->Count(EFrontierItem::Material))},
        {FString::Printf(TEXT("捕捉器 %d | 药品 %d | 食物 %d"),Player->Inventory->Count(EFrontierItem::CaptureDevice),Player->Inventory->Count(EFrontierItem::Medicine),Player->Inventory->Count(EFrontierItem::Food))},
        {FString::Printf(TEXT("伙伴 %d | 工作中 %d"),Companions,Working),Green},
        {(Player->Pace->IsSlowWalking()?FString(TEXT("慢行 | ")):FString())+Player->GetCommandScopeText(),Green,2},
        {FString::Printf(TEXT("%s | 攻击 %.0f | 距离 %.1f米 | 护甲 %.0f%%"),Player->Equipment->GetState().bSpearEquipped?TEXT("长矛"):TEXT("徒手"),Player->GetPlayerAttackDamage(),Player->GetPlayerMeleeRange()/100,Player->Equipment->GetDamageReduction()*100)},
        {Player->Health<=0?FString(TEXT("已倒下：R 基地复活 | F9 读档")):FString::Printf(TEXT("右键 %s | 共鸣器 %d | 0 切换"),Player->CaptureComponent->UsesResonance()?TEXT("共鸣捕捉"):TEXT("普通捕捉"),Player->Inventory->Count(EFrontierItem::ResonanceDevice)),Yellow},
        {TEXT("F1 帮助 | C 背包 | Tab 队伍 | I 图鉴 | 退出键暂停")}});
    TArray<FFrontierHUDRow> Feedback={{Player->Feedback,Yellow,3}};
    if(Player->HasDeliverySelection())Feedback.Add({Player->GetDeliverySelectionStatus(),Green,2});
    // 临时帮工会给出两行返岗说明。只在需要时增高面板，给目标区留出原有间隔。
    FBox2D FeedbackBox=Layout.Feedback;
    if(Player->HasDeliverySelection())
    {
        const float Needed=MeasureHUDRows(Feedback,FeedbackBox.GetSize().X-2*Layout.Padding);
        FeedbackBox.Max.Y=FMath::Clamp(FeedbackBox.Min.Y+Needed,Layout.Feedback.Max.Y,
            FMath::Max(Layout.Feedback.Max.Y,Layout.Objective.Min.Y-Layout.Margin));
    }
    DrawHUDPanel(FeedbackBox,Feedback);
    auto* Creature=Player->TraceCreature();FString Alert;
    if(Player->Health<=0)Alert=TEXT("已倒下\nR 基地复活 | F9 读取存档");
    else if(Creature && Creature->bAlpha && Creature->Disposition!=ECreatureDisposition::Tamed && Creature->AlphaWindup>0)Alert=FString::Printf(TEXT("首领震地即将释放 %.1f秒\n请闪避或寻找掩体！"),Creature->AlphaWindup);
    else if(Player->IsMeleePending())Alert=TEXT("长矛蓄力中\n保持瞄准并靠近目标");
    else if(Player->GetRespawnProtectionRemaining()>0)Alert=FString::Printf(TEXT("复活保护 %.1f秒\n主动攻击将结束保护"),Player->GetRespawnProtectionRemaining());
    else if(Creature && Creature->Activity==ECreatureActivity::ReturnHome)Alert=TEXT("正在返回栖息地\n暂不可造成伤害或捕捉");
    if(!Alert.IsEmpty()){Audit.bAlert=true;DrawHUDPanel(Layout.Alert,{{Alert,FLinearColor(1,.5f,.3f),4}});}
    if(Audit.bInterface)return;
    const double ViewYaw=Player->FirstPersonCamera->GetComponentRotation().Yaw;
    const int32 BeforeCompass=Audit.TextLines;
    DrawHUDPanel(Layout.Compass,{{FString::Printf(TEXT("朝向：%s"),FrontierOrientation::Heading(ViewYaw)),Blue},
        {FrontierOrientation::HomeHint(Player->GetActorLocation(),ViewYaw,UBaseBuildingComponent::BaseOrigin()),Yellow}});
    Audit.CompassLines=Audit.TextLines-BeforeCompass;
    const float X=Canvas->ClipX*.5f,Y=Canvas->ClipY*.5f;DrawLine(X-6,Y,X+6,Y,FLinearColor::White);DrawLine(X,Y-6,X,Y+6,FLinearColor::White);
    DrawHUDPanel(Layout.Objective,{{Player->GetObjectiveStatus(),Green,2},{Player->GetObjectiveHint(),FLinearColor::White,2},{Player->GetObjectiveRewardText(),Yellow,2}});
    TArray<FFrontierHUDRow> Research={{Player->Research->GetHint(),Blue,2}};
    AWildEncounter* Nearest=nullptr;float Distance=1800;
    for(TActorIterator<AWildEncounter> It(GetWorld());It;++It)if(Player->GetDistanceTo(*It)<Distance){Distance=Player->GetDistanceTo(*It);Nearest=*It;}
    if(Nearest)Research.Add({Nearest->GetStatus(),Nearest->bBoss?Yellow:Green,2});DrawHUDPanel(Layout.Research,Research);
    TArray<FFrontierHUDRow> Rows;
    if(Player->Building->IsActive()){Audit.Context=EFrontierHUDContext::Building;Rows.Add({TEXT("建造模式"),Yellow});Rows.Add({Player->Building->GetHint(),Yellow,9});}
    else if(Player->Health<=0 && !Creature)Rows.Add({TEXT("倒下时无法交互，请先复活或读档"),Yellow,2});
    else if(Creature)
    {
        const bool Tamed=Creature->Disposition==ECreatureDisposition::Tamed;Audit.Context=Tamed?EFrontierHUDContext::Companion:EFrontierHUDContext::Wild;
        const FString Identity=Creature->Nickname.IsEmpty()?Creature->GetCreatureName():Creature->GetCreatureName()+TEXT(" / ")+Creature->GetSpeciesName();
        Rows.Add({Identity,Blue,2});Rows.Add({FString::Printf(TEXT("%s 等级%d | 生命 %.0f/%.0f"),Tamed?TEXT("伙伴"):TEXT("野生"),Creature->Level,Creature->Health,Creature->GetMaxHealth())});
        if(Player->Health<=0)Rows.Add({TEXT("倒下时无法交互，请先复活或读档"),Yellow,2});
        else if(Tamed && Creature->Health<=0)
        {
            Rows.Add({TEXT("伙伴已倒下，无法自行返家或执行指令"),Yellow,2});
            Rows.Add({Player->Inventory->Count(EFrontierItem::Medicine)>0?
                TEXT("P 使用1份药品救助，恢复40生命"):
                TEXT("缺少药品：回基地按2制作，再返回救助"),Yellow,2});
            Rows.Add({TEXT("救起后可按F跟随；R复活不会治疗伙伴"),Blue,2});
            if(Creature->CarriedFood>0 || Creature->CarriedSeeds>0 || Creature->Cargo->Count()>0)
                Rows.Add({FString::Printf(TEXT("携带食物 %d | 资源 %d | 种子 %d | Z 取回（6米）"),Creature->CarriedFood,Creature->Cargo->Count(),Creature->CarriedSeeds),Yellow});
        }
        else if(Tamed)
        {
            const FString Activity=FrontierChinese::Activity(Creature->Activity);
            Rows.Add({FString::Printf(TEXT("%s | 体力 %.0f | 饱食 %.0f | 经验 %d/%d"),*Activity,Creature->Stamina,Creature->Nutrition,Creature->Experience,Creature->Level*100),Green,2});
            Rows.Add({FString::Printf(TEXT("%s | %s %.1f秒"),*Creature->GetSpecialName(),Creature->SpecialWindupRemaining>0?TEXT("蓄力"):TEXT("冷却"),Creature->SpecialWindupRemaining>0?Creature->SpecialWindupRemaining:Creature->SpecialCooldownRemaining),Yellow,2});
            FString QuietReason,PlayReason;const bool Quiet=Player->CanInteractCompanion(Creature,false,QuietReason),Play=Player->CanInteractCompanion(Creature,true,PlayReason);
            Rows.Add({Quiet?(Play?FString(TEXT("Y 安静陪伴 / F6 玩耍（安全距离2.5米）")):FString(TEXT("Y 安静陪伴 | F6 暂不可用："))+PlayReason):FString(TEXT("陪伴暂不可用："))+QuietReason,Yellow,2});
            Rows.Add({TEXT("J 喂食 | P 治疗 | F 取消/跟随 | T 休息续工"),Yellow});
            Rows.Add({FString::Printf(TEXT("F8 %s / Q 集火 / G 技能"),Creature->bAvoidCombat?TEXT("避战：不自动护主"):TEXT("自动护主")),Yellow});
            Rows.Add({TEXT("F4 命名 / F7 归家回忆（安全空闲时）"),Yellow});
            const auto Job=Creature->GetGatheringStatus();if(!Job.IsEmpty())Rows.Add({Job,Yellow,2});
            if(Creature->FeedingSite.IsValid())Rows.Add({TEXT("寻找食物中，保留工作指派"),Yellow});
            else if(Creature->bResumeWorkAfterRest)Rows.Add({TEXT("自动休息：体力80 / 饱食20 / 生命80%后复工"),Yellow,2});
            if(Creature->HasMealRun() && Creature->HasPackedMeal())Rows.Add({TEXT("对准伙伴按Z取回并结束送餐（6米）"),Yellow});
            else if(!Creature->HasPackedMeal() && (Creature->CarriedFood>0 || Creature->CarriedSeeds>0 || Creature->Cargo->Count()>0))
                Rows.Add({FString::Printf(TEXT("携带食物 %d | 资源 %d | 种子 %d | Z 取回（6米）"),Creature->CarriedFood,Creature->Cargo->Count(),Creature->CarriedSeeds),Yellow});
            Rows.Add({FString::Printf(TEXT("亲密 %d/100 | 照料冷却 %.0f秒"),Creature->BondPoints,FMath::CeilToFloat(Creature->PettingCooldown)),Green});
            Rows.Add({Creature->Personality->GetSummary(),Blue});Rows.Add({Creature->Memory->GetSummary(),Blue,2});
            const auto RescueSummary=Creature->Memory->GetRescueSummary();if(!RescueSummary.IsEmpty())Rows.Add({RescueSummary,Blue,2});
        }
        else
        {
            if(Creature->Definition && Creature->Definition->PeacefulFoodCost>0 && !Creature->bAlpha)
                Rows.Add({FString::Printf(TEXT("J 和平结交：分享%d食物 | 健康、平静、安全，2.5米内"),Creature->Definition->PeacefulFoodCost),Green,2});
            Rows.Add({FString::Printf(TEXT("捕捉概率 %.0f%% | 右键捕捉 | Q 集火 | G 技能"),Player->CaptureComponent->CalculateCaptureChance(Creature)*100),Yellow,2});
            if(Creature->Activity==ECreatureActivity::ReturnHome)Rows.Add({TEXT("返回栖息地中：暂不可伤害或捕捉"),Yellow,2});
            if(Creature->bAlpha)Rows.Add({FString::Printf(TEXT("首领震地 | %s %.1f秒"),Creature->AlphaWindup>0?TEXT("即将释放"):TEXT("冷却"),Creature->AlphaWindup>0?Creature->AlphaWindup:Creature->AlphaCooldown),Yellow,2});
        }
        if(Creature->SlowRemaining>0 || Creature->GuardRemaining>0)Rows.Add({FString::Printf(TEXT("减速 %.1f秒 | 守护 %.1f秒"),Creature->SlowRemaining,Creature->GuardRemaining),Blue});
        Rows.Add({Tamed?CreatureAffinity::Describe(Creature->Definition):Player->GetGroupMatchupText(Creature),Blue,2});
    }
    else if(auto* Construction=AHomeModule::TraceConstruction(Player))
    {Audit.Context=EFrontierHUDContext::Facility;Rows.Add({TEXT("伙伴施工"),Blue});Rows.Add({Construction->ConstructionStatus(Player),Yellow,6});}
    else if(auto* Node=Player->TraceResource())
    {
        Audit.Context=EFrontierHUDContext::Resource;Rows.Add({TEXT("资源"),Blue});Rows.Add({Node->GetStatus(),Yellow,4});
        if(auto* Selected=Player->GetDeliveryWorkshop())
        {
            const auto Source=FConstructionSupply::Inspect(Selected);
            const auto Pending=Source.Demand();
            if(auto* Collector=UCompanionCargoComponent::Collector(Selected))
                Rows.Add({Collector->Cargo->Status()+TEXT("\nL选采集伙伴，F召回 | 对伙伴Z取回"),Green,3});
            else if(Node->Definition && Node->Definition->OutputItem==EFrontierItem::Material &&
                !Source.OrderShort && Pending.Shortfall && !Selected->GetCraftHelper())
                Rows.Add({Pending.SingleSite.IsValid()?
                    FString::Printf(TEXT("工地缺%d份 | E 连续采集\nL选跟随或空圃农工，Shift+E补一趟"),Pending.Shortfall):
                    FString(TEXT("多处工地待领料，请分开料源或亲自补料")),Green,2});
            else if(Selected->bCraftUsesLocalStock)
                Rows.Add({TEXT("E 连续采集 | L单选跟随伙伴，Shift+E补一趟"),Green,2});
        }
    }
    else if(auto* Crate=Player->Storage->TraceCrate())
    {
        Audit.Context=EFrontierHUDContext::Storage;Rows.Add({Player->GetDeliveryCrate()==Crate?TEXT("当前料箱"):TEXT("储物箱"),Blue});
        Rows.Add({FString::Printf(TEXT("材料%d | E开箱补料（3米）"),Crate->StorageInventory->Count(EFrontierItem::Material)),Yellow});
        Rows.Add({FString::Printf(TEXT("种子%d | 可供附近运输站伙伴补种"),Crate->StorageInventory->Count(EFrontierItem::Seeds)),Green,2});
        Rows.Add({TEXT("V选择料源／运输目标 | X拆除前清空"),Yellow,2});
    }
    else if(auto* Door=AHomeModule::TraceDoor(Player))
    {
        Audit.Context=EFrontierHUDContext::Door;
        Rows.Add({Door->DoorState==2?TEXT("木门 | 已开启"):TEXT("木门 | 已关闭"),Blue});
        Rows.Add({Door->DoorState==2?TEXT("E 关门（3米） | X 拆除"):TEXT("E 开门（3米） | X 拆除"),Yellow});
        Rows.Add({Door->DoorState==2?TEXT("等伙伴通过，退到门扇外再关门"):TEXT("伙伴到不了制作台？开门后会再找路"),Green,2});
    }
    else if(auto* Site=Player->TraceFacility())
    {
        Audit.Context=Site->RequiredSpecialty==EWorkSpecialty::Farming?EFrontierHUDContext::Garden:Site->IsFoodStore()?EFrontierHUDContext::FoodStore:EFrontierHUDContext::Facility;
        const auto Type=Site->RequiredSpecialty;
        const TCHAR* Name=Type==EWorkSpecialty::Farming?TEXT("农圃"):Type==EWorkSpecialty::Transport?TEXT("运输站"):
            Type==EWorkSpecialty::Feeding?TEXT("食槽"):Type==EWorkSpecialty::Crafting?TEXT("制作台"):TEXT("工作设施");
        Rows.Add({Name,Blue});
        if(Site->RequiredSpecialty==EWorkSpecialty::Transport)
        {
            Rows.Add({TEXT("取种补圃；粮食先补食槽，再按制作委托缺口备料"),Green,2});
            Rows.Add({TEXT("站点10米内每位伙伴留1份口粮（至少1份），不抽食槽"),Green,2});
            Rows.Add({TEXT("料源、农圃、食槽和制作设施须在10米内并留通路"),Yellow,2});
            Rows.Add({TEXT("C选制种配方，Shift+回车委托；C面板E打开设施备料"),Yellow,2});
        }
        if(Site->IsFoodStore())Rows.Add({FString::Printf(TEXT("食物 %d/30 | U 存入最多5份\nO 取最多5份 | Shift+O 取1份（6米）"),Site->StoredFood),Yellow,2});
        if(Site->RequiredSpecialty==EWorkSpecialty::Farming)
        {
            Rows.Add({Site->Crop->Status(),Green,3});
            for(TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
                if(It->Tamer==Player->GetController() && It->Cargo->ReturnFarm()==Site)
                {
                    Rows.Add({It->GetCreatureName()+TEXT(" 正在补料，交清后回来\n可按F2留种，暂不能拆圃"),Blue,2});
                    break;
                }
        }
        if(Site->bPlayerBuilt && Site->RequiredSpecialty==EWorkSpecialty::Crafting)
        {
            if(Site->CraftInventory && Site->CraftInventory->Count(EFrontierItem::Seeds)>0)
                Rows.Add({FString::Printf(TEXT("台内种子 %d | 派伙伴到运输站送种"),Site->CraftInventory->Count(EFrontierItem::Seeds)),Green,1});
            Rows.Add({Site->CraftStatus(),Green,3});
            Rows.Add({TransportReach::Describe(GetWorld(),Site->GetActorLocation()),Yellow,2});
            const auto Supply=FConstructionSupply::Inspect(Site);
            Rows.Add({FString::Printf(TEXT("%s | 施工可用%d | 委托留%d"),
                Player->GetDeliveryWorkshop()==Site?TEXT("已选料源"):TEXT("V选料源／收货"),Supply.Available(),Supply.Reserved),Yellow,2});
            if (auto* Collector=UCompanionCargoComponent::Collector(Site))
                Rows.Add({Collector->Cargo->Status()+(Collector->Cargo->ReturnFarm()?
                    TEXT("\n交清回原圃，余料随身 | F召回，Z取回"):
                    TEXT("\n交后跟随 | F召回，Z取回资源")),Green,3});
            else if (Site->GetCraftHelper())
                Rows.Add({TEXT("帮工中 | 完工或撤单后回原运输站\nF 召回帮工伙伴并取消返岗"),Green,2});
            else if (const auto Pending=Supply.Demand(); Pending.Shortfall && !Supply.OrderShort)
                Rows.Add({Pending.SingleSite.IsValid()?
                    FString::Printf(TEXT("工地缺%d份 | V选台，L选跟随或空圃农工\n对材料点Shift+E补一趟，或C再E存料"),Pending.Shortfall):
                    FString(TEXT("多处工地待领料，请分开料源或亲自补料")),Yellow,2});
            else if (Site->bCraftUsesLocalStock)
                Rows.Add({TEXT("Shift+E：空闲运输伙伴帮工后返岗\nV选台，L单选跟随伙伴，对资源Shift+E备料"),Yellow,2});
            else if(Site->SpareMeals()>0)Rows.Add({TEXT("V选台，L单选伙伴，对食槽Shift+E送1份"),Yellow,2});
            else Rows.Add({TEXT("选定后瞄准工地或资源点按E派工"),Yellow,2});
        }
        if(Type==EWorkSpecialty::Feeding && Site->bPlayerBuilt)
        {
            FString Status=TEXT("V选制作台，L单选空手伙伴\nShift+E 从台内送1份余粮（10米）");
            for(TActorIterator<ACreatureCharacter> It(GetWorld());It;++It)
                if(It->UsesMealStation(Site)){Status=It->GetCreatureName()+TEXT("：")+It->MealStatus();break;}
            Rows.Add({Status,Green,2});
            Rows.Add({TEXT("T 休息后续送 | F 召回 | 对伙伴Z取回"),Yellow,2});
        }
        else Rows.Add({TEXT("E 指派工作 | T 休息后续工 | F 跟随/取消"),Yellow,2});
    }
    if(!Rows.IsEmpty())
    {
        const float Height=FMath::Min(Layout.Context.GetSize().Y,MeasureHUDRows(Rows,Layout.Context.GetSize().X-2*Layout.Padding));
        auto Rect=Layout.Context;Rect.Min.Y=Rect.Max.Y-Height;DrawHUDPanel(Rect,Rows);
    }
}
