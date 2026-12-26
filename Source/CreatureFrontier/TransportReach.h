#pragma once

#include "CoreMinimal.h"

class UWorld;

namespace TransportReach
{
    // 运输站按两设施中心的空间直线距离选目标，区别于基地配方的水平距离。
    inline constexpr float Radius=1000.f;
    FString Describe(UWorld* World,const FVector& Location);
}
