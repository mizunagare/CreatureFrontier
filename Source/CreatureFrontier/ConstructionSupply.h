#pragma once
#include "CoreMinimal.h"

class AHomeModule;
class UFrontierSaveGame;
class UInventoryComponent;

// 多个工地可以共用材料，不能把同一份库存重复抵扣。只有一个工地尚需领料时才允许对它补一趟。
struct FWorkshopDemand
{
    int32 Assigned=0;
    int32 Waiting=0;
    int32 Transit=0;
    int32 Unfilled=0;
    int32 Shortfall=0;
    FGuid SingleSite;
};

// 只在当前帧内读取指定实体，不复制库存，也不把“最近的设施”当作替代料源。
struct FConstructionSupply
{
    static constexpr uint8 CrateKind=0;
    static constexpr uint8 WorkshopKind=1;
    AActor* Actor=nullptr;
    UInventoryComponent* Inventory=nullptr;
    FGuid Id;
    uint8 Kind=CrateKind;
    int32 Reserved=0;
    int32 OrderShort=0; // 缺多少材料才留足当前委托；负数表示配方不可用。
    int32 Available() const;
    FWorkshopDemand Demand() const;
    FString WorkshopHint() const;
    static FConstructionSupply Inspect(AActor* Candidate);
    static FConstructionSupply Resolve(const AHomeModule& Site);
    static bool ValidSources(const UFrontierSaveGame& Save);
};
