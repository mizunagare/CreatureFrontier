#pragma once
#include "CoreMinimal.h"
#include "NavRelevantComponent.h"
#include "HomePassageNavigation.generated.h"

// 只提高门口周围导航切片的采样密度，不修改区域类型、通行代价、碰撞或角色半径。
UCLASS()
class UHomePassageNavigation final : public UNavRelevantComponent
{
    GENERATED_BODY()
public:
    virtual void CalcAndCacheBounds() const override;
    virtual void GetNavigationData(FNavigationRelevantData& Data) const override;
};
