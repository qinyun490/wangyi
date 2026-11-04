import re
import os

path = "D:\\UEwork\\wangyi\\project\\Source\\wangyi\\Private\\Gameplay\\ExtractionActors.cpp"
with open(path, 'r', encoding='utf-8') as f:
    content = f.read()

# Replace AExtractionChest::CanInteract
old = '''	if (!Player || Player->Health<=0.f) return false;
	return GetDistanceTo(Player) <= 200.f;}
'''
new = '''	if (!Player || Player->Health<=0.f) return false;
	if (ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
	{
		if (UMJGameConfigData* Config=Mode->GetConfigData())
		{
			return GetDistanceTo(Player) <= Config->InteractionDistance;
		}
	}
	return GetDistanceTo(Player) <= 200.f;
'''
content = content.replace(old, new, 1)

# Replace AExtractionGold::CanInteract
old2 = '''	bool AExtractionGold::CanInteract(AActor* Interactor) const
{
	if (!Interactor) return false;
	if (bCollected) return false;
	ACombatCharacter* Player=Cast<ACombatCharacter>(Interactor);
	if (!Player || Player->Health<=0.f) return false;
	return GetDistanceTo(Player) <= 200.f;
}'''
new2 = '''	bool AExtractionGold::CanInteract(AActor* Interactor) const
{
	if (!Interactor) return false;
	if (bCollected) return false;
	ACombatCharacter* Player=Cast<ACombatCharacter>(Interactor);
	if (!Player || Player->Health<=0.f) return false;
	if (ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
	{
		if (UMJGameConfigData* Config=Mode->GetConfigData())
		{
			return GetDistanceTo(Player) <= Config->InteractionDistance;
		}
	}
	return GetDistanceTo(Player) <= 200.f;
}'''
content = content.replace(old2, new2, 1)

# Replace AExtractionGold::Collect distance check
old3 = '''	if (!HasAuthority() || bCollected || !Mode || Player!=Mode->GetRunPlayer() || !IsValid(Player) || GetDistanceTo(Player)>200.f || !Mode->AddGold(Amount)) return false;'''
new3 = '''	if (!HasAuthority() || bCollected || !Mode || Player!=Mode->GetRunPlayer() || !IsValid(Player) || GetDistanceTo(Player)>200.f || !Mode->AddGold(Amount)) return false;'''
# This one doesn't need change as it's using local variable, not config

with open(path, 'w', encoding='utf-8') as f:
    f.write(content)

print("ExtractionActors.cpp updated")

# Now update EnemyCharacter.cpp - AI perception parameters
path2 = "D:\\UEwork\\wangyi\\project\\Source\\wangyi\\Private\\AI\\EnemyCharacter.cpp"
with open(path2, 'r', encoding='utf-8') as f:
    content2 = f.read()

# Add include for MJGameConfigData
old_inc = '#include "BrainComponent.h"'
new_inc = '''#include "BrainComponent.h"
#include "Systems/MJGameConfigData.h"'''
content2 = content2.replace(old_inc, new_inc, 1)

# Replace SightConfig setup
old_sight = '''	SightConfig->SightRadius = 800.0f;                    // 视距:能看多远
	SightConfig->LoseSightRadius = 1500.0f;                // 丢失视距:多远才"跟丢"
	SightConfig->PeripheralVisionAngleDegrees = 45.0f;     // 视野角:扇形总角度'''
new_sight = '''	if (ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
	{
		if (UMJGameConfigData* Cfg=Mode->GetConfigData())
		{
			SightConfig->SightRadius = Cfg->SightRadius;
			SightConfig->LoseSightRadius = Cfg->LoseSightRadius;
			SightConfig->PeripheralVisionAngleDegrees = Cfg->PeripheralVisionAngleDegrees;
		}
		else
		{
			SightConfig->SightRadius = 800.0f;
			SightConfig->LoseSightRadius = 1500.0f;
			SightConfig->PeripheralVisionAngleDegrees = 45.0f;
		}'''
content2 = content2.replace(old_sight, new_sight, 1)

with open(path2, 'w', encoding='utf-8') as f:
    f.write(content2)

print("EnemyCharacter.cpp updated")
print("P3 migration complete")