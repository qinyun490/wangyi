import json

path = 'D:/UEwork/wangyi/index.json'
with open(path, 'r', encoding='utf-8') as f:
    data = json.load(f)

existing_paths = set(d['path'] for d in data['debtFiles'])

new_files = [
    'project/Source/wangyi/Public/Systems/MJGameInstance.h',
    'project/Source/wangyi/Public/Systems/MJSaveGame.h',
    'project/Source/wangyi/Public/Systems/MJSaveSystem.h',
    'project/Source/wangyi/Public/Systems/MJFogSystem.h',
    'project/Source/wangyi/Public/Systems/MJTideSystem.h',
    'project/Source/wangyi/Public/Systems/MJExtractionSystem.h',
    'project/Source/wangyi/Public/Systems/MJEventSystem.h',
    'project/Source/wangyi/Public/Components/MJAttributeComponent.h',
    'project/Source/wangyi/Public/Components/MJHealthComponent.h',
    'project/Source/wangyi/Public/Components/MJCombatComponent.h',
    'project/Source/wangyi/Public/Components/MJInteractionComponent.h',
    'project/Source/wangyi/Public/Interaction/IInteractableInterface.h',
    'project/Source/wangyi/Public/Data/UChestData.h',
    'project/Source/wangyi/Public/Data/UEnemyData.h',
    'project/Source/wangyi/Public/Data/UBoonData.h',
    'project/Source/wangyi/Public/Data/URelicData.h',
    'project/Source/wangyi/Public/Data/DefaultDataTableBuilder.h',
    'project/Source/wangyi/Public/MyCharacter.h',
    'project/Source/wangyi/Public/Characters/CombatCharacter.h',
    'project/Source/wangyi/Public/Characters/CombatPlayerCharacter.h',
    'project/Source/wangyi/Public/Characters/MatchSpectatorPawn.h',
    'project/Source/wangyi/Public/Characters/RuinsMapCharacter.h',
    'project/Source/wangyi/Public/Game/LoadGameModeBase.h',
    'project/Source/wangyi/Public/Game/LobbyGameState.h',
    'project/Source/wangyi/Public/Game/MatchGameMode.h',
    'project/Source/wangyi/Public/Game/RuinsMapGameMode.h',
    'project/Source/wangyi/Public/Game/SurvivalGameMode.h',
    'project/Source/wangyi/Public/Game/SurvivalGameState.h',
    'project/Source/wangyi/Public/Game/TeamMatchGameMode.h',
    'project/Source/wangyi/Public/Game/TeamMatchGameState.h',
    'project/Source/wangyi/Public/Gameplay/ExtractionActors.h',
    'project/Source/wangyi/Public/Gameplay/RuinsMapDoor.h',
    'project/Source/wangyi/Public/Gameplay/Target.h',
    'project/Source/wangyi/Public/Items/ItemPickup.h',
    'project/Source/wangyi/Public/Inventory/InventoryComponent.h',
    'project/Source/wangyi/Public/Inventory/ItemTypes.h',
    'project/Source/wangyi/Public/Weapons/Weapon_Base.h',
    'project/Source/wangyi/Public/Weapons/Weapon_DataAsset.h',
    'project/Source/wangyi/Public/Weapons/Weapon_Melee.h',
    'project/Source/wangyi/Public/Weapons/Weapon_Projectile.h',
    'project/Source/wangyi/Public/Weapons/Weapon_Shooting.h',
    'project/Source/wangyi/Public/Weapons/Weapon_Shotgun.h',
    'project/Source/wangyi/Public/Weapons/Weapon_Throwable.h',
    'project/Source/wangyi/Public/AI/AIDataAsset.h',
    'project/Source/wangyi/Public/AI/BTDecorator_HasEnemy.h',
    'project/Source/wangyi/Public/AI/BTDecorator_HasLastLocation.h',
    'project/Source/wangyi/Public/AI/BTTaskNode_Fire.h',
    'project/Source/wangyi/Public/AI/BTTaskNode_Look.h',
    'project/Source/wangyi/Public/AI/BTTaskNode_Move.h',
    'project/Source/wangyi/Public/AI/BTTaskNode_MoveToLast.h',
    'project/Source/wangyi/Public/AI/BTTaskNode_Patrol.h',
    'project/Source/wangyi/Public/AI/EnemyAIController.h',
    'project/Source/wangyi/Public/AI/EnemyCharacter.h',
    'project/Source/wangyi/Public/UI/EnemyHealthWidget.h',
    'project/Source/wangyi/Public/UI/InventoryItemWidget.h',
    'project/Source/wangyi/Public/UI/InventoryPanelWidget.h',
    'project/Source/wangyi/Public/UI/ItemDragDropOperation.h',
    'project/Source/wangyi/Public/UI/PlayerHUDWidget.h',
    'project/Source/wangyi/Public/UI/RoomMenuWidget.h',
    'project/Source/wangyi/Public/UI/RoomPageWidget.h',
    'project/Source/wangyi/Public/UI/RoomSlotWidget.h',
    'project/Source/wangyi/Public/UI/RuinsMapHUD.h',
]

added = 0
for p in new_files:
    if p not in existing_paths:
        data['debtFiles'].append({
            'path': p,
            'rule': '§5.1 文件头契约块',
            'reason': '文件头无契约注释',
            'priority': '中'
        })
        added += 1

with open(path, 'w', encoding='utf-8') as f:
    json.dump(data, f, ensure_ascii=False, indent=2)

print('添加了', added, '个条目到 debtFiles')
print('debtFiles总数:', len(data['debtFiles']))