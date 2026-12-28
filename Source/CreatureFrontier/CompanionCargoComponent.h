#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FrontierItems.h"
#include "CompanionCargoComponent.generated.h"
class AHomeModule;
class AResourceNode;
class ACreatureCharacter;
class UFrontierSaveGame;
class AWorkStation;
struct FFacilitySaveRecord;
class ACFPlayerCharacter;
struct FCreatureSaveRecord;

UCLASS()
class CREATUREFRONTIER_API UCompanionCargoComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    static constexpr int32 Capacity=3;
    int32 Count() const;
    bool HasOrder() const { return bOrdered; }
    bool IsReturning() const { return bReturning; }
    AHomeModule* GetTarget() const;
    AActor* GetDestination() const;
    bool Assign(AHomeModule* Crate,ACFPlayerCharacter* Hero);
    bool AssignWorkshop(AWorkStation* Workshop,ACFPlayerCharacter* Hero);
    bool IsPickup() const { return PickupLimit>0; }
    FGuid PickupSite() const { return PickupSiteId; }
    AWorkStation* ReturnFarm() const;
    bool HasFarmShift() const { return !PickupFarm.IsExplicitlyNull(); }
    bool CanBorrowFarmer() const;
    bool BeginPickup(AResourceNode* Node,AWorkStation* Workshop,ACFPlayerCharacter* Hero);
    void EndPickup();
    static ACreatureCharacter* Collector(const AWorkStation* Workshop);
    static bool ValidatePickups(const UFrontierSaveGame& Save);
    void CancelOrder();
    bool ValidateOrder();
    bool TickDelivery(float DeltaSeconds,ACFPlayerCharacter* Hero);
    bool CanReceive(EFrontierItem Item) const;
    bool Recover(ACFPlayerCharacter* Hero);
    FString Status() const;
    void WriteSnapshot(FCreatureSaveRecord& Record) const;
    void RestoreSnapshot(const FCreatureSaveRecord& Record,AHomeModule* Target,AWorkStation* Workshop=nullptr,AWorkStation* Farm=nullptr);
    static bool ValidateSnapshot(const FCreatureSaveRecord& Record,AHomeModule* Target,const FFacilitySaveRecord* Workshop=nullptr);
private:
    friend class AResourceNode;
    // 一趟只认下令时的制作台、委托和可选的工地，不因玩家取料而增加上限。
    FName PickupRecipe;
    FGuid PickupSiteId;
    TWeakObjectPtr<AWorkStation> PickupFarm;
    bool FinishSupply();
    int32 PickupLimit=0;
    int32 PickupDemand() const;
    bool Receive(EFrontierItem Item);
    bool AssignDestination(AActor* Target,ACFPlayerCharacter* Hero);
    TWeakObjectPtr<AActor> Destination;
    bool bOrdered=false, bReturning=false, bFull=false;
    double Expires=0;
    float Retry=0;
};
