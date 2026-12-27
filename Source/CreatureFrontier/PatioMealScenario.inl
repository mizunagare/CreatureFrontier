// 从双门关好的实付加工档出发。玩家走出去选台和伙伴，回屋后对食槽发令。
// 按真实消耗核算一份食物：台内、餐盒、食槽、背包、已进食恰有一处。
struct FPatioMeal : FPatioLatch
{
    enum class ERun { Pack, Serve, Recall, Return, After, Rules, Full, Pre, Rest };
    ERun Run=ERun::Pack;
    bool FedWorker=false,FedFarmer=false,FarmerFirst=false;
    FVector TroughAim()const{return Trough->GetActorLocation()+FVector(0,0,30);}
    bool Packed()const
    {
        return Pet->HasMealRun() && Pet->HasPackedMeal() && Pet->CarriedFood==1 && Pet->WorkSite==Trough.Get() &&
            Pet->Activity==ECreatureActivity::Work && !Pet->bResumeWorkAfterRest;
    }
    bool Recalled()const
    {
        return !Pet->HasMealRun() && Pet->HasPackedMeal() && Pet->CarriedFood==1 && !Pet->WorkSite &&
            Pet->Activity==ECreatureActivity::Follow && !Pet->bResumeWorkAfterRest;
    }
    bool MealLedger()
    {
        if(!Post.IsValid() || !Trough.IsValid() || Trough->PersistentId!=TroughId || Post->PersistentId!=PostId ||
            !CheckPatio() || !RoomIntact() || Farmer->Experience!=50 || Farm->Crop->IsOccupied() || Farm->StoredFood ||
            Farmer->CarriedFood || Farmer->CarriedSeeds || Farmer->Cargo->Count() || Farmer->HasMealRun() ||
            Pet->CarriedSeeds || Pet->GetCraftReturnPost() || Pet->Cargo->HasOrder() || Pet->Cargo->Count() ||
            Pet->GetFieldResource() || Pet->Construction->GetSite() || Pet->Experience!=35 ||
            Crate->StorageInventory->Count(Material) || Hero->Inventory->Count(Material)!=4 || Hero->Inventory->Count(Seeds) ||
            !Craft->GetActorTransform().Equals(SideBench(),.1) || Craft->CraftInventory->Count(Fiber) ||
            Craft->CraftInventory->Count(Seeds) || Craft->CraftInventory->Count(Material) || Craft->CraftWork ||
            !Craft->CraftRecipeId.IsNone() || Craft->bCraftUsesLocalStock || West->DoorState!=1)return false;
        for(auto* Who:{Pet.Get(),Farmer.Get()})
        {
            const bool Worker=Who==Pet.Get();
            float& Before=Worker?PreviousNutrition:PreviousFarmerNutrition;
            if(Who->Nutrition>Before+.01f)
            {
                if(FedWorker || FedFarmer || Who->Nutrition-Before<34.5f || Who->Nutrition-Before>35.01f ||
                    Who->GetDistanceTo(Trough.Get())>220 || Trough->StoredFood || Pet->HasMealRun() ||
                    Site->DoorState!=2 || Run!=ERun::Serve)return false;
                FedWorker=Worker;
                FedFarmer=!Worker;
                UE_LOG(LogTemp,Display,TEXT("CF_MEAL_EAT PASS diner=%s delta=%.3f dist=%.1f"),
                    *Who->PersistentId.ToString(),Who->Nutrition-Before,Who->GetDistanceTo(Trough.Get()));
            }
            Before=Who->Nutrition;
        }
        return Craft->CraftInventory->Count(Food)+Pet->CarriedFood+Trough->StoredFood+Hero->Inventory->Count(Food)+
            int32(FedWorker)+int32(FedFarmer)==1 && Pet->CarriedFood==int32(Pet->HasPackedMeal());
    }

    bool StartMeal()
    {
        const auto* Args=FCommandLine::Get();
        if(FParse::Param(Args,TEXT("CFMealServe")))Run=ERun::Serve;
        if(FParse::Param(Args,TEXT("CFMealRecall")))Run=ERun::Recall;
        if(FParse::Param(Args,TEXT("CFMealReturn")))Run=ERun::Return;
        if(FParse::Param(Args,TEXT("CFMealAfter")))Run=ERun::After;
        if(FParse::Param(Args,TEXT("CFMealRules")))Run=ERun::Rules;
        Fitted=true;Moved=true;
        if(!BindRoom())return false;
        PreviousNutrition=Pet->Nutrition;PreviousFarmerNutrition=Farmer->Nutrition;StandStamina=Pet->Stamina;
        const auto* Snapshot=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("FrontierSlot"),0));
        const auto* Worker=Snapshot?Snapshot->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;}):nullptr;
        const auto* Grower=Snapshot?Snapshot->Creatures.FindByPredicate([this](const auto& R){return R.Id==FarmerId;}):nullptr;
        if(FParse::Param(Args,TEXT("CFMealFull")))Run=ERun::Full;
        if(FParse::Param(Args,TEXT("CFMealPre")))Run=ERun::Pre;
        if(FParse::Param(Args,TEXT("CFMealRest")))Run=ERun::Rest;
        const bool First=Run==ERun::Pack || Run==ERun::Rules || Run==ERun::Recall;
        const bool Active=Run==ERun::Serve || Run==ERun::Full || Run==ERun::Pre || Run==ERun::Rest;
        if(!Worker || !Grower || Hero->HasDeliverySelection() || Site->DoorState!=(Run==ERun::After?2:1) ||
            !Snapshot->PlayerTransform.GetLocation().Equals(LastH,.1) || !Worker->Transform.GetLocation().Equals(LastP,.1) ||
            !Grower->Transform.GetLocation().Equals(LastFarmer,.1) || !FMath::IsNearlyEqual(Worker->Nutrition,PreviousNutrition) ||
            !FMath::IsNearlyEqual(Grower->Nutrition,PreviousFarmerNutrition) || !FMath::IsNearlyEqual(Worker->Stamina,StandStamina) ||
            Worker->WorkSiteId!=(Pet->WorkSite?Pet->WorkSite->PersistentId:FGuid()) || Worker->Activity!=Pet->Activity ||
            Worker->MealTroughId!=(Active?TroughId:FGuid()) || Worker->bPackedMeal!=Pet->HasPackedMeal() ||
            (First?!FinalMeal():Run==ERun::Pre?!OrderRestored():Run==ERun::Rest?!RestingMeal():Active?!Packed():Run==ERun::Return?!Recalled():Pet->HasMealRun()) ||
            // 40 起才可能有在途餐食；旧输入必须保留原版本，任务读回后写出的新档另验当前版本。
            Snapshot->FormatVersion<(First?39:40) || Snapshot->FormatVersion>FrontierCurrentSaveVersion)
            return Finish(false,TEXT("meal-source"));
        if(Run==ERun::Pre)Phase=6;
        if(Run==ERun::After)
        {
            // 已就餐者的饱食上升在前一进程逐帧验过；本次读回禁止再产生另一份食物。
            FedWorker=Worker->Nutrition>Grower->Nutrition;
            FedFarmer=!FedWorker;
            if(FMath::Max(Worker->Nutrition,Grower->Nutrition)<45 || Pet->WorkSite ||
                Pet->Activity!=ECreatureActivity::Follow)return Finish(false,TEXT("meal-after-source"));
        }
        if(!MealLedger())return Finish(false,TEXT("meal-first-ledger"));
        UE_LOG(LogTemp,Display,TEXT("CF_MEAL_SOURCE PASS active=%d packed=%d version=%d worker=%.3f farmer=%.3f target=%s"),
            Active,Worker->bPackedMeal,Snapshot->FormatVersion,Pet->Nutrition,Farmer->Nutrition,*TroughId.ToString());
        return true;
    }

    bool SaveMeal(const TCHAR* Slot,const TCHAR* Reason)
    {
        if(!MealLedger() || !Hero->SaveProgress(Slot))return Finish(false,TEXT("meal-save"));
        const auto* Saved=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot,0));
        const auto* Worker=Saved?Saved->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;}):nullptr;
        if(!Worker || Saved->FormatVersion!=FrontierCurrentSaveVersion || Worker->bPackedMeal!=Pet->HasPackedMeal() ||
            Worker->MealTroughId!=(Pet->HasMealRun()?TroughId:FGuid()) || Worker->CarriedFood!=Pet->CarriedFood ||
            Worker->WorkSiteId!=(Pet->WorkSite?Pet->WorkSite->PersistentId:FGuid()))return Finish(false,TEXT("meal-written"));
        UE_LOG(LogTemp,Display,TEXT("CF_MEAL_SAVED PASS version=%d active=%d packed=%d stock=%d bag=%d eaten=%d"),
            Saved->FormatVersion,Pet->HasMealRun(),Pet->HasPackedMeal(),Trough->StoredFood,Hero->Inventory->Count(Food),FedFarmer || FedWorker);
        return Finish(true,Reason);
    }
    bool OpenRoom()
    {
        Face(FVector(0,-200,100));
        return Site->DoorState==1 && AHomeModule::TraceDoor(Hero)==Site.Get() && CFInputQA::Press(Hero,EKeys::E) &&
            Site->DoorState==2 && DoorShape(true);
    }
    bool CheckSharedTable()
    {
        auto* Snapshot=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("PatioMealOrder"),0));
        if(!Snapshot)return false;
        auto* Table=Snapshot->Facilities.FindByPredicate([this](const auto& R){return R.Id==CraftId;});
        auto* Helper=Snapshot->Creatures.FindByPredicate([this](const auto& R){return R.Id==FarmerId;});
        auto* Runner=Snapshot->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;});
        if(!Table || !Helper || !Runner || Runner->MealTroughId!=TroughId || Runner->WorkSiteId!=CraftId)return false;
        // 仅在内存副本中构造帮工与取餐共用工作点；不把虚构的返岗意图写回家园。
        Helper->WorkSiteId=CraftId;
        Helper->WorkSiteName=Runner->WorkSiteName;
        Table->CraftRevision=3;Table->bCraftUsesLocalStock=true;
        Table->CraftHelperId=FarmerId;Table->CraftReturnPostId=PostId;
        Table->CraftRecipe=TEXT("PlantingSeeds");
        Table->CraftStock.Add(Food,2);
        Table->CraftStock.Add(Fiber,1);
        if(!AWorkStation::ValidateCraftReliefs(*Snapshot) || !ACreatureCharacter::ValidateMealRuns(*Snapshot))return false;
        Runner->MealTroughId.Invalidate();
        if(AWorkStation::ValidateCraftReliefs(*Snapshot))return false;
        Runner->MealTroughId=TroughId;
        Table->CraftHelperId=PetId;
        if(ACreatureCharacter::ValidateMealRuns(*Snapshot))return false;
        UE_LOG(LogTemp,Display,TEXT("CF_MEAL_HELPER PASS sameBench=1 twoJobs=1 conflict=0"));
        return true;
    }

    bool FaultChecks()
    {
        if(!Packed() || !Hero->SaveProgress(TEXT("MealGood")))return false;
        const auto* Original=Cast<UFrontierSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("MealGood"),0));
        TArray<uint8> Before;
        if(!Original || !UGameplayStatics::LoadDataFromSlot(Before,TEXT("MealGood"),0))return false;
        for(int32 I=0;I<14;++I)
        {
            auto* Bad=DuplicateObject<UFrontierSaveGame>(Original,GetTransientPackage());
            auto* Worker=Bad->Creatures.FindByPredicate([this](const auto& R){return R.Id==PetId;});
            if(!Worker)return false;
            switch(I)
            {
                case 0:Worker->MealTroughId=FGuid::NewGuid();break;
                case 1:Worker->WorkSiteId=CraftId;break;
                case 2:Worker->CarriedFood=2;break;
                case 3:Worker->CarriedFood=0;break;
                case 4:Worker->bPackedMeal=false;break;
                case 5:Worker->MealTroughId=FarmId;Worker->WorkSiteId=FarmId;break;
                case 6:Worker->Activity=ECreatureActivity::Follow;break;
                case 7:Worker->Activity=ECreatureActivity::Rest;break;
                case 8:Worker->ConstructionModuleId=NorthRecord.Id;break;
                case 9:Worker->CargoItems.Add(Material,1);break;
                case 10:Worker->CarriedSeeds=1;break;
                case 11:Bad->FormatVersion=39;break;
                case 12:{auto Copy=*Worker;Copy.Id=FGuid::NewGuid();Bad->Creatures.Add(Copy);break;}
                case 13:Worker->MealTroughId.Invalidate();break;
            }
            TArray<uint8> After;
            if(ACreatureCharacter::ValidateMealRuns(*Bad) || !UGameplayStatics::SaveGameToSlot(Bad,TEXT("MealFault"),0) ||
                Hero->LoadProgress(TEXT("MealFault")) || !Pet.IsValid() || !Craft.IsValid() || !Packed() ||
                !Hero->SaveProgress(TEXT("MealAfterFault")) || !UGameplayStatics::LoadDataFromSlot(After,TEXT("MealAfterFault"),0) ||
                Before!=After)
            {UE_LOG(LogTemp,Error,TEXT("CF_MEAL_INVALID index=%d"),I);return false;}
        }
        for(int32 I=0;I<3;++I)
        {
            if(!I)Pet->WorkSite=Farm.Get();
            if(I==1)Pet->CarriedFood=0;
            if(I==2)Pet->CarriedSeeds=1;
            const bool Protected=!Hero->SaveProgress(TEXT("MealGood")) && Hero->Feedback.Contains(TEXT("原存档未覆盖"));
            Pet->WorkSite=Trough.Get();Pet->CarriedFood=1;Pet->CarriedSeeds=0;
            TArray<uint8> After;
            if(!Protected || !UGameplayStatics::LoadDataFromSlot(After,TEXT("MealGood"),0) || Before!=After || !MealLedger())return false;
        }
        UE_LOG(LogTemp,Display,TEXT("CF_MEAL_INVALID PASS read=14 write=3 unchanged=1"));
        return true;
    }

    // 故障注入只在独立测试槽内运行，不将测试增加的食物或休息数值输出到试玩存档。
    bool TryOrders()
    {
        Face(TroughAim());
        if(Hero->TraceFacility()!=Trough.Get() || !FinalMeal() || Craft->SpareMeals()!=1 || Hero->GetDeliveryWorkshop()!=Craft.Get())
            return false;
        Craft->CraftRecipeId=TEXT("PlantingSeeds");
        Craft->bCraftUsesLocalStock=true;
        if(Craft->SpareMeals()!=0 || !CFInputQA::ShiftPress(Hero,EKeys::E) || Pet->HasMealRun() ||
            !Hero->Feedback.Contains(TEXT("委托用的食物")) || Craft->CraftInventory->Count(Food)!=1)return false;
        if(!Craft->CraftInventory->AddItem(Food,1) || Craft->SpareMeals()!=1 || !Craft->CraftInventory->Consume(Food,1))return false;
        Craft->CraftRecipeId=NAME_None;Craft->bCraftUsesLocalStock=false;
        if(!Trough->AdjustFoodStock(30) || !CFInputQA::ShiftPress(Hero,EKeys::E) || Pet->HasMealRun() ||
            !Hero->Feedback.Contains(TEXT("食槽已满")) || Craft->SpareMeals()!=1 || !Trough->AdjustFoodStock(-30))return false;
        if(!FinalMeal() || !MealLedger())return false;
        UE_LOG(LogTemp,Display,TEXT("CF_MEAL_COST PASS reserved=1 spare=1 full=30 unchanged=1"));
        return true;
    }

    bool OrderRestored()const
    {
        return Pet->HasMealRun() && Pet->UsesMealStation(Trough.Get()) && !Pet->HasPackedMeal() &&
            !Pet->CarriedFood && Pet->WorkSite==Craft.Get() && Pet->Activity==ECreatureActivity::Work &&
            !Pet->bResumeWorkAfterRest && Craft->SpareMeals()==1;
    }

    bool ReloadMeal(const TCHAR* Slot)
    {
        const FGuid TargetId=TroughId;
        if(!Hero->LoadProgress(Slot) || !Bind() || !BindRoom() || TroughId!=TargetId || Hero->HasDeliverySelection())return false;
        if(!LastH.Equals(Hero->GetActorLocation(),.1) || !LastP.Equals(Pet->GetActorLocation(),.1) ||
            !LastFarmer.Equals(Farmer->GetActorLocation(),.1))return false;
        PreviousNutrition=Pet->Nutrition;PreviousFarmerNutrition=Farmer->Nutrition;
        return MealLedger();
    }

    bool LateOrder()
    {
        if(LastTime-At>4 || !Craft.IsValid() || Craft->CraftInventory->Count(Food)!=1 || Craft->SpareMeals() ||
            Trough->StoredFood || Pet->CarriedFood || Pet->HasPackedMeal() || Pet->Experience!=35 || Craft->CraftWork)
            return Finish(false,TEXT("meal-late-ledger"));
        if(Pet->HasMealRun())return true;
        if(Pet->Activity!=ECreatureActivity::Follow || Pet->WorkSite || !Hero->Feedback.Contains(TEXT("空手返回")) ||
            !ReloadMeal(TEXT("PatioMealOrder")) || !OrderRestored())return Finish(false,TEXT("meal-late-reload"));
        UE_LOG(LogTemp,Display,TEXT("CF_MEAL_LATE PASS table=1 carried=0 canceled=1 restored=1"));
        Phase=6;At=LastTime;return true;
    }

    bool Boundaries()
    {
        if(Phase==7)
        {
            if(!Packed() || !MealLedger())return Finish(false,TEXT("meal-rules-pack"));
            if(LastTime-At<3)return true;
            if(!SealedRoute() || !CheckSharedTable() || !FaultChecks() || Hero->Building->DismantleStation(Trough.Get()) ||
                !Hero->Feedback.Contains(TEXT("正在送餐")) || !Packed() || !MealLedger())
                return Finish(false,TEXT("meal-rules-guard"));
            if(!Hero->SaveProgress(TEXT("PatioMealGuard")))return Finish(false,TEXT("meal-rules-clean"));
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_GUARD PASS trough=1 protected=1 xp=35"));
            return Finish(true,TEXT("meal-guard"));
        }
        return Finish(false,TEXT("meal-rule-phase"));
    }

    bool FullTrough()
    {
        if(Phase==-1)
        {
            if(!Packed() || !MealLedger())return Finish(false,TEXT("meal-full-restore"));
            if(LastTime-At<3)return true;
            // 只为满仓测试造满槽，冷却窗口内不让餐食被正常进食提前取走。
            if(!SealedRoute() || !Trough->AdjustFoodStock(30) || !OpenRoom())return Finish(false,TEXT("meal-full-open"));
            Pet->AutoFeedCooldown=10;Farmer->AutoFeedCooldown=10;
            At=LastTime;Phase=1;return true;
        }
        if(LastTime-At>9 || Site->DoorState!=2 || Pet->Experience!=35 || Craft->CraftInventory->Count(Food) ||
            Trough->StoredFood+Pet->CarriedFood+Hero->Inventory->Count(Food)!=31)
            return Finish(false,TEXT("meal-full-ledger"));
        if(Phase==1)
        {
            if(!Packed() || Trough->StoredFood!=30 || !Pet->MealStatus().Contains(TEXT("食槽满")))
                return Finish(false,TEXT("meal-full-lost"));
            if(Pet->GetDistanceTo(Trough.Get())>220 || LastP.Y> -200 || Pet->GetVelocity().Size2D()>5)return true;
            Phase=2;StillSince=LastTime;StandStamina=Pet->Stamina;return true;
        }
        if(Phase==2)
        {
            if(!Packed() || Trough->StoredFood!=30 || !FMath::IsNearlyEqual(StandStamina,Pet->Stamina))
                return Finish(false,TEXT("meal-full-repeat"));
            if(LastTime-StillSince<2)return true;
            Face(TroughAim());
            if(Hero->TraceFacility()!=Trough.Get() || !CFInputQA::ShiftPress(Hero,EKeys::O) || Trough->StoredFood!=29 ||
                Hero->Inventory->Count(Food)!=1 || !Packed())return Finish(false,TEXT("meal-full-withdraw"));
            Phase=3;return true;
        }
        if(Pet->HasMealRun())return true;
        if(Trough->StoredFood!=30 || Pet->CarriedFood || Pet->HasPackedMeal() || Hero->Inventory->Count(Food)!=1 ||
            Pet->Activity!=ECreatureActivity::Follow || !Hero->SaveProgress(TEXT("PatioMealFull")))
            return Finish(false,TEXT("meal-full-done"));
        UE_LOG(LogTemp,Display,TEXT("CF_MEAL_FULL PASS before=30 carried=1 opened=29 after=30 bag=1 xp=35"));
        return Finish(true,TEXT("meal-full"));
    }

    bool RestingMeal()const
    {
        return Pet->HasMealRun() && Pet->UsesMealStation(Trough.Get()) && !Pet->HasPackedMeal() &&
            Pet->WorkSite==Craft.Get() && Pet->Activity==ECreatureActivity::Rest && Pet->bResumeWorkAfterRest;
    }
    bool PackMeal()
    {
        if(LastTime-At>38 || (Phase<6 && !FinalMeal()))return Finish(false,TEXT("meal-pack-clock"));
        if(Phase==-1)
        {
            if(LastTime-At<2 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Face(TroughAim());
            if(Hero->TraceFacility()!=Trough.Get() || !CFInputQA::ShiftPress(Hero,EKeys::E) ||
                !FinalMeal() || Pet->HasMealRun() || !OpenRoom())return Finish(false,TEXT("meal-outside"));
            At=LastTime;Phase=0;return true;
        }
        if(!Phase)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            if(!CheckNorthRoute(true) || !Plan(FVector(0,-90,60),1))return Finish(false,TEXT("meal-exit"));
            return true;
        }
        if(Phase>=1 && Phase<=4)
        {
            const int32 R=Move();
            if(R<0){TraceEntrance();return Finish(false,TEXT("meal-walk"));}
            if(!R)return true;
            if(Phase==1)return Plan(FVector(-192,-95,60),2) || Finish(false,TEXT("meal-approach"));
            if(Phase==2)
            {
                if(!ChooseWorker())return Finish(false,TEXT("meal-select"));
                Face(BenchAim());
                if(Hero->TraceFacility()!=Craft.Get() || !CFInputQA::Press(Hero,EKeys::V) ||
                    Hero->GetDeliveryWorkshop()!=Craft.Get() || !Hero->GetDeliverySelectionStatus().Contains(TEXT("余粮1")))
                    return Finish(false,TEXT("meal-order-view"));
                Phase=20;Photo(TEXT("MealSource"),BenchAim());return true;
            }
            if(Phase==3)return Plan(FVector(0,-430,60),4) || Finish(false,TEXT("meal-enter"));
            Face(FVector(0,-200,245));
            if(AHomeModule::TraceDoor(Hero)!=Site.Get() || !CFInputQA::Press(Hero,EKeys::E) || Site->DoorState!=1)
                return Finish(false,TEXT("meal-seal"));
            Phase=5;At=LastTime;Photo(TEXT("MealChoice"),TroughAim());return true;
        }
        if(Phase==20)return Plan(FVector(0,-90,60),3) || Finish(false,TEXT("meal-back"));
        if(Phase==5)
        {
            if(LastTime-At<1 || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))return true;
            Face(TroughAim());
            if(Run==ERun::Rules && !TryOrders())return Finish(false,TEXT("meal-reserve"));
            if(Hero->TraceFacility()!=Trough.Get() || !CFInputQA::ShiftPress(Hero,EKeys::E) || !Pet->HasMealRun() ||
                Pet->HasPackedMeal() || Pet->WorkSite!=Craft.Get() || !Pet->UsesMealStation(Trough.Get()) ||
                Pet->Activity!=ECreatureActivity::Work || Craft->SpareMeals()!=1 || !MealLedger())
                return Finish(false,TEXT("meal-order"));
            if(!Hero->SaveProgress(TEXT("PatioMealOrder")))return Finish(false,TEXT("meal-save-first"));
            if(!CFInputQA::ShiftPress(Hero,EKeys::E) || !Pet->HasMealRun() || Pet->HasPackedMeal() ||
                !Hero->Feedback.Contains(TEXT("原任务保留")))return Finish(false,TEXT("meal-repeat"));
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_ORDER PASS single=1 spare=1 taken=0 repeated=0 stock=0"));
            if(Run==ERun::Rules)
            {
                if(!CFInputQA::Press(Hero,EKeys::T) || !RestingMeal() || !Hero->SaveProgress(TEXT("PatioMealRest")) ||
                    !CFInputQA::Press(Hero,EKeys::F) || Pet->HasMealRun() || Pet->CarriedFood || Craft->SpareMeals()!=1 ||
                    !ReloadMeal(TEXT("PatioMealOrder")) || !OrderRestored())return Finish(false,TEXT("meal-rest"));
                UE_LOG(LogTemp,Display,TEXT("CF_MEAL_REST PASS before=1 cancel=1 restored=1"));
                Craft->CraftRecipeId=TEXT("PlantingSeeds");Craft->bCraftUsesLocalStock=true;
                Phase=33;At=LastTime;return true;
            }
            At=LastTime;Phase=6;return true;
        }
        if(Phase==6)
        {
            if(!Packed())
            {
                if(!Pet->HasMealRun() || Pet->WorkSite!=Craft.Get() || LastTime-At>10)return Finish(false,TEXT("meal-fetch"));
                return true;
            }
            if(Pet->GetDistanceTo(Craft.Get())>220 || Craft->SpareMeals()!=0 || !MealLedger())return Finish(false,TEXT("meal-debit"));
            Phase=7;At=LastTime;StandStamina=Pet->Stamina;
            Photo(TEXT("MealPacked"),TroughAim());return true;
        }
        if(Phase<=8 && (!Packed() || Site->DoorState!=1 || Trough->StoredFood || LastP.Y< -200 || !FMath::IsNearlyEqual(Pet->Stamina,StandStamina)))
            return Finish(false,TEXT("meal-leaked"));
        if(LastTime-At<4)return true;
        if(Phase<=8 && (!SealedRoute() || !Pet->MealStatus().Contains(TEXT("通路受阻"))))return Finish(false,TEXT("meal-no-hint"));
        if(Phase==7)
        {
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_HELD PASS sealed=1 table=0 carried=1 trough=0 seconds=%.2f"),LastTime-At);
            Phase=8;Photo(TEXT("MealHeld"),TroughAim());return true;
        }
        if(Run==ERun::Recall)
        {
            if(Phase==8)
            {
                if(!Hero->IsCommandTarget(Pet.Get()) || Hero->IsCommandTarget(Farmer.Get()) ||
                    !CFInputQA::Press(Hero,EKeys::F) || !Recalled() || !Hero->Feedback.Contains(TEXT("餐食仍在")))
                    return Finish(false,TEXT("meal-recall"));
                At=LastTime;Phase=9;Photo(TEXT("MealRecalled"),TroughAim());return true;
            }
            if(!Recalled() || !MealLedger())return Finish(false,TEXT("meal-recalled-loss"));
            if(LastTime-At<4)return true;
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_RECALL PASS held=1 target=0 farmer=1"));
            Face(FVector(0,-200,100));
            return SaveMeal(TEXT("PatioMealOff"),TEXT("meal-off"));
        }
        Face(FVector(0,-200,100));
        if(Run==ERun::Pre)return SaveMeal(TEXT("PatioMealFetch"),TEXT("meal-fetch"));
        if(Run==ERun::Rest)return SaveMeal(TEXT("PatioMealWake"),TEXT("meal-wake"));
        return SaveMeal(TEXT("PatioMealHeld"),TEXT("meal-held"));
    }
    bool ServeMeal()
    {
        if(LastTime-At>35)return Finish(false,TEXT("meal-serve-clock"));
        if(Phase==-1)
        {
            if(!Packed() || Site->DoorState!=1 || !FMath::IsNearlyEqual(Pet->Stamina,StandStamina))return Finish(false,TEXT("meal-cold"));
            if(LastTime-At<3)return true;
            if(!SealedRoute() || !Pet->MealStatus().Contains(TEXT("通路受阻")) || !OpenRoom())
                return Finish(false,TEXT("meal-unlock"));
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_OPEN PASS restored=1 held=1 north=2 west=1"));
            Phase=1;At=LastTime;NorthWorker=LastP;Photo(TEXT("MealOpen"),FVector(0,-200,85));return true;
        }
        if(Site->DoorState!=2)return Finish(false,TEXT("meal-door-drift"));
        if(!Crossed && NorthWorker.Y>=-200 && LastP.Y< -200)
        {
            const double X=NorthWorker.X+(LastP.X-NorthWorker.X)*(-200-NorthWorker.Y)/(LastP.Y-NorthWorker.Y);
            if(FMath::Abs(X)>110-Pet->GetCapsuleComponent()->GetScaledCapsuleRadius())
                return Finish(false,TEXT("meal-bypass"));
            Crossed=true;
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_CROSS PASS y=-200 x=%.1f walked=%.1f"),X,PetTravel);
        }
        NorthWorker=LastP;
        if(Pet->HasMealRun())
        {
            if(!Packed() || Trough->StoredFood || Phase>1)return Finish(false,TEXT("meal-dropped"));
            return true;
        }
        if(Pet->HasPackedMeal() || Pet->WorkSite || Pet->Activity!=ECreatureActivity::Follow)
            return Finish(false,TEXT("meal-post"));
        if(Phase==1)
        {
            if(!Crossed || PetTravel<260 || Pet->Stamina>=StandStamina || Pet->GetDistanceTo(Trough.Get())>220 ||
                Trough->StoredFood!=1 || !CheckNorthRoute(true))return Finish(false,TEXT("meal-sight"));
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_DROP PASS table=0 held=0 stock=1 xp=35 walked=%.1f dist=%.1f"),
                PetTravel,Pet->GetDistanceTo(Trough.Get()));
            FarmerFirst=Farmer->Nutrition<Pet->Nutrition && Farmer->Nutrition<=40;
            if(FarmerFirst && Pet->Nutrition<=40 && Pet->AutoFeedCooldown<9.5f)return Finish(false,TEXT("meal-priority"));
            At=LastTime;Phase=2;Photo(TEXT("MealServed"),TroughAim());return true;
        }
        if(!FedWorker && !FedFarmer)return true;
        if(Phase==2)
        {
            if(FarmerFirst && !FedFarmer)return Finish(false,TEXT("meal-wrong-diner"));
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_SHARE PASS farmerFirst=%d farmerAte=%d"),FarmerFirst,FedFarmer);
            Phase=3;At=LastTime;
            Photo(TEXT("MealEaten"),FedFarmer?LastFarmer:LastP);
            return true;
        }
        if(LastTime-At<4 || Farmer->FeedingSite.IsValid() || Farmer->GetDistanceTo(Farm.Get())>220)return true;
        UE_LOG(LogTemp,Display,TEXT("CF_MEAL_DONE PASS eaten=1 farmer=1 north=2 west=1 food=0 xp=35"));
        return SaveMeal(TEXT("PatioMealDone"),TEXT("meal-done"));
    }

    bool ReturnMeal()
    {
        if(LastTime-At>30 || Trough->StoredFood || Craft->SpareMeals())return Finish(false,TEXT("meal-return-clock"));
        if(Phase==-1)
        {
            if(!Recalled())return Finish(false,TEXT("meal-return-cold"));
            if(LastTime-At<3)return true;
            if(!SealedRoute() || Hero->WithdrawCompanionCargo(Pet.Get()) || !Recalled() || !OpenRoom())
                return Finish(false,TEXT("meal-return-door"));
            At=LastTime;Phase=1;return true;
        }
        if(Phase==1)
        {
            if(!Recalled() || Hero->Inventory->Count(Food))return Finish(false,TEXT("meal-return-missing"));
            Face(LastP);
            if(LastP.Y> -205 || Hero->TraceCreature()!=Pet.Get())return true;
            Phase=2;Photo(TEXT("MealReturn"),LastP);return true;
        }
        if(Phase==2)
        {
            Face(LastP);
            if(Hero->TraceCreature()!=Pet.Get() || !CFInputQA::Press(Hero,EKeys::Z) || Pet->CarriedFood ||
                Pet->HasPackedMeal() || Pet->HasMealRun() || Hero->Inventory->Count(Food)!=1 || !MealLedger())
                return Finish(false,TEXT("meal-recover"));
            Phase=3;Photo(TEXT("MealBack"),LastP);return true;
        }
        Face(LastP);
        if(Hero->TraceCreature()!=Pet.Get() || !CFInputQA::Press(Hero,EKeys::Z) || Hero->Inventory->Count(Food)!=1 ||
            Pet->HasPackedMeal() || Pet->HasMealRun() || !MealLedger())return Finish(false,TEXT("meal-twice"));
        UE_LOG(LogTemp,Display,TEXT("CF_MEAL_RETURN PASS cold=1 wall=0 stock=0 twice=0 bag=1"));
        return SaveMeal(TEXT("PatioMealBack"),TEXT("meal-back"));
    }

    bool TickMeal()
    {
        if(!CheckMovement())return false;
        if(Run==ERun::Full)return FullTrough();
        if(Run==ERun::Rules && Phase==33)return LateOrder();
        if(!MealLedger())return Finish(false,TEXT("meal-ledger"));
        if(Run==ERun::Rules && Phase==7)return Boundaries();
        if(Run==ERun::Rest && Phase==-1)
        {
            if(LastTime-At>8)return Finish(false,TEXT("meal-rest-stuck"));
            if(RestingMeal())return true;
            if(!OrderRestored() && !Packed())return Finish(false,TEXT("meal-rest-lost"));
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_RESUME PASS target=1 started=1"));
            Phase=6;
        }
        if(LastTime>=NextLog)
        {
            NextLog=LastTime+2;
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_TRACE phase=%d hero=%s worker=%s farmer=%s held=%d stock=%d fed=%d stamina=%.3f hunger=%.3f/%.3f status=%s"),
                Phase,*LastH.ToString(),*LastP.ToString(),*LastFarmer.ToString(),Pet->CarriedFood,Trough->StoredFood,FedWorker || FedFarmer,
                Pet->Stamina,Pet->Nutrition,Farmer->Nutrition,*Pet->MealStatus());
        }
        if(Run==ERun::Serve)return ServeMeal();
        if(FPlatformTime::Seconds()<ShotUntil)return true;
        if(Run==ERun::After)
        {
            if(Pet->HasMealRun() || Pet->HasPackedMeal() || Pet->WorkSite || Pet->Activity!=ECreatureActivity::Follow ||
                Site->DoorState!=2 || Trough->StoredFood)return Finish(false,TEXT("meal-returned"));
            if(LastTime-At<6)return true;
            if(!CheckNorthRoute(true))return Finish(false,TEXT("meal-after-path"));
            UE_LOG(LogTemp,Display,TEXT("CF_MEAL_AFTER PASS cold=1 resumed=0 eaten=1 farmer=1"));
            return SaveMeal(TEXT("PatioMealAfter"),TEXT("meal-after"));
        }
        if(Run==ERun::Return)return ReturnMeal();
        return PackMeal();
    }
};
