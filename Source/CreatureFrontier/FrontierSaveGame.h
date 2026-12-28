#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "CreatureTypes.h"
#include "InventoryComponent.h"
#include "CreatureJournalTypes.h"
#include "ObjectiveTypes.h"
#include "EquipmentTypes.h"
#include "HomeLayout.h"
#include "CompanionPersonalityComponent.h"
#include "CompanionMemoryComponent.h"
#include "FrontierSaveGame.generated.h"

class ACreatureCharacter;
class UCreatureDefinition;
class UResourceDefinition;

// 写盘与当前版本上限共用；历史迁移边界继续使用其原始版本号。
inline constexpr int32 FrontierCurrentSaveVersion=43;

USTRUCT()
struct FResourceSaveRecord
{
    GENERATED_BODY()
    UPROPERTY() FGuid Id;
    UPROPERTY() TSoftObjectPtr<UResourceDefinition> Definition;
    UPROPERTY() FTransform Transform;
    UPROPERTY() int32 Remaining=0;
    UPROPERTY() float HarvestCooldown=0;
    UPROPERTY() float RegrowRemaining=0;
};

USTRUCT()
struct FCreatureSaveRecord
{
    GENERATED_BODY()
    UPROPERTY() FGuid Id;
    UPROPERTY() FString Nickname;
    UPROPERTY() ECompanionPreference Preference=ECompanionPreference::None;
    UPROPERTY() bool bPreferenceDiscovered=false;
    // 保存原始字节：按枚举名称反序列化可能在快照校验前，将未知名称
    // 转成合法的 None 默认值，导致校验无法拒绝异常数据。
    UPROPERTY() uint8 CrystalJourney=0;
    UPROPERTY() uint8 RescueJourney=0;
    UPROPERTY() uint8 CombatStance=0;
    UPROPERTY() FName RescueSource;
    UPROPERTY() TSoftClassPtr<ACreatureCharacter> CreatureClass;
    UPROPERTY() TSoftObjectPtr<UCreatureDefinition> Definition;
    UPROPERTY() FTransform Transform;
    UPROPERTY() float Health = 100.0f;
    UPROPERTY() int32 Level = 1;
    UPROPERTY() int32 Experience = 0;
    UPROPERTY() float Stamina = 100.0f;
    UPROPERTY() float Nutrition = 100;
    UPROPERTY() float AutoFeedCooldown = 0;
    UPROPERTY() bool bResumeWorkAfterRest = false;
    UPROPERTY() float SpecialCooldown = 0.0f;
    // 兼容带名称的旧记录：缺字段时修订为0；新写档使用1并精确保留剩余冷却。
    UPROPERTY() uint8 CombatCooldownVersion = 0;
    UPROPERTY() float MeleeCooldown = 0.0f;
    UPROPERTY() bool bOwned = false;
    UPROPERTY() int32 CarriedFood=0;
    // 版本40：指定食槽的一趟送餐。取餐前工作点是台子，取餐后工作点就是食槽。
    UPROPERTY() FGuid MealTroughId;
    UPROPERTY() bool bPackedMeal=false;
    // 旧记录缺字段时为0，不补发种子；修订1允许保留取消任务后的携种。
    UPROPERTY() uint8 SeedCargoVersion=0;
    UPROPERTY() int32 CarriedSeeds=0;
    UPROPERTY() int32 BondPoints=0;
    UPROPERTY() float PettingCooldown=0;
    UPROPERTY() ECreatureDisposition Disposition = ECreatureDisposition::Wild;
    UPROPERTY() ECreatureActivity Activity = ECreatureActivity::Idle;
    UPROPERTY() FName WorkSiteName;
    UPROPERTY() FGuid WorkSiteId;
    UPROPERTY() FGuid FieldResourceId;
    UPROPERTY() FGuid ConstructionModuleId;
    UPROPERTY() TMap<EFrontierItem,int32> CargoItems;
    UPROPERTY() FGuid DeliveryCrateId;
    // 与箱子目标互斥；旧档缺字段时不建立设施回运任务。
    UPROPERTY() FGuid DeliveryWorkshopId;
    // 配方单趟对应制作台修订4；工地补料对应修订5，额外锁定原工地。旧运输保持原循环。
    UPROPERTY() FName PickupRecipe;
    UPROPERTY() int32 PickupLimit=0;
    UPROPERTY() FGuid PickupSiteId;
    // 仅借调农工为工地补料时写入。老档和普通跟随伙伴都不推断返岗意图。
    UPROPERTY() FGuid PickupFarmId;
    UPROPERTY() bool bReturningCargo=false;
    UPROPERTY() FName EncounterId;
    UPROPERTY() bool bAlpha = false;
    UPROPERTY() float AlphaCooldown = 3;
    UPROPERTY() bool bHasHabitat = false;
    UPROPERTY() FVector HabitatHome = FVector::ZeroVector;
    UPROPERTY() float RoamRadius = 250;
    UPROPERTY() float LeashRadius = 1000;
};

USTRUCT()
struct FLootSaveRecord
{
    GENERATED_BODY()
    UPROPERTY() FTransform Transform;
    UPROPERTY() int32 Materials = 0;
    UPROPERTY() int32 Medicine = 0;
};

USTRUCT()
struct FFacilitySaveRecord
{
    GENERATED_BODY()
    UPROPERTY() FTransform Transform;
    UPROPERTY() FGuid Id;
    UPROPERTY() EWorkSpecialty Specialty = EWorkSpecialty::Gathering;
    UPROPERTY() int32 StoredFood = 0;
    UPROPERTY() int32 Seeds=0;
    UPROPERTY() bool bPlanted=false;
    UPROPERTY() float GrowthWork=0;
    // 独立记录修订：旧设施默认没有加工委托，不补发任何材料或产物。
    UPROPERTY() int32 CraftRevision=0;
    // 修订 3：只在本单有帮工时写入成对编号。旧程序会拒绝未知修订，不会悄悄丢失返岗约定。
    UPROPERTY() FGuid CraftHelperId;
    UPROPERTY() FGuid CraftReturnPostId;
    UPROPERTY() FGuid CraftCollectorId;
    // 修订 6：与备料伙伴的原农圃成对保存，避免损坏时悄悄改为普通跟随。
    UPROPERTY() FGuid CollectorFarmId;
    UPROPERTY() FName CraftRecipe;
    UPROPERTY() float CraftWork=0;
    // 设施物资独立修订；旧档默认空库存，不从玩家背包复制或补发。
    UPROPERTY() uint8 CraftStockRevision=0;
    UPROPERTY() TMap<EFrontierItem,int32> CraftStock;
    UPROPERTY() bool bCraftUsesLocalStock=false;
};

UCLASS()
class CREATUREFRONTIER_API UFrontierSaveGame : public USaveGame
{
    GENERATED_BODY()
public:
    // 旧存档可能在属性等于类默认值时省略该属性。
    // 固定引入携带物前的回退版本；写档时显式设置当前版本，
    // 防止未来默认值变化导致无版本标记的旧档被错误解释。
    UPROPERTY() int32 FormatVersion = 21;
    UPROPERTY() FResearchProgress Research;
    UPROPERTY() TArray<FHomeModuleRecord> HomeModules;
    UPROPERTY() TArray<FResourceSaveRecord> ResourceNodes;
    UPROPERTY() FPlayerEquipmentState Equipment;
    UPROPERTY() FFrontierObjectiveProgress Objectives;
    UPROPERTY() TArray<FCreatureJournalEntry> Journal;
    UPROPERTY() FString MapName;
    UPROPERTY() FTransform PlayerTransform;
    UPROPERTY() FRotator ViewRotation;
    UPROPERTY() float Health = 100.0f;
    UPROPERTY() int32 Resources = 0;
    UPROPERTY() TMap<EFrontierItem, int32> InventoryStacks;
    UPROPERTY() TArray<FCreatureSaveRecord> Creatures;
    UPROPERTY() TMap<FName, float> EncounterTimers;
    UPROPERTY() TArray<FLootSaveRecord> Loot;
    UPROPERTY() TArray<FFacilitySaveRecord> Facilities;
};
