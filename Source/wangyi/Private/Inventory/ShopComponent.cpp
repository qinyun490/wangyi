#include "Inventory/ShopComponent.h"

#include "GameFramework/Actor.h"
#include "Inventory/RunLootComponent.h"

UShopComponent::UShopComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UShopComponent::BeginPlay()
{
	Super::BeginPlay();
	// 重开时金币组件广播 RunLootReset，强化同步清空，调用方无需单独记得。
	if (const AActor* Owner = GetOwner())
	{
		if (URunLootComponent* RunLoot = Owner->FindComponentByClass<URunLootComponent>())
		{
			RunLoot->RunLootReset.AddUniqueDynamic(this, &UShopComponent::HandleRunLootReset);
		}
	}
}

void UShopComponent::HandleRunLootReset()
{
	ResetForNewRun();
}

const FShopOffer* UShopComponent::FindOffer(FName OfferID) const
{
	return Offers.FindByPredicate(
		[OfferID](const FShopOffer& Offer) { return Offer.OfferID == OfferID; });
}

EShopPurchaseResult UShopComponent::TryPurchase(FName OfferID, URunLootComponent* RunLoot)
{
	EShopPurchaseResult Result = EShopPurchaseResult::Success;
	const FShopOffer* Offer = FindOffer(OfferID);
	if (!Offer || !RunLoot)
	{
		Result = EShopPurchaseResult::UnknownOffer;
	}
	else if (RunLoot->IsFinalized())
	{
		Result = EShopPurchaseResult::RunFinished;
	}
	else if (GetLevel(OfferID) >= Offer->MaxLevel)
	{
		Result = EShopPurchaseResult::MaxedOut;
	}
	else if (!RunLoot->TrySpendGold(Offer->Price))
	{
		Result = EShopPurchaseResult::NotEnoughGold;
	}

	if (Result != EShopPurchaseResult::Success)
	{
		OnPurchaseRejected.Broadcast(OfferID, Result);
		return Result;
	}

	// TrySpendGold 已扣款，这里记录等级并通知，同一次调用只发生一次。
	const int32 NewLevel = ++Levels.FindOrAdd(OfferID);
	OnUpgradePurchased.Broadcast(Offer->Kind, Offer->AmountPerLevel, NewLevel);
	return Result;
}

int32 UShopComponent::GetLevel(FName OfferID) const
{
	const int32* Level = Levels.Find(OfferID);
	return Level ? *Level : 0;
}

int32 UShopComponent::GetBonus(EShopUpgradeKind Kind) const
{
	int32 Total = 0;
	for (const FShopOffer& Offer : Offers)
	{
		if (Offer.Kind == Kind)
		{
			Total += Offer.AmountPerLevel * GetLevel(Offer.OfferID);
		}
	}
	return Total;
}

int32 UShopComponent::GetMoveSpeedBonusPercent() const
{
	return GetBonus(EShopUpgradeKind::MoveSpeed);
}

int32 UShopComponent::GetMaxHealthBonus() const
{
	return GetBonus(EShopUpgradeKind::MaxHealth);
}

void UShopComponent::ResetForNewRun()
{
	Levels.Reset();
}
