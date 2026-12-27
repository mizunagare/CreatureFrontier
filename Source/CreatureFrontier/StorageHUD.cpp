#include "CFHUD.h"
#include "CFPlayerCharacter.h"
#include "StorageInteractionComponent.h"
#include "WorkStation.h"
#include "ConstructionSupply.h"
#include "InventoryComponent.h"
#include "CraftingCatalog.h"
#include "Engine/Canvas.h"

void ACFHUD::DrawStorage(ACFPlayerCharacter* Player)
{
    auto* Stock=Player->Storage->GetInventory(); auto* Workshop=Player->Storage->GetWorkshop();
    const auto* Catalog=UCraftingCatalog::Load(); if(!Stock || !Catalog) return;
    const float Left=Canvas->ClipX-488;
    const int32 ItemCount=static_cast<int32>(EFrontierItem::Count);
    const float RowHeight=FMath::Clamp((Canvas->ClipY-260.f)/ItemCount,26.f,38.f);
    const float FooterY=106.f+ItemCount*RowHeight;
    // 表头与数值共用列坐标，不能用空格推算中文字体宽度。
    const float BackpackX=Left+240.f, CrateX=Left+346.f;
    DrawRect(FLinearColor(.015f,.025f,.04f,.98f),Left,18,470,FooterY+108.f);
    DrawText(Workshop?TEXT("制作设施库存 | E关闭 | 世界仍在运行"):TEXT("储物箱 | E 关闭 | 世界仍在运行"),FLinearColor::Yellow,Left+14,32);
    DrawText(TEXT("物品"),FLinearColor::White,Left+16,68);
    DrawText(TEXT("背包"),FLinearColor::White,BackpackX,68);
    DrawText(Workshop?TEXT("设施内 / 999"):TEXT("箱内 / 999"),FLinearColor::White,CrateX,68);
    for(int32 Index=0;Index<ItemCount;++Index)
    {
        const auto Item=static_cast<EFrontierItem>(Index);
        if(Index==Player->Storage->GetSelection()) DrawRect(FLinearColor(.08f,.26f,.32f,1),Left+8,96+Index*RowHeight,454,RowHeight-2);
        DrawText(UCraftingCatalog::ItemName(Item),FLinearColor::White,Left+16,104+Index*RowHeight);
        DrawText(FString::FromInt(Player->Inventory->Count(Item)),FLinearColor::Yellow,BackpackX,104+Index*RowHeight);
        DrawText(FString::FromInt(Stock->Count(Item)),FLinearColor::Yellow,CrateX,104+Index*RowHeight);
    }
    DrawText(TEXT("上下选择 | 回车存入1个"),FLinearColor::White,Left+14,FooterY);
    DrawText(TEXT("退格键 取出1个"),FLinearColor::White,Left+14,FooterY+26);
    DrawText(TEXT("右方向键整组存入 | 左方向键整组取出"),FLinearColor::White,Left+14,FooterY+52);
    DrawText(Workshop?TEXT("整组需足够容量 | 拆除前取空 | F5 保存"):TEXT("整组转移仅在容量足够时进行。F5 保存。"),FLinearColor::Green,Left+14,FooterY+78);
    if(Workshop)DrawText(FConstructionSupply::Inspect(Workshop).WorkshopHint(),FLinearColor::Yellow,Left+14,FooterY+104);
    else DrawText(TEXT("拆除前请先清空箱子。"),FLinearColor::Green,Left+14,FooterY+104);
}
