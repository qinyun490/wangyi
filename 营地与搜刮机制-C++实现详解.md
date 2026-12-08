# 《秘境迷踪》营地与搜刮机制 · C++ 分功能详解

> 2026-12-08 更新：营地联机通信已从 HTTP 改为 UE RPC，场景交互改为 `IInteractable` + `UInteractionComponent`。本文中涉及 `Cast<ACampStation>` / `switch` 设施类型、HTTP 请求和旧文件路径（`Private/Quests`）的段落描述的是重构前实现；最新结构、协议和调用链见 [Docs/营地RPC与交互重构.md](Docs/营地RPC与交互重构.md)。

每章沿一次玩家操作展开：先读流程图和算例，再顺着本章的函数看变量、分支与完整实现，最后用一个游戏内操作核对结果。函数说明里的行号从该函数首行算起，源码链接指向项目文件的实际行号。

| 功能 | 这一章可以跟踪什么 |
|---|---|
| [1. 营地交互与设施入口](#feature-1) | 站在房间中央按 E，再对准可触及的委托板按 E；观察 FocusedStation 的返回值和当前面板。 |
| [2. 委托板、任务进度与交付](#feature-2) | 接取任务后尝试再接一单；完成目标回营交付，观察 Active 清空、Completed 增加、前置依赖该任务的条目解锁。 |
| [3. 合成台与配方制作](#feature-3) | 用五个残片预览一把短剑。 |
| [4. 商店购买与出售](#feature-4) | 选中一摞 6 个残片卖出 2 个。 |
| [5. 营地设施升级](#feature-5) | 材料足够时升级仓库，核对扣料、扣币和行数同时生效；缺一份材料时检查三者是否均保持原值。 |
| [6. 格子背包、装备与拖拽](#feature-6) | 抓住 1×3 短剑底格，拖到只有 3×1 空间的位置。 |
| [7. 仓库滚动与一键入库](#feature-9) | 用只能接收一部分物品的仓库执行一键入库，检查成功项进入仓库、其余留在包内；滚动后对照同一 UID 的实际格坐标。 |
| [8. 固定容器搜索与开箱](#feature-7) | 先在箱旁按 Tab，再关闭并主动搜索。 |
| [9. 地面拾取与怪物掉落](#feature-10) | 让怪物材料落地，打开附近栏并拖向容量不足的同类摞；检查目标增加的数量与地面减少的数量一致。 |
| [10. 撤离区域与毒雾判定](#feature-11) | 分别在撤离盒内外查看 ContainsPlayer 的结果。 |
| [11. 出战、撤离结算与存档](#feature-8) | 带一件搜来的物品撤离，再次进入营地查看随身包；另开一局死亡，核对背包、保险箱和调查进度分别保留了什么。 |

<a id="feature-1"></a>

## 1. 营地交互与设施入口

### 设计思路与实现选择

玩家站在商店和仓库之间时，按 E 应当使用准星指向的那一个。这个需求分成两个问题：角色负责判定“看中了谁”，营地模式负责决定“打开什么”。这样调整站点的摆放位置，就会自然改变玩家能从哪里与它交互。

~~~text
玩家视点 ──射线──► 命中的 Actor ──StationType──► 面板或出发门
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | ACampStation 是场景中的实体；ECampStationType 是它的用途标签。FHitResult 保存本次射线命中，Board 保存当前营地面板的引用。 |
| 算法如何运行 | 从视点沿朝向追踪 210 个 UE 单位，取第一个可见性命中。有效站点按枚举分派；已有面板时跳过寻找。HUD 和按键复用 FocusedStation，使显示的提示和可执行动作采用同一条规则。 |

同一扇门换位置，无须改按键逻辑；如果模型没有参与该通道的碰撞检测，玩家即使看见它也可能选不中。 [对应源码](Source/wangyi/Private/Quests/CampResident.cpp)

~~~mermaid
flowchart TD
 E([营地按 E]) -.输入事件.-> I["ACampResident::Interact<br/>请求使用眼前的设施"]
 I --> F["FocusedStation<br/>从玩家视点检测可交互站点"]
 I -->|取得有效站点后按类型分派| S{设施类型}
 S -->|委托板| B["ShowBoard<br/>打开任务列表和详情"]
 S -->|合成台或商店| C["OpenCommerce<br/>以制作或购买模式打开交易界面"]
 S -->|仓库| W["OpenStorage<br/>建立营地格子整理界面"]
 S -->|出发门| D["OpenLevel<br/>切换到遗迹总地图"]
 F -.已有面板或未找到站点.-> N([结束本次交互])
~~~

| 问题 | 代码入口（可点击） | 这个对象真正负责的事 |
|---|---|---|
| 这是什么物品？这是哪一摞？ | [ItemTypes.h](Source/wangyi/Public/Inventory/ItemTypes.h) | 定义与实例分开。ItemID 找物品定义；UID 找某个容器里的具体实例。两摞同种残片有相同 ItemID、不同 UID。 |
| 某格能放吗？ | [InventoryComponent.cpp](Source/wangyi/Private/Inventory/InventoryComponent.cpp)、[GridTransfer.cpp](Source/wangyi/Private/Inventory/GridTransfer.cpp) | 组件管理网格、装备槽、堆叠和移动；不决定玩家是否有资格打开某个箱子。 |
| 换地图后谁记得任务和仓库？ | [RuinsQuests.h](Source/wangyi/Public/Quests/RuinsQuests.h)、[QuestStorage.cpp](Source/wangyi/Private/Quests/QuestStorage.cpp) | 游戏实例子系统 URuinsQuests 管跨地图状态；存档 URuinsQuestSave 管下次启动仍要保留的数据。 |
| 谁决定配方、价格和成交？ | [CampCommerce.h](Source/wangyi/Public/Quests/CampCommerce.h)、[CampCommerce.cpp](Source/wangyi/Private/Quests/CampCommerce.cpp) | 设置类提供目录，子系统先模拟后确认；界面不直接改钱包。 |
| 鼠标拖的是图还是物品？ | [RuinsStorageView.cpp](Source/wangyi/Private/UI/RuinsStorageView.cpp) | 拖动期间更新图形、方向、抓取点和有效性，松手才请求移动真实物品。 |
| 箱子第二次打开为什么没重刷？ | [ExtractionActors.cpp](Source/wangyi/Private/Gameplay/ExtractionActors.cpp)、[RaidLoot.cpp](Source/wangyi/Private/Gameplay/RaidLoot.cpp) | 箱子负责搜索权限，掉落池决定抽什么，本局记录按点位 ID 保存剩余内容。 |

跟踪营地操作时要区分三层状态：**控件当前显示的预览**、**内存中容器的真实内容**、**已经写入磁盘的档案**。把物品拖到高亮格、看到报价、调查地点亮起，都不一定意味着结果已经存档。

### 本功能的函数实现

#### ACampResident::ACampResident
创建营地角色与视角。[定位到实现](Source/wangyi/Private/Quests/CampResident.cpp#L11)

~~~text
角色实例 → 胶囊半径 32 / 半高 84
相机挂在胶囊上方 65 → 视野 85°
行走速度 275，最大步高 45。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
ACampResident::ACampResident()
{
    GetCapsuleComponent()->InitCapsuleSize(32,84);
    auto* Eye=CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Eye->SetupAttachment(GetCapsuleComponent());Eye->SetRelativeLocation(FVector(0,0,65));
    Eye->bUsePawnControlRotation=true;Eye->FieldOfView=85;
    GetCharacterMovement()->MaxWalkSpeed=275;
    GetCharacterMovement()->MaxStepHeight=45;
}
```

</details>

#### ACampResident::SetupPlayerInputComponent
把鼠标视角轴和 E 键绑定到角色回调。[定位到实现](Source/wangyi/Private/Quests/CampResident.cpp#L20)

~~~text
MouseX → 转身
MouseY → 抬低视角
E 按下 → Interact。绑定在初始化执行，真正的交互要等按键事件。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
void ACampResident::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxisKey(EKeys::MouseX).AxisDelegate.GetDelegateForManualSet().BindLambda([this](float V){AddControllerYawInput(V);});
    Input->BindAxisKey(EKeys::MouseY).AxisDelegate.GetDelegateForManualSet().BindLambda([this](float V){AddControllerPitchInput(V);});
    Input->BindKey(EKeys::E,IE_Pressed,this,&ACampResident::Interact);
}
```

</details>

#### ACampResident::Tick
面板关闭时才读取按键并推动角色。[定位到实现](Source/wangyi/Private/Quests/CampResident.cpp#L27)

~~~text
W=1、S=0 → 前向输入 +1
W=S=1 → 两者抵消为 0。已有面板 → 跳过这一组移动输入。
~~~

- 第 6 行 · `HasCampPanel` · 检查面板引用是否有效，决定角色还能否移动和交互。

<details><summary>展开 C++ 实现</summary>

```cpp
void ACampResident::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* PC = Cast<APlayerController>(Controller);
    auto* Hub = GetWorld()->GetAuthGameMode<AQuestHubMode>();
    if (PC && Hub && !Hub->HasCampPanel())
    {
        AddMovementInput(GetActorForwardVector(), int(PC->IsInputKeyDown(EKeys::W)) - int(PC->IsInputKeyDown(EKeys::S)));
        AddMovementInput(GetActorRightVector(), int(PC->IsInputKeyDown(EKeys::D)) - int(PC->IsInputKeyDown(EKeys::A)));
    }
}
```

</details>

#### ACampResident::FocusedStation
从眼睛方向做射线检测，返回可用站点。[定位到实现](Source/wangyi/Private/Quests/CampResident.cpp#L38)

眼睛位置 ──朝准星方向 210──► 首个可见性命中 → 尝试取设施；无控制器、已有面板等 → 返回空。

~~~text
眼睛 E ●─────────────► × 墙 ┊ 委托板     首个命中是墙
       └──── 朝准星最多 210 ────┘
眼睛 E ●─────────────► ▣ 委托板          取命中的站点

同一次追踪只取首个碰撞。先看 Hit 指向谁，再查站点判定。
~~~

- 第 4 行 · `HasCampPanel` · 检查面板引用是否有效，决定角色还能否移动和交互。

<details><summary>展开 C++ 实现</summary>

```cpp
ACampStation* ACampResident::FocusedStation() const
{
    auto* Hub = GetWorld()->GetAuthGameMode<AQuestHubMode>();
    if (!Controller || !Hub || Hub->HasCampPanel()) return nullptr;
    FVector Eye;
    FRotator Aim;
    Controller->GetPlayerViewPoint(Eye, Aim);
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CampInteract), true, this);
    GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Aim.Vector() * 210.f, ECC_Visibility, Query);
    return Cast<ACampStation>(Hit.GetActor());
}
```

</details>

#### ACampResident::Interact
取焦点站点，按类型分派到面板或出发门。[定位到实现](Source/wangyi/Private/Quests/CampResident.cpp#L51)

~~~text
E → 焦点对象？∅ → 结束
站点 → 读 StationType → 委托 / 合成 / 商店 / 仓库 / 出发门各走一个入口。
~~~

- 第 3 行 · `FocusedStation` · 从眼睛方向做射线检测，返回可用站点。
- 第 10 行 · `ShowBoard` · 创建委托板并交给视口显示。
- 第 11 行 · `OpenCommerce` · 根据 Action 选合成台或商店界面类，取得子系统并打开面板。
- 第 13 行 · `OpenStorage` · 把营地包和关闭回调交给仓库界面。

<details><summary>展开 C++ 实现</summary>

```cpp
void ACampResident::Interact()
{
    ACampStation* Station = FocusedStation();
    if (!Station) return;
    auto* Hub = GetWorld()->GetAuthGameMode<AQuestHubMode>();
    GetCharacterMovement()->StopMovementImmediately();
    switch (Station->StationType)
    {
    case ECampStationType::Departure: UGameplayStatics::OpenLevel(this,TEXT("/Game/地图/遗迹/L_遗迹总图")); break;
    case ECampStationType::Board: Hub->ShowBoard(); break;
    case ECampStationType::Craft: Hub->OpenCommerce(ECampAction::Craft); break;
    case ECampStationType::Shop: Hub->OpenCommerce(ECampAction::Buy); break;
    case ECampStationType::Storage: Hub->OpenStorage(); break;
    }
}
```

</details>

#### ACampHouseHUD::DrawHUD
从焦点站点取得名称，绘制交互提示。[定位到实现](Source/wangyi/Private/Quests/CampResident.cpp#L67)

~~~text
每帧 HUD → 查询焦点设施 → 有对象才显示 E 提示
出发门显示出发文字，其他站点使用 DisplayName。
~~~

- 第 6 行 · `FocusedStation` · 从眼睛方向做射线检测，返回可用站点。
- 第 7 行 · `DisplayName` · 按站点枚举返回显示名称，未命中其它分支时显示委托板。

<details><summary>展开 C++ 实现</summary>

```cpp
void ACampHouseHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* Resident = Cast<ACampResident>(GetOwningPawn());
    if (!Canvas || !Resident) return;
    if (auto* Station = Resident->FocusedStation())
        DrawText(Station->StationType == ECampStationType::Departure ? FString(TEXT("E  出发前往遗迹")) : FString::Printf(TEXT("E  打开%s"), *Station->DisplayName()), FLinearColor(.98,.93,.79), 28, Canvas->SizeY-64, nullptr, 1.25f);
}
```

</details>

#### ACampStation::DisplayName
按站点枚举返回显示名称，未命中其它分支时显示委托板。[定位到实现](Source/wangyi/Private/Quests/CampStation.cpp#L3)

~~~text
枚举值 → 显示文字：Craft → 合成台
Shop → 商店
Storage → 仓库
Departure → 遗迹入口。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
FString ACampStation::DisplayName() const
{
    switch (StationType)
    {
    case ECampStationType::Craft: return TEXT("合成台");
    case ECampStationType::Shop: return TEXT("商店");
    case ECampStationType::Storage: return TEXT("仓库");
    case ECampStationType::Departure: return TEXT("遗迹入口");
    default: return TEXT("委托板");
    }
}
```

</details>

#### AQuestHubMode::AQuestHubMode
设置营地默认角色和 HUD。[定位到实现](Source/wangyi/Private/Quests/QuestHub.cpp#L12)

~~~text
创建 GameMode → 指定营地 Pawn 类与 HUD 类 → 玩家进入时由这套角色和提示负责营地交互。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
AQuestHubMode::AQuestHubMode(){DefaultPawnClass=ACampResident::StaticClass();HUDClass=ACampHouseHUD::StaticClass();bStartPlayersAsSpectators=false;}
```

</details>

#### AQuestHubMode::BeginPlay
进入关卡后恢复屋内操作。[定位到实现](Source/wangyi/Private/Quests/QuestHub.cpp#L13)

~~~text
世界开始 → 父类初始化 → ReturnToHouse → 进入可操控房间的状态。
~~~

- 第 1 行 · `ReturnToHouse` · 移除当前面板并还原角色操作。

<details><summary>展开 C++ 实现</summary>

```cpp
void AQuestHubMode::BeginPlay(){Super::BeginPlay();ReturnToHouse();}
```

</details>

#### AQuestHubMode::EndPlay
离开关卡时清理界面引用。[定位到实现](Source/wangyi/Private/Quests/QuestHub.cpp#L14)

~~~text
离开营地 → 清理视口中的面板及 Board 引用 → 交回父类结束流程。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
void AQuestHubMode::EndPlay(const EEndPlayReason::Type Reason)
{
 if(Board && GetWorld()->GetGameViewport()) GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Board.ToSharedRef());
 Board.Reset();Super::EndPlay(Reason);
}
```

</details>

#### AQuestHubMode::ReturnToHouse
移除当前面板并还原角色操作。[定位到实现](Source/wangyi/Private/Quests/QuestHub.cpp#L50)

~~~text
面板交互中 → 清理视口控件与面板引用 → 游戏输入恢复 → 下一帧可以再次寻找站点。
~~~

- 第 5 行 · `SetInputMode` · 切换后续输入由界面还是游戏接收。

<details><summary>展开 C++ 实现</summary>

```cpp
void AQuestHubMode::ReturnToHouse()
{
    if(Board && GetWorld()->GetGameViewport())GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Board.ToSharedRef());
    Board.Reset();
    if(auto* PC=GetWorld()->GetFirstPlayerController()){PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;}
}
```

</details>

#### URuinsQuests::Hub
用当前世界的 GameMode 判断是否在营地。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L87)

~~~text
世界有效？否 → false
是 → 当前权威 GameMode 能作为 AQuestHubMode 取得？→ 返回判断结果。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::Hub() const {return GetWorld() && GetWorld()->GetAuthGameMode<AQuestHubMode>();}
```

</details>

#### HasCampPanel
检查面板引用是否有效，决定角色还能否移动和交互。[定位到实现](Source/wangyi/Public/Quests/RuinsQuests.h#L132)

~~~text
Board 引用有效 → true → 移动与站点交互受限
面板引用清除 → false。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool HasCampPanel()const{return Board.IsValid();}
```

</details>

### 实机核对

站在房间中央按 E，再对准可触及的委托板按 E；观察 FocusedStation 的返回值和当前面板。

<a id="feature-2"></a>

## 2. 委托板、任务进度与交付

### 设计思路与实现选择

主线和支线会互相解锁，但每个玩家可以有不同的完成顺序。任务资产保存“有哪些依赖”，玩家档案只保存“已经完成哪些、当前接了哪一个”。新增支线时，只需在新任务上填写前置组。

~~~text
任务 B.Requires = [ 全部(A), 任一(C,D) ]     玩家 Completed = {A,D} → B 可接
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | TArray<FRuinsQuest> 保存定义；每条的 TArray<FQuestRequirement> 保存前置组。Completed 是 TSet<FName>，适合按 ID 查询成员并避免重复。单值 Active 表达只能接一单，Progress 保存活动任务的计数。 |
| 算法如何运行 | 运行时逐组做成员判断：组内按 bAny 取任一或全部，组间全部满足才解锁。编辑器另用 Reach 集合，从空集反复加入已满足前置的任务，直到一轮没有新增；剩余任务从初始状态不可达。 |

仅检查 A、B 的 ID 是否存在，发现不了“A 等 B、B 等 A”的死锁；可达性检查能指出这两个任务都进不了 Reach。运行时接一单只检查该任务的前置组。 [对应源码](Source/wangyi/Private/Quests/RuinsQuests.cpp)

~~~mermaid
flowchart TD
 A([点击接取]) -.按钮事件.-> B["UQuestBoardScreen::Accept<br/>传入当前选中的 Selected"]
 B --> C["URuinsQuests::Accept<br/>检查营地、活动任务和目标定义"]
 C --> U["Unlocked<br/>用 Completed 检查每组前置条件"]
 C -->|通过| K["Commit<br/>保存 Active 和初始进度"]
 B --> R["Refresh<br/>用实际任务状态重绘面板"]
 D["HandleDeath<br/>核对击杀归属"] --> H["Kill<br/>匹配目标敌人类，符合才累计"]
 H -->|计数变化| K2["Commit<br/>保存新的 Progress"]
 T["Track<br/>生成任务追踪提示"] --> V["Score<br/>计算当前目标已完成多少"]
 L["UQuestBoardScreen::Claim<br/>核对选中任务，提交交付请求"] --> Q["URuinsQuests::Claim<br/>检查完成条件，准备扣料与奖励"]
 Q --> V
 Q -->|满足目标| K3["Commit<br/>一起保存扣料、奖励和 Completed"]
 Q -->|写盘成功| W["Warehouse.LoadContents<br/>用成交后的物品重建仓库内容"]
~~~

实现见 [RuinsQuests.cpp](Source/wangyi/Private/Quests/RuinsQuests.cpp)，界面见 [QuestBoardScreen.cpp](Source/wangyi/Private/UI/QuestBoardScreen.cpp)。初始化时子系统读入 `/Game/任务/DA_遗迹任务列表`，再读取玩家档案。前者回答“游戏有哪些任务”，后者回答“这个玩家完成过什么”。两个玩家可以用同一份任务列表而拥有不同进度。

1. **判断解锁**：每条任务的 Requires 是前置条件组。Unlocked(Done) 逐组统计有几个 ID 出现在已完成集合。组内 bAny 为真表示至少一个，否则必须全有；组与组之间必须全部通过。没有前置组的任务可作为起点；添加一个组却让 ID 列表为空，会判定不通过。
2. **编辑举例**：要让主线 B 需要“完成主线 A，并且支线 C、D 二选一”，给 B 建两组：第一组只填 A，第二组填 C、D 并开启 bAny。要让 B 完成后开放支线 E，在 **E 的 Requires** 里填 B。代码按子任务的前置条件推导后继，不需要在 B 上再维护一次解锁名单。CheckRelationships 会生成关系报告；Issues 从初始可达集合反复扩展，能指出永远到不了的任务。
3. **接取**：Accept(ID) 检查当前是营地、没有活动任务、定义存在、尚未完成且已解锁。通过后复制 State，把 Active 写成该 ID、Progress 归零，再 Commit。只有一个 Active 字段，因此不能同时接第二单。
4. **进图追踪**：Track 读取同一个子系统生成提示。击败目标时，[SurvivalGameMode.cpp](Source/wangyi/Private/Game/SurvivalGameMode.cpp) 核对击杀归属后调用 Kill(Enemy)。Kill 再检查本局是否进行中、目标类型是不是 Kill、敌人是否 IsA 配置的类、计数是否已满。通过才加一并存档。打错怪不会涨；符合类的子类也可计数。
5. **交付物品**：Deliver 的 Score 不看击杀计数，而是遍历存档 WarehouseItems，把目标 ItemID 的 StackCount 相加。追踪界面同时显示随身数量让玩家计划撤离；带回营地的东西仍须进入仓库才算可交付。
6. **调查后撤离**：NearSite 要求距离小于 350 UE 单位且调查待完成。Survey 只设置本局 bSurveyed；成功撤离的 Finish 才把 Progress 写为 1。所以刚调查便死亡与调查后撤离不是同一结果。
7. **交付和奖励**：Claim 再查营地、活动任务、目标数量及是否已交过。提交类任务从仓库数组末尾往前扣，每摞最多扣剩余所需数量，扣空即删。随后同一份副本增加 Credits、记录 Completed、清空 Active 和 Progress。存档成功才刷新仓库。后续任务再次计算 Unlocked 时自然开放。Abandon 则只在营地清除活动任务与进度，不发奖励。

### 源码拆解 · 前置条件不是硬编码的任务顺序：Unlocked 怎样计算真假

**本段变量：** Done 是已完成任务 ID 的集合；Requires 是当前任务的前置组数组；Group 是正在检查的一组；Key 是组里某个任务 ID；Matches 是本组已完成数，每换一组就从 0 开始。

源码：[Quests/RuinsQuests.cpp，第 7 行](Source/wangyi/Private/Quests/RuinsQuests.cpp#L7)。

~~~cpp
bool FRuinsQuest::Unlocked(const TSet<FName>& Done) const
{
 for (const auto& Group : Requires)
 {
  int32 Matches=0;
  for (FName Key : Group.IDs) Matches+=Done.Contains(Key);
  if (Group.IDs.IsEmpty() || (Group.bAny ? Matches==0 : Matches!=Group.IDs.Num())) return false;
 }
 return true;
}
~~~

Done 按任务 ID 查完成记录；Requires 是多个组。外层循环没有遇到失败才会走到最后的 true，所以组间天然是“并且”。内层把 Contains 的布尔结果累加到 Matches。三元表达式选择的是**失败条件**：任选组一个都没中才失败；全选组命中数不等于组大小就失败。

例如 Requires = [{A，全选}, {B,C，任选}]，Done={A,C}：第一轮 Matches=1，第二轮也是 1，两组都不触发 return false。若 Done={B,C}，第一轮直接返回，后面完成再多支线也补不了 A。外层数组为空时没有循环，任务默认开放；有一个空组却会被 IsEmpty 拒绝。这是配置初始任务时很容易混淆的两种情况。

### 源码拆解 · 接任务：为什么先复制 State，又为什么只有一个任务能生效

**本段变量：** ID 是本次请求接取的任务名；List 是任务定义表；Q 是查到的任务定义指针，可能为空；State 是当前采用的玩家档案；N 是准备提交的新档案。这里的 Q 指任务，不是交易报价。

源码：[Quests/RuinsQuests.cpp，第 88 行](Source/wangyi/Private/Quests/RuinsQuests.cpp#L88)。

~~~cpp
bool URuinsQuests::Accept(FName ID)
{
 const auto* Q=List ? List->Find(ID):nullptr;
 if (!Hub() || !State->Active.IsNone() || !Q || State->Completed.Contains(ID) || !Q->Unlocked(State->Completed)) return false;
 auto* N=DuplicateObject(State.Get(),this); N->Active=ID;N->Progress=0;return Commit(N);
}
~~~

List 和 State 的用途不同：Find 找静态定义，State->Active 记录玩家的选择。if 中用 || 串的是拒绝理由，任一成立就结束；!Q 放在访问 Q->Unlocked 之前，利用 C++ 短路求值避免解引用空指针。这里的 Active 是一个 FName，不是数组。只要不是 None，Accept 就不能覆盖旧任务。

DuplicateObject 得到候选档案 N。若直接先写 State->Active 再存盘，一旦写盘失败，界面会显示接取成功而下次进游戏又消失。此处只改 N，返回 Commit(N) 的结果。相同写法也用于交付和设施升级。

### 源码拆解 · 交任务：为什么扣材料要倒序，而不是正序

**本段变量：** Q->Count 是任务要求的数量；Score(*Q) 是目前满足的数量；Left 是这次还需扣多少；i 是数组下标；I 是当前堆叠的引用；Used 是只从这一摞取走的数；Reward 是交付后增加的委托币。

源码：[Quests/RuinsQuests.cpp，第 106 行](Source/wangyi/Private/Quests/RuinsQuests.cpp#L106)。

~~~cpp
bool URuinsQuests::Claim()
{
 const auto* Q=Active();if (!Hub() || !Q || State->Completed.Contains(Q->ID) || Score(*Q)<Q->Count) return false;
 auto* N=DuplicateObject(State.Get(),this);
 if (Q->Goal==EQuestGoal::Deliver) {
  int32 Left=Q->Count;
  for(int32 i=N->WarehouseItems.Num()-1;i>=0 && Left>0;--i){
   auto& I=N->WarehouseItems[i];if(I.ItemID!=Q->Item)continue;
   int32 Used=FMath::Min(Left,I.StackCount);I.StackCount-=Used;Left-=Used;
   if(I.StackCount==0)N->WarehouseItems.RemoveAt(i);
  }
 }
 N->Credits+=Q->Reward;N->Completed.Add(Q->ID);N->Active=NAME_None;N->Progress=0;
 if(!Commit(N)) return false;
 Warehouse->LoadContents(State->WarehouseItems);return true;
}
~~~

Left 是“还欠多少”，不是玩家持有总量。假设数组按顺序有两摞目标材料 [4,2]，要交 5：先访问下标 1，Used=min(5,2)=2，该摞变 0、Left=3，RemoveAt(1)；再访问下标 0，扣 3 留 1，Left=0，循环结束。倒序删元素不会跳过尚未处理的前一个元素。若正序删除又直接 i++，后一个元素前移就可能漏扣。

奖励、完成集合、活动任务清空都写在同一份 N 上。只有 Commit 通过才让 Warehouse 加载新内容，因此不会发生“材料扣掉了但奖励只存在按钮文本里”。击杀任务也走 Claim 发奖，但不进 Deliver 的扣料分支。

### 本功能的函数实现

#### AQuestHubMode::ShowBoard
创建委托板并交给视口显示。[定位到实现](Source/wangyi/Private/Quests/QuestHub.cpp#L19)

~~~text
站点交互 → 创建委托界面 → 填入玩家档案 → 放进视口并将输入交给面板。
~~~

- 第 13 行 · `SetInputMode` · 切换后续输入由界面还是游戏接收。

<details><summary>展开 C++ 实现</summary>

```cpp
void AQuestHubMode::ShowBoard()
{
 auto* View=GetWorld()->GetGameViewport();
 auto* Q=GetGameInstance()->GetSubsystem<URuinsQuests>();
 if(!View || !Q) return;
 auto* Screen=CreateWidget<UQuestBoardScreen>(GetGameInstance(),LoadClass<UQuestBoardScreen>(nullptr,TEXT("/Game/界面/任务/WBP_委托板.WBP_委托板_C")));
 if(!ensure(Screen))return;
 auto Body=Screen->TakeWidget();
 Screen->Open(Q,this,Notice.IsEmpty()?TEXT("Esc / Tab  返回屋内"):Notice);
 if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
 Board=SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(960).HeightOverride(640)[Body]];
 View->AddViewportWidgetContent(Board.ToSharedRef(),30);
 if(auto* PC=GetWorld()->GetFirstPlayerController()){PC->bShowMouseCursor=true;FInputModeUIOnly Input;Input.SetWidgetToFocus(Body);PC->SetInputMode(Input);}
}
```

</details>

#### FRuinsQuest::Unlocked
遍历前置组，每组重新数已完成的 ID；任一组不满足就提前拒绝。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L7)

要求 A 且（B 或 C）：Done={B} → 第一组缺 A → false；Done={A,C} → 两组都过 → true。组内 Matches 每组从 0 开始。

~~~text
          组一 ALL        组二 ANY
前置        [A]            [B] [C]      返回值
Done={C}     ✗              ✗   ✓        false
Done={A}     ✓              ✗   ✗        false
Done={A,C}   ✓              ✗   ✓        true

组内按 bAny 计数；组与组之间要求全部通过。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool FRuinsQuest::Unlocked(const TSet<FName>& Done) const
{
 for (const auto& Group : Requires)
 {
  int32 Matches=0;
  for (FName Key : Group.IDs) Matches+=Done.Contains(Key);
  if (Group.IDs.IsEmpty() || (Group.bAny ? Matches==0 : Matches!=Group.IDs.Num())) return false;
 }
 return true;
}
```

</details>

#### URuinsQuestList::QuestIDs
遍历定义，把任务 ID 转成字符串列表。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L17)

~~~text
定义数组 [任务A,任务B] → 逐项取 ID 并转成字符串 → 返回 [A,B]，不涉及玩家完成进度。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
TArray<FString> URuinsQuestList::QuestIDs() const
{
 TArray<FString> Out;
 for (const auto& Q : Quests) Out.Add(Q.ID.ToString());
 return Out;
}
```

</details>

#### URuinsQuestList::Find
按 ID 在定义数组里查找，找不到返回空指针。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L23)

~~~text
输入 B → 遍历定义直到 ID==B → 返回该定义的指针
全部不匹配 → nullptr。
~~~

- 第 3 行 · `FindByPredicate` · 用谓词逐项匹配，返回首个匹配项或空指针。

<details><summary>展开 C++ 实现</summary>

```cpp
const FRuinsQuest* URuinsQuestList::Find(FName ID) const
{
 return Quests.FindByPredicate([ID](const FRuinsQuest& Q){return Q.ID==ID;});
}
```

</details>

#### URuinsQuestList::Issues
检查字段和前置引用，从可达任务反复扩展以发现不可达定义。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L27)

~~~text
先检字段与 ID → 再算可达集合：起点 A → 放开依赖 A 的 B → 直到集合不再增长 → 剩余任务写入错误报告。
~~~

- 第 21 行 · `Unlocked` · 遍历前置组，每组重新数已完成的 ID；任一组不满足就提前拒绝。

<details><summary>展开 C++ 实现</summary>

```cpp
FString URuinsQuestList::Issues() const
{
 TArray<FString> Errors;
 TSet<FName> Seen,Reach;
 for (const auto& Q : Quests)
 {
  if (Q.ID.IsNone() || Seen.Contains(Q.ID) || Q.Count<1 || Q.Reward<0 || Q.Title.IsEmpty() ||
      (Q.Goal==EQuestGoal::Kill && Q.Enemy.IsNull()) || (Q.Goal==EQuestGoal::Deliver && Q.Item.IsNone()) ||
      (Q.Goal==EQuestGoal::SurveyExtract && Q.Count!=1))
   Errors.Add(Q.ID.ToString()+TEXT("：编号重复、为空或目标设置不完整"));
  Seen.Add(Q.ID);
  for (const auto& G : Q.Requires)
  {
   if (G.IDs.IsEmpty()) Errors.Add(Q.ID.ToString()+TEXT("：空条件组"));
   for (FName ID : G.IDs) if (ID==Q.ID || !Find(ID)) Errors.Add(Q.ID.ToString()+TEXT("：无效前置 ")+ID.ToString());
  }
 }
 int32 Last;
 do {
  Last=Reach.Num();
  for (const auto& Q : Quests) if (Q.Unlocked(Reach)) Reach.Add(Q.ID);
 } while(Last!=Reach.Num());
 for (const auto& Q : Quests) if (!Reach.Contains(Q.ID)) Errors.Add(Q.ID.ToString()+TEXT("：从初始状态不可达"));
 return FString::Join(Errors,TEXT("\n"));
}
```

</details>

#### URuinsQuestList::CheckRelationships
先收集配置错误，再反查哪些任务引用当前 ID，生成编辑器报告。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L52)

~~~text
Issues 提供错误 → 对每个父任务扫描其他任务的 Requires → 将子任务标题去重后写成“父 → 子”。
~~~

- 第 3 行 · `Issues` · 检查字段和前置引用，从可达任务反复扩展以发现不可达定义。

<details><summary>展开 C++ 实现</summary>

```cpp
void URuinsQuestList::CheckRelationships()
{
 RelationshipReport=Issues();
 if (RelationshipReport.IsEmpty()) RelationshipReport=TEXT("关系检查通过");
 for (const auto& Q : Quests)
 {
  TArray<FString> Links;
  for (const auto& Child : Quests) for (const auto& Group : Child.Requires)
   if (Group.IDs.Contains(Q.ID)) Links.AddUnique(Child.Title.ToString());
  if (!Links.IsEmpty()) RelationshipReport+=TEXT("\n")+Q.Title.ToString()+TEXT(" → ")+FString::Join(Links,TEXT("、"));
 }
}
```

</details>

#### URuinsQuestList::PostLoad
资产加载后重算关系报告。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L64)

~~~text
任务资产从磁盘加载 → 父类 PostLoad → CheckRelationships → 得到当前资产的关系报告。
~~~

- 第 1 行 · `CheckRelationships` · 先收集配置错误，再反查哪些任务引用当前 ID，生成编辑器报告。

<details><summary>展开 C++ 实现</summary>

```cpp
void URuinsQuestList::PostLoad(){Super::PostLoad();CheckRelationships();}
```

</details>

#### URuinsQuestList::PostEditChangeProperty
编辑器修改属性后重算报告。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L66)

~~~text
设计师修改前置项 → UE 属性事件 → 重新生成报告 → 可在编辑器立即看到配置结果。
~~~

- 第 1 行 · `CheckRelationships` · 先收集配置错误，再反查哪些任务引用当前 ID，生成编辑器报告。

<details><summary>展开 C++ 实现</summary>

```cpp
void URuinsQuestList::PostEditChangeProperty(FPropertyChangedEvent& Change){Super::PostEditChangeProperty(Change);CheckRelationships();}
```

</details>

#### URuinsQuests::Active
取档案中 Active 对应的任务定义。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L86)

~~~text
State.Active=B → List.Find(B) → 返回定义
没有列表或找不到 B → 空。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
const FRuinsQuest* URuinsQuests::Active() const {return List ? List->Find(State->Active) : nullptr;}
```

</details>

#### URuinsQuests::Accept
检查营地、空任务位及解锁条件，把新 ID 写进副本后提交。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L88)

~~~text
Active=空、已解锁 → 复制 State → 副本 Active=B、Progress=0 → Commit。已有活动任务时在复制前返回。
~~~

- 第 4 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 4 行 · `Unlocked` · 遍历前置组，每组重新数已完成的 ID；任一组不满足就提前拒绝。
- 第 5 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 5 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::Accept(FName ID)
{
 const auto* Q=List ? List->Find(ID):nullptr;
 if (!Hub() || !State->Active.IsNone() || !Q || State->Completed.Contains(ID) || !Q->Unlocked(State->Completed)) return false;
 auto* N=DuplicateObject(State.Get(),this); N->Active=ID;N->Progress=0;return Commit(N);
}
```

</details>

#### URuinsQuests::Abandon
要求在营地且有活动任务，清空活动 ID 和计数后提交。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L94)

~~~text
营地 + Active=B → 副本清空 Active 和 Progress → 提交
已完成集合与余额不增加。
~~~

- 第 3 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 4 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 4 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::Abandon()
{
 if (!Hub() || State->Active.IsNone()) return false;
 auto* N=DuplicateObject(State.Get(),this);N->Active=NAME_None;N->Progress=0;return Commit(N);
}
```

</details>

#### URuinsQuests::Score
交物目标累加仓库中的目标堆叠，其余目标读取活动任务进度。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L99)

~~~text
交付残片：仓库 [残片×2,钥匙×1,残片×3] → 2+3=5
击杀任务则读取该活动任务的 Progress。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
int32 URuinsQuests::Score(const FRuinsQuest& Q) const
{
 if(Q.Goal!=EQuestGoal::Deliver) return State->Active==Q.ID ? State->Progress : 0;
 int32 Total=0;
 for(const auto& I:State->WarehouseItems) if(I.ItemID==Q.Item) Total+=I.StackCount;
 return Total;
}
```

</details>

#### URuinsQuests::Claim
复核目标，倒序扣提交材料，奖励和完成标记一起保存。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L106)

需 5 个残片，仓库 [2,4] → 从末尾取 4 再取 1 → 剩 [1] → 奖励、Completed、清空 Active 同写进副本 → 保存成功后刷新仓库。

~~~text
仓库副本       UID 12     UID 19      Left    本轮动作
初始             2          4           5      从末尾开始
处理 UID 19      2          —           1      扣 4，移除空摞
处理 UID 12      1          —           0      扣 1，循环停止
提交成功         1          —           0      奖励及 Completed 一并生效

从尾部移除元素，不会改变尚未处理的前面那些下标。
~~~

- 第 3 行 · `Active` · 取档案中 Active 对应的任务定义。
- 第 3 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 3 行 · `Score` · 交物目标累加仓库中的目标堆叠，其余目标读取活动任务进度。
- 第 4 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 10 行 · `RemoveAt` · 移除数组元素；其后元素的下标会前移。
- 第 14 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。
- 第 15 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::Claim()
{
 const auto* Q=Active();if (!Hub() || !Q || State->Completed.Contains(Q->ID) || Score(*Q)<Q->Count) return false;
 auto* N=DuplicateObject(State.Get(),this);
 if (Q->Goal==EQuestGoal::Deliver) {
  int32 Left=Q->Count;
  for(int32 i=N->WarehouseItems.Num()-1;i>=0 && Left>0;--i){
   auto& I=N->WarehouseItems[i];if(I.ItemID!=Q->Item)continue;
   int32 Used=FMath::Min(Left,I.StackCount);I.StackCount-=Used;Left-=Used;
   if(I.StackCount==0)N->WarehouseItems.RemoveAt(i);
  }
 }
 N->Credits+=Q->Reward;N->Completed.Add(Q->ID);N->Active=NAME_None;N->Progress=0;
 if(!Commit(N)) return false;
 Warehouse->LoadContents(State->WarehouseItems);return true;
}
```

</details>

#### URuinsQuests::Kill
匹配局内目标类型和敌人类，未达上限才复制档案加一。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L122)

~~~text
局内目标 3 只、已有 2 → Pawn 属于配置类 → Progress 2→3 并提交
已满 3 或类型不符 → 提前返回。
~~~

- 第 3 行 · `Active` · 取档案中 Active 对应的任务定义。
- 第 6 行 · `IsA` · 允许匹配指定类或它的子类。
- 第 7 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 7 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。

<details><summary>展开 C++ 实现</summary>

```cpp
void URuinsQuests::Kill(APawn* Pawn)
{
 const auto* Q=Active();
 if (!bRun || !Pawn || !Q || Q->Goal!=EQuestGoal::Kill || State->Progress>=Q->Count) return;
 const UClass* Target=Q->Enemy.LoadSynchronous();
 if (!Target || !Pawn->IsA(Target)) return;
 auto* N=DuplicateObject(State.Get(),this);++N->Progress;Commit(N);
}
```

</details>

#### URuinsQuests::SitePending
判断当前是否还有待完成的调查目标。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L130)

~~~text
正在本局 ∧ 尚未调查 ∧ 活动目标为调查撤离 ∧ Progress=0 → true
任一项失败即 false。
~~~

- 第 3 行 · `Active` · 取档案中 Active 对应的任务定义。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::SitePending() const
{
 const auto* Q=Active();
 return bRun && !bSurveyed && Q && Q->Goal==EQuestGoal::SurveyExtract && State->Progress==0;
}
```

</details>

#### URuinsQuests::NearSite
先确认调查待完成，再比较玩家与目标点的距离。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L135)

~~~text
先查 SitePending → 再计算玩家到调查点距离
距离 349 → 通过，350 → 不通过。
~~~

- 第 3 行 · `SitePending` · 判断当前是否还有待完成的调查目标。
- 第 3 行 · `Active` · 取档案中 Active 对应的任务定义。

**代入一次执行。** 短路求值从左到右。SitePending 为假时不会访问 Active()->Site；为真时，说明已经有符合类型的活动任务。距离阈值使用严格小于，349 可以通过，350 不通过。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::NearSite(const FVector& P) const
{
 return SitePending() && FVector::Dist(P,Active()->Site)<350;
}
```

</details>

#### URuinsQuests::Survey
在有效范围内设置本局调查标志，留到撤离结算。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L139)

~~~text
NearSite=false → 不改标志
true → bSurveyed: false→true。此时打开存档，目标计数仍等撤离时更新。
~~~

- 第 1 行 · `NearSite` · 先确认调查待完成，再比较玩家与目标点的距离。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::Survey(const FVector& P){if (!NearSite(P)) return false;bSurveyed=true;return true;}
```

</details>

#### URuinsQuests::Track
按目标类型组合提示，交付目标分别展示仓库与随身数量。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L153)

~~~text
Active=空 → 空文本
目标已满 → 回营提示
交付未满 → 仓库计数与随身计数并列展示。
~~~

- 第 3 行 · `Active` · 取档案中 Active 对应的任务定义。
- 第 5 行 · `Score` · 交物目标累加仓库中的目标堆叠，其余目标读取活动任务进度。
- 第 10 行 · `GetGridItems` · 返回网格物品数组。
- 第 11 行 · `GetSlots` · 返回装备槽数组。

<details><summary>展开 C++ 实现</summary>

```cpp
FString URuinsQuests::Track(const UInventoryComponent* Inv) const
{
 const auto* Q=Active();if (!Q) return {};
 FString Text=Q->Title.ToString()+TEXT("  |  ");
 if (Score(*Q)>=Q->Count) return Text+TEXT("目标已达成 · 返回营地交付");
 if (Q->Goal==EQuestGoal::SurveyExtract) return Text+(bSurveyed ? TEXT("调查完成 · 安全撤离") : Q->Instruction.ToString());
 if (Q->Goal==EQuestGoal::Deliver)
 {
  int32 Held=0;
  if (Inv) {for (const auto& I : Inv->GetGridItems()) if (I.ItemID==Q->Item) Held+=I.StackCount;
   for (const auto& S : Inv->GetSlots()) if(S.Item.ItemID==Q->Item) Held+=S.Item.StackCount;}
  return Text+FString::Printf(TEXT("%s · 仓库 %d / %d · 随身 %d（撤离后入库）"),*Q->Instruction.ToString(),Score(*Q),Q->Count,Held);
 }
 return Text+FString::Printf(TEXT("%s  %d / %d"),*Q->Instruction.ToString(),Score(*Q),Q->Count);
}
```

</details>

#### UQuestBoardRow::NativeOnInitialized
把行按钮绑定到选中该行的回调。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L8)

~~~text
一行任务的按钮 → 注册 Select 回调 → 玩家点击才把选择交给屏幕。
~~~

- 第 4 行 · `AddDynamic` · 登记事件接收函数，实际执行发生在事件触发时。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardRow::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SelectButton->OnClicked.AddDynamic(this,&UQuestBoardRow::Select);
}
```

</details>

#### UQuestBoardScreen::NativeOnInitialized
绑定详情按钮和营地操作按钮。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L13)

~~~text
屏幕创建一次 → 把接取、交付等按钮连接到各自回调 → 后续点击只触发对应操作。
~~~

- 第 9 行 · `AddDynamic` · 登记事件接收函数，实际执行发生在事件触发时。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);
    StorageButton->SetVisibility(ESlateVisibility::Collapsed);
    CraftButton->SetVisibility(ESlateVisibility::Collapsed);
    ShopButton->SetVisibility(ESlateVisibility::Collapsed);
    RaidButton->SetVisibility(ESlateVisibility::Collapsed);
    Detail->AcceptButton->OnClicked.AddDynamic(this,&UQuestBoardScreen::Accept);
    Detail->ClaimButton->OnClicked.AddDynamic(this,&UQuestBoardScreen::Claim);
    Detail->AbandonButton->OnClicked.AddDynamic(this,&UQuestBoardScreen::Abandon);
    Detail->KeepButton->OnClicked.AddDynamic(this,&UQuestBoardScreen::Keep);
}
```

</details>

#### UQuestBoardScreen::Open
保存子系统和宿主引用，初始化列表。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L26)

~~~text
档案、Hub、提示 → 保存引用 → Selected 初始取当前活动任务 → Refresh。
~~~

- 第 3 行 · `Refresh` · 重建任务行并刷新当前详情。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Open(URuinsQuests* InProfile,AQuestHubMode* InHub,const FString& Message)
{
    Profile=InProfile;Hub=InHub;Selected=Profile->State->Active;Notice=Message;Refresh();
}
```

</details>

#### UQuestBoardScreen::Status
从活动、已完成及前置状态计算列表标签。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L30)

~~~text
先查 Completed → 已交付
再查 Active → 执行中 / 可交付
再查解锁与活动位 → 未解锁 / 可接取 / 已有其他委托。
~~~

- 第 4 行 · `Score` · 交物目标累加仓库中的目标堆叠，其余目标读取活动任务进度。
- 第 5 行 · `Unlocked` · 遍历前置组，每组重新数已完成的 ID；任一组不满足就提前拒绝。

<details><summary>展开 C++ 实现</summary>

```cpp
FString UQuestBoardScreen::Status(const FRuinsQuest& D)const
{
    if(Profile->State->Completed.Contains(D.ID))return TEXT("已交付");
    if(Profile->State->Active==D.ID)return Profile->Score(D)>=D.Count?TEXT("可交付"):TEXT("执行中");
    if(!D.Unlocked(Profile->State->Completed))return TEXT("未解锁");
    return Profile->State->Active.IsNone()?TEXT("可接取"):TEXT("已有其他委托");
}
```

</details>

#### UQuestBoardScreen::Refresh
重建任务行并刷新当前详情。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L37)

~~~text
旧任务行 → 清理 → 按定义重建条目并绑定各自 ID → 更新当前选择的详情。
~~~

- 第 8 行 · `Unlocked` · 遍历前置组，每组重新数已完成的 ID；任一组不满足就提前拒绝。
- 第 16 行 · `Status` · 从活动、已完成及前置状态计算列表标签。
- 第 21 行 · `ShowDetail` · 读取选中定义、目标与奖励，更新可操作按钮。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Refresh()
{
    QuestList->ClearChildren();
    Wallet->SetText(FText::FromString(FString::Printf(TEXT("委托币  %d"),Profile->State->Credits)));
    NoticeText->SetText(FText::FromString(Profile->Error.IsEmpty()?Notice:Profile->Error));
    TArray<const FRuinsQuest*> Visible;
    if(Profile->List)for(const auto& D:Profile->List->Quests){
        if(D.bHidden && !D.Unlocked(Profile->State->Completed) && !Profile->State->Completed.Contains(D.ID) && Profile->State->Active!=D.ID)continue;
        Visible.Add(&D);
    }
    if(!Visible.ContainsByPredicate([this](auto D){return D->ID==Selected;}))Selected=Visible.IsEmpty()?NAME_None:Visible[0]->ID;
    for(auto D:Visible){
        auto* Row=CreateWidget<UQuestBoardRow>(this,RowClass);
        if(!Row)continue;
        Row->QuestName->SetText(D->ID==Selected?FText::FromString(TEXT("【")+D->Title.ToString()+TEXT("】")):D->Title);
        Row->RowStatus->SetText(FText::FromString(FString::Printf(TEXT("%s · %s"),D->bMain?TEXT("主线"):TEXT("支线"),*Status(*D))));
        Row->SelectAction=FSimpleDelegate::CreateUObject(this,&UQuestBoardScreen::Select,D->ID);

        QuestList->AddChildToVerticalBox(Row);
    }
    ShowDetail();
}
```

</details>

#### UQuestBoardScreen::Select
记录选中的任务 ID 并更新显示。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L59)

~~~text
点击 B 行 → Selected=B → 详情改为 B
此时档案中的 Active 仍是原值。
~~~

- 第 3 行 · `Refresh` · 重建任务行并刷新当前详情。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Select(FName ID)
{
    Selected=ID;ConfirmAbandon=false;Refresh();
}
```

</details>

#### UQuestBoardScreen::ShowDetail
读取选中定义、目标与奖励，更新可操作按钮。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L63)

~~~text
当前 Selected → 找任务定义及状态 → 用目标、前置和奖励填详情 → 更新按钮是否可用。
~~~

- 第 10 行 · `Score` · 交物目标累加仓库中的目标堆叠，其余目标读取活动任务进度。
- 第 22 行 · `Unlocked` · 遍历前置组，每组重新数已完成的 ID；任一组不满足就提前拒绝。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::ShowDetail()
{
    const auto* D=Profile->List?Profile->List->Find(Selected):nullptr;
    Detail->SetVisibility(D?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(!D)return;
    bool Done=Profile->State->Completed.Contains(D->ID),Active=Profile->State->Active==D->ID;
    Detail->QuestTitle->SetText(FText::FromString(D->Chapter.ToString()+TEXT(" · ")+D->Title.ToString()));
    Detail->Instruction->SetText(D->Instruction);
    Detail->Progress->SetText(FText::FromString(Active || D->Goal==EQuestGoal::Deliver?
        FString::Printf(TEXT("当前进度  %d / %d"),Profile->Score(*D),D->Count):FString::Printf(TEXT("目标数量  %d"),D->Count)));
    Detail->Reward->SetText(FText::FromString(FString::Printf(TEXT("%d 委托币"),D->Reward)));
    TArray<FString> Groups;
    for(const auto& Group:D->Requires){
        TArray<FString> Names;
        for(FName ID:Group.IDs){
            auto* Parent=Profile->List->Find(ID);
            Names.Add((Profile->State->Completed.Contains(ID)?FString(TEXT("✓ ")):FString(TEXT("○ ")))+(Parent?Parent->Title.ToString():ID.ToString()));
        }
        Groups.Add((Group.bAny?FString(TEXT("任选一项：")):FString(TEXT("全部完成：")))+FString::Join(Names,TEXT("、")));
    }
    Detail->Conditions->SetText(FText::FromString(Groups.IsEmpty()?TEXT("无前置委托"):FString::Join(Groups,TEXT("\n"))));
    Detail->AcceptButton->SetIsEnabled(!Done && D->Unlocked(Profile->State->Completed) && Profile->State->Active.IsNone());
    Detail->ClaimButton->SetIsEnabled(Active && Profile->Score(*D)>=D->Count);
    Detail->AbandonButton->SetVisibility(Active?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Detail->KeepButton->SetVisibility(Active && ConfirmAbandon?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Detail->AbandonText->SetText(FText::FromString(ConfirmAbandon?TEXT("确认放弃并清除进度"):TEXT("放弃委托")));
}
```

</details>

#### UQuestBoardScreen::Accept
将选中 ID 交给子系统接取并刷新。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L90)

~~~text
点击接取 → 把 Selected 送给 Profile.Accept → 成功则设提示 → Refresh 重新读档案显示结果。
~~~

- 第 5 行 · `Refresh` · 重建任务行并刷新当前详情。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Accept()
{
    Notice.Reset();ConfirmAbandon=false;
    if(Profile->Accept(Selected))Notice=TEXT("已接取委托");
    Refresh();
}
```

</details>

#### UQuestBoardScreen::Claim
检查当前选择，尝试交付并显示新解锁任务。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L96)

~~~text
所选 ID 与 Active 对不上 → 直接返回
对得上 → 记录先前锁定项 → 尝试交付 → 比较新解锁条目供提示。
~~~

- 第 5 行 · `Unlocked` · 遍历前置组，每组重新数已完成的 ID；任一组不满足就提前拒绝。
- 第 11 行 · `Refresh` · 重建任务行并刷新当前详情。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Claim()
{
    if(Selected!=Profile->State->Active || Selected.IsNone() || !Profile->List)return;
    TArray<FName> Locked;
    for(const auto& D:Profile->List->Quests)if(!D.Unlocked(Profile->State->Completed))Locked.Add(D.ID);
    if(Profile->Claim()){
        TArray<FString> New;
        for(auto ID:Locked){auto D=Profile->List->Find(ID);if(D && D->Unlocked(Profile->State->Completed))New.Add(D->Title.ToString());}
        Notice=New.IsEmpty()?TEXT("委托已交付"):TEXT("新委托已解锁：")+FString::Join(New,TEXT("、"));
    }
    ConfirmAbandon=false;Refresh();
}
```

</details>

#### UQuestBoardScreen::Abandon
处理放弃任务的确认与执行。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L108)

~~~text
第一次点击 → 进入放弃确认
确认后 → 子系统 Abandon → 重新显示档案中的活动状态。
~~~

- 第 4 行 · `ShowDetail` · 读取选中定义、目标与奖励，更新可操作按钮。
- 第 5 行 · `Refresh` · 重建任务行并刷新当前详情。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Abandon()
{
    if(Selected.IsNone() || Selected!=Profile->State->Active)return;
    if(!ConfirmAbandon){ConfirmAbandon=true;ShowDetail();return;}
    ConfirmAbandon=false;Notice.Reset();Profile->Abandon();Refresh();
}
```

</details>

#### UQuestBoardScreen::Keep
取消放弃确认。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L114)

~~~text
确认放弃中 → ConfirmAbandon=false → 重画详情，原任务持续有效。
~~~

- 第 1 行 · `ShowDetail` · 读取选中定义、目标与奖励，更新可操作按钮。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Keep(){ConfirmAbandon=false;ShowDetail();}
```

</details>

#### UQuestBoardScreen::Storage
转到仓库面板。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L115)

~~~text
委托板上的仓库入口 → Hub 有效 → OpenStorage → 切换面板。
~~~

- 第 1 行 · `OpenStorage` · 把营地包和关闭回调交给仓库界面。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Storage(){if(Hub.IsValid())Hub->OpenStorage();}
```

</details>

#### UQuestBoardScreen::Craft
转到合成面板。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L116)

~~~text
委托板入口 → Hub 有效 → OpenCommerce(Craft) → 加载配方目录。
~~~

- 第 1 行 · `OpenCommerce` · 根据 Action 选合成台或商店界面类，取得子系统并打开面板。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Craft(){if(Hub.IsValid())Hub->OpenCommerce(ECampAction::Craft);}
```

</details>

#### UQuestBoardScreen::Shop
转到商店面板。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L117)

~~~text
委托板入口 → Hub 有效 → OpenCommerce(Buy) → 进入购买模式。
~~~

- 第 1 行 · `OpenCommerce` · 根据 Action 选合成台或商店界面类，取得子系统并打开面板。

<details><summary>展开 C++ 实现</summary>

```cpp
void UQuestBoardScreen::Shop(){if(Hub.IsValid())Hub->OpenCommerce(ECampAction::Buy);}
```

</details>

#### UQuestBoardScreen::NativeOnPreviewKeyDown
在控件层处理键盘事件并返回是否已消费。[定位到实现](Source/wangyi/Private/UI/QuestBoardScreen.cpp#L121)

~~~text
Esc / Tab 且宿主有效 → 首次按下才返回房间 → Handled
其它键 → 交父类。
~~~

- 第 4 行 · `ReturnToHouse` · 移除当前面板并还原角色操作。

<details><summary>展开 C++ 实现</summary>

```cpp
FReply UQuestBoardScreen::NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Key)
{
    if((Key.GetKey()==EKeys::Escape || Key.GetKey()==EKeys::Tab) && Hub.IsValid()){
        if(!Key.IsRepeat())Hub->ReturnToHouse();
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry,Key);
}
```

</details>

#### ASurvivalGameMode::HandleDeath
区分玩家死亡和敌人死亡，归属正确时累计击杀并更新任务。[定位到实现](Source/wangyi/Private/Game/SurvivalGameMode.cpp#L89)

~~~text
死亡者与攻击者 → 区分玩家死亡与击杀敌人 → 核对击杀归属后才为玩家记任务击杀、局内收益。
~~~

- 第 5 行 · `FinishRun` · 根据撤离结果请求子系统结算，存档失败时提前返回。
- 第 8 行 · `Kill` · 匹配局内目标类型和敌人类，未达上限才复制档案加一。
- 第 8 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
void ASurvivalGameMode::HandleDeath(AController* DeadController,AController* AttackController)
{
 if (!IsRunning() || !DeadController) return;
 ACombatCharacter* Player=RunPlayer.Get();
 if (Player && DeadController==Player->GetController()) { FinishRun(EExtractionResult::Dead); return; }
 if (AEnemyCharacter* Enemy=Cast<AEnemyCharacter>(DeadController->GetPawn()))
 {
  if (Player && AttackController && AttackController==Player->GetController()) { if (auto* GI=GetGameInstance()) GI->GetSubsystem<URuinsQuests>()->Kill(Enemy); ++Kills; AddGold(Enemy->GoldReward); OnUpdated.Broadcast(); }
 }
}
```

</details>

#### Select
任务行发出选择委托；屏幕接收选中 ID 后刷新详情。[定位到实现](Source/wangyi/Public/UI/QuestBoardScreen.h#L23)

~~~text
行被点中 → ExecuteIfBound → 带着该行预绑定的 ID 通知屏幕
未绑定则结束。
~~~

- 第 1 行 · `ExecuteIfBound` · 仅在宿主已绑定回调时触发操作。

<details><summary>展开 C++ 实现</summary>

```cpp
UFUNCTION() void Select(){SelectAction.ExecuteIfBound();}
```

</details>

### 排查与测试

有材料却交不了任务时，在 Score 处检查 WarehouseItems 中的 ItemID 和数量。只放进保险箱或随身包的物品不会计入交付。 [查看项目测试](Source/wangyi/Private/Tests/QuestBoardTests.cpp)

### 实机核对

接取任务后尝试再接一单；完成目标回营交付，观察 Active 清空、Completed 增加、前置依赖该任务的条目解锁。

<a id="feature-3"></a>

## 3. 合成台与配方制作

### 设计思路与实现选择

合成的难点是扣料也会腾出格子。先检查当前有无空位会错拒一些能做的配方；直接从真实仓库扣料又可能在放产物时失败。因此预览和确认共用一次完整的库存模拟。

~~~text
FCampOrder → 复制库存 → 排序选摞 → 扣料腾格 → 试放产物 → FCampQuote → 确认时复算
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | FCampRecipe 的 Materials 是材料数组；Candidates 只存匹配堆叠的数组下标。FCampQuote.Items 保存模拟库存，Consumed、Added 用 TMap<int32,int32> 记录每个 UID 的数量变化，用于预览和复核。 |
| 算法如何运行 | 每种材料筛出候选，按数量升序排列，同数量按行、列排序。逐摞取 min(剩余需求, 摞数量)，清掉空摞，再先补同类摞、后试找连续格。确认时对比新旧报价，结果相同才保存。 |

需求 5、库存分成 2 和 6：先扣完 2，再扣 3，可腾出第一摞的位置。小摞优先是确定性的局部规则，不能保证为所有形状找到最优布局。 [对应源码](Source/wangyi/Private/Quests/CampCommerce.cpp)

~~~mermaid
sequenceDiagram
 actor P as 玩家
 participant UI as UCampCommerceScreen
 participant Q as URuinsQuests
 participant G as 临时仓库组件
 P->>UI: Select 选配方或 ChangeQuantity 改份数
 UI->>UI: UpdateQuote 组织订单、更新预览
 UI->>Q: QuoteCamp 在库存副本上模拟扣料和产出
 opt 产物未完全并入已有堆叠
 Q->>G: LoadContents 装入模拟扣料后的库存
 Q->>G: AddItemAuto 给剩余产物找连续空间
 end
 Q-->>UI: FCampQuote 含扣哪些 UID、放哪里或失败原因
 P->>UI: Confirm 点击确认
 UI->>Q: ConfirmCamp 复核显示过的报价
 Q->>Q: QuoteCamp 按最新库存重新报价
 alt 报价有效且结果一致
 Q->>Q: Commit 保存新余额和库存
 opt 写盘成功
 Q->>Q: Warehouse.LoadContents 应用已保存的库存
 end
 else 材料不足、放不下或报价过期
 Q-->>UI: false 和 Error
 end
 UI->>UI: UpdateQuote 刷新成交后或失败后的预览
~~~

默认配方见 [DefaultGame.ini](Config/DefaultGame.ini)。一级合成台做一份需要 5 个残片、产量 1。这里最容易写错的是先从真实仓库扣材料，再发现产物无处可放。项目将操作分成两个函数：

**选中配方 → QuoteCamp(Order) → 展示 FCampQuote → 点击确认 → ConfirmCamp 再报价 → Commit。**

- Order 带操作类型、目录 Index、Quantity；出售还带 UID。QuoteCamp 先验证在营地、有仓库和档案、数量为 1～99，再把真实余额和网格列表复制到 Q。后面即使中途失败，也只改了这份报价。
- 假设仓库有 UID 12 的 2 个残片、UID 19 的 6 个。按 ItemID 筛选，先按数量从小到大排列，同数量先按行再按列。第一次取 min(5,2)=2，第二次取 min(3,6)=3。Q.Consumed 记下 12→2、19→3；模拟库存中前一摞被清空，后一摞剩 3。只有 4 个时直接返回缺 1 个，不会真扣。
- 清理空摞后再放产物。因此，刚腾出的格子可以利用。优先补进已有同类未满堆叠，剩余数量才交给临时 UInventoryComponent。临时组件使用真实仓库的长宽和物品表，并保留 UID 分配起点。AddItemAuto 按堆叠上限和可用位置放置；任何一份放不下，整单失败。
- **反例**：消耗材料后只剩三个互不相邻的单格。即便总面积为 3，短剑仍需要连续的 1×3 或 3×1；不会拆成三块塞进去。此时报价含 Issue，真实材料还在。
- ConfirmCamp 不信任旧预览。它用相同 Order 重算 Actual，比较余额、完整物品列表、Consumed 和 Added。比如另一操作移动了材料，导致拟成交后的格子不同，旧报价就不能用。全部一致才把结果写入档案副本，Commit 成功再同步真实仓库。

### 源码拆解 · UI 选择一摞：Index、UID 和数量为何分开传

**本段变量：** Order 是界面保存的当前订单；Index 选目录中的一行，UID 选仓库里的一摞；Quantity 是份数或件数；Value 是数量控件传来的浮点数，N 是取整并限制范围后的整数，不是档案副本。

源码：[UI/CampCommerceScreen.cpp，第 83 行](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L83)。

~~~cpp
void UCampCommerceScreen::Select(int32 Index,int32 UID)
{
    Order.Index=Index;Order.UID=UID;Order.Quantity=1;
    NoticeText->SetText(Index==INDEX_NONE?FText::FromString(TEXT("商店不回收此物品")):FText::GetEmpty());
    QuantityInput->SetValue(1);UpdateQuote();
}
void UCampCommerceScreen::ChangeQuantity(float Value)
{
    int32 N=FMath::Clamp(FMath::RoundToInt(Value),1,99);
    if(!Profile || N==Order.Quantity)return;
    Order.Quantity=N;NoticeText->SetText(FText::GetEmpty());UpdateQuote();
}
~~~

Index 表示使用哪一行商品价目或配方，UID 表示操作仓库里的哪一摞，两者不能互换。切换选择时数量重置为 1；ChangeQuantity 把控件浮点值四舍五入并限制到 1～99。若数值没变就直接返回，避免程序设置控件数值时重复计算。

UpdateQuote 调用 Profile->QuoteCamp(Order) 把报价存在控件成员 Quote；确认按钮则通过 OnClicked.AddDynamic 绑定 Confirm，传入同一份 Order 和最后一次显示的 Quote。这样蓝图里把按钮从左边拖到右边并不会改变结算规则。

### 源码拆解 · 合成扣料循环：为什么排序的是下标，而不是仓库本身

**本段变量：** Cost 是配方中的一条材料要求；Need 是该材料整个订单还缺多少；Candidates 存 Q.Items 的下标；Stack 引用模拟库存中的一摞；Take 是本轮扣量；Consumed 是“堆叠 UID → 总扣量”的表。此处 Q 是 FCampQuote。

源码：[Quests/CampCommerce.cpp，第 32 行](Source/wangyi/Private/Quests/CampCommerce.cpp#L32)。

~~~cpp
        if(Recipe.Yield<1 || Recipe.Materials.IsEmpty()) return Fail(TEXT("配方缺少有效的产量或材料"));
        Output*=Recipe.Yield;
        for(const auto& Cost:Recipe.Materials)
        {
            if(Cost.Count<1 || !Warehouse->GetDefinition(Cost.Item)) return Fail(TEXT("配方材料配置无效"));
            int64 Need=int64(IngredientCount(Cost.Count))*Order.Quantity;
            TArray<int32> Candidates;
            for(int32 I=0;I<Q.Items.Num();++I)
                if(Q.Items[I].ItemID==Cost.Item && Q.Items[I].StackCount>0) Candidates.Add(I);
            Candidates.Sort([&](int32 A,int32 B){
                const auto& L=Q.Items[A];const auto& R=Q.Items[B];
                if(L.StackCount!=R.StackCount) return L.StackCount<R.StackCount;
                return L.GridY!=R.GridY ? L.GridY<R.GridY : L.GridX<R.GridX;
            });
            for(int32 I:Candidates)
            {
                auto& Stack=Q.Items[I];
                const int32 Take=FMath::Min<int64>(Need,Stack.StackCount);
                Q.Consumed.FindOrAdd(Stack.UID)+=Take;
                Stack.StackCount-=Take;
                Need-=Take;
                if(!Need) break;
            }
~~~

Candidates 只装 Q.Items 的下标，不复制物品也不重排仓库。排序比较器里的 A、B 是两个下标；先比 StackCount，再比 GridY、GridX，得到“先清小摞，同数量按位置”的确定顺序。auto& Stack 的 & 很关键：修改的是报价副本里的那一摞；写成 auto Stack 只会改一个临时拷贝。

以两摞 [2,6] 做一把剑，Need 的变化是 5→3→0。Take 同时受 Need 和现有数量限制；Consumed.FindOrAdd 通过 UID 记录“从哪摞扣了多少”。此时只减数量，不立刻 RemoveAt，因为 Candidates 里还存着旧下标。全部材料处理完才统一清掉空摞，再用临时网格试放成品。

### 源码拆解 · 确认不是直接应用预览：如何拦住过期订单

**本段变量：** Displayed 是界面上次展示的报价；Actual 是按当前仓库重算的报价；Issue 非空表示交易不能执行；Added、Consumed 分别记录增加和消耗；Next 是准备写盘的完整档案，Warehouse 是运行时仓库组件。

源码：[Quests/CampCommerce.cpp，第 116 行](Source/wangyi/Private/Quests/CampCommerce.cpp#L116)。

~~~cpp
bool URuinsQuests::ConfirmCamp(const FCampOrder& Order,const FCampQuote& Displayed)
{
    const FCampQuote Actual=QuoteCamp(Order);
    if(!Actual.Issue.IsEmpty()){Error=Actual.Issue;return false;}
    if(!Displayed.Issue.IsEmpty() || Actual.Credits!=Displayed.Credits || !SameItems(Actual.Items,Displayed.Items)
       || !Actual.Consumed.OrderIndependentCompareEqual(Displayed.Consumed) || !Actual.Added.OrderIndependentCompareEqual(Displayed.Added))
    {Error=TEXT("仓库或报价已变化，请查看新预览再确认");return false;}
    auto* Next=DuplicateObject(State.Get(),this);
    Next->Credits=Actual.Credits;
    Next->WarehouseItems=Actual.Items;
    if(!Commit(Next)) return false;
    Warehouse->LoadContents(Actual.Items);
    return true;
~~~

Actual 是点击确认这一刻重新算的；Displayed 是玩家刚才看到的。先看新报价自身能否成立，再比真实结算结果：Credits 比余额，SameItems 逐项比物品结构，两个 TMap 按键值比较，不要求遍历顺序相同。只比总数量不够：两笔交易都扣 5 个，但可能扣的是完全不同的摞。

用断点验证：先停在 QuoteCamp 的 return 看预览，再停在 ConfirmCamp 第一行看两份报价。成功路径中先 SaveGameToSlot，再 LoadContents；前者失败时不会执行后者。这一段同时服务买、卖、合成，三者不同的是构造 Actual 的规则。

### 本功能的函数实现

#### AQuestHubMode::OpenCommerce
根据 Action 选合成台或商店界面类，取得子系统并打开面板。[定位到实现](Source/wangyi/Private/Quests/CampCommerceView.cpp#L9)

~~~text
Action=Craft → 合成 WBP
Buy / Sell 所属商店 → 商店 WBP → 用当前档案打开面板。
~~~

- 第 7 行 · `ReturnToHouse` · 移除当前面板并还原角色操作。
- 第 14 行 · `SetInputMode` · 切换后续输入由界面还是游戏接收。

<details><summary>展开 C++ 实现</summary>

```cpp
void AQuestHubMode::OpenCommerce(ECampAction Action)
{
    auto* View=GetWorld()->GetGameViewport();
    if(!View)return;
    const TCHAR* Path=Action==ECampAction::Craft?TEXT("/Game/界面/营地/WBP_合成台.WBP_合成台_C"):TEXT("/Game/界面/营地/WBP_商店.WBP_商店_C");
    auto* Screen=CreateWidget<UCampCommerceScreen>(GetGameInstance(),LoadClass<UCampCommerceScreen>(nullptr,Path));
    if(!Screen){Notice=TEXT("营地界面加载失败");ReturnToHouse();return;}
    auto Body=Screen->TakeWidget();
    Screen->Open(GetGameInstance()->GetSubsystem<URuinsQuests>(),Action,FSimpleDelegate::CreateUObject(this,&AQuestHubMode::ReturnToHouse));
    if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
    Board=SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(960).HeightOverride(640)[Body]];
    View->AddViewportWidgetContent(Board.ToSharedRef(),30);
    if (auto* PC=GetWorld()->GetFirstPlayerController()){
        FInputModeUIOnly Input;Input.SetWidgetToFocus(Body);PC->SetInputMode(Input);PC->bShowMouseCursor=true;
    }
}
```

</details>

#### SameItems
比较两组库存记录以发现确认前的变动。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L7)

~~~text
两数组长度 2 与 3 → 立即 false
同长 → 按下标逐项比较结构字段 → 任一位置不同即 false。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool SameItems(const TArray<FInventoryItem>& A,const TArray<FInventoryItem>& B)
{
    if(A.Num()!=B.Num()) return false;
    for(int32 Index=0;Index<A.Num();++Index)
        if(!FInventoryItem::StaticStruct()->CompareScriptStruct(&A[Index],&B[Index],0)) return false;
    return true;
}
```

</details>

#### URuinsQuests::QuoteCamp
按订单在副本模拟扣料、付款或回收，再模拟产物放置。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L16)

订单 → 复制余额与库存 → 分支模拟付款 / 扣材料 / 回收 → 清空零数量堆叠 → 试放新增物 → 返回 Q。

~~~text
做一把短剑       UID 12      UID 19      Need       产物
真实仓库           2           6           —          —
报价副本起点       2           6           5          —
先扣小摞           0           6           3          —
再扣一摞           0           3           0          —
移除空摞           —           3           0       试放 1 把

                 ┌─ 找到连续占格 → Q.Items 含剑，返回有效报价
临时背包试放 ────┤
                 └─ 无合法占格   → Q.Issue 提示空间不足
到这里真实仓库依然是 2 和 6；确认发生在另一次按钮事件。
~~~

- 第 5 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 9 行 · `GetGridItems` · 返回网格物品数组。
- 第 14 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 21 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 22 行 · `IngredientCount` · 按合成台等级折减每份耗料且设置下限。
- 第 52 行 · `FindByPredicate` · 用谓词逐项匹配，返回首个匹配项或空指针。
- 第 54 行 · `UnitSalePrice` · 按商店等级计算单件回收价。
- 第 71 行 · `GetItemMaxStack` · 查询堆叠上限。
- 第 86 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。
- 第 90 行 · `AddItemAuto` · 构造试放实例，找空位并加入网格。
- 第 92 行 · `GetItemSize` · 从定义取得物品基础宽高。

<details><summary>展开 C++ 实现</summary>

```cpp
FCampQuote URuinsQuests::QuoteCamp(const FCampOrder& Order) const
{
    FCampQuote Q;
    auto Fail=[&](FString Reason){Q.Issue=MoveTemp(Reason);return Q;};
    if(!Hub() || !Warehouse || !State) return Fail(TEXT("请返回营地"));
    if(Order.Quantity<1 || Order.Quantity>99) return Fail(TEXT("每次可选 1 至 99 份"));
    const auto* Catalog=GetDefault<UCampCommerceSettings>();
    Q.Credits=State->Credits;
    Q.Items=Warehouse->GetGridItems();
    FName Product;
    int64 Output=Order.Quantity;
    if(Order.Action==ECampAction::Craft)
    {
        if(!Catalog->Recipes.IsValidIndex(Order.Index)) return Fail(TEXT("请选择配方"));
        const auto& Recipe=Catalog->Recipes[Order.Index];
        Product=Recipe.Product;
        if(Recipe.Yield<1 || Recipe.Materials.IsEmpty()) return Fail(TEXT("配方缺少有效的产量或材料"));
        Output*=Recipe.Yield;
        for(const auto& Cost:Recipe.Materials)
        {
            if(Cost.Count<1 || !Warehouse->GetDefinition(Cost.Item)) return Fail(TEXT("配方材料配置无效"));
            int64 Need=int64(IngredientCount(Cost.Count))*Order.Quantity;
            TArray<int32> Candidates;
            for(int32 I=0;I<Q.Items.Num();++I)
                if(Q.Items[I].ItemID==Cost.Item && Q.Items[I].StackCount>0) Candidates.Add(I);
            Candidates.Sort([&](int32 A,int32 B){
                const auto& L=Q.Items[A];const auto& R=Q.Items[B];
                if(L.StackCount!=R.StackCount) return L.StackCount<R.StackCount;
                return L.GridY!=R.GridY ? L.GridY<R.GridY : L.GridX<R.GridX;
            });
            for(int32 I:Candidates)
            {
                auto& Stack=Q.Items[I];
                const int32 Take=FMath::Min<int64>(Need,Stack.StackCount);
                Q.Consumed.FindOrAdd(Stack.UID)+=Take;
                Stack.StackCount-=Take;
                Need-=Take;
                if(!Need) break;
            }
            if(Need) return Fail(FString::Printf(TEXT("材料不足：%s 还差 %lld"),*Cost.Item.ToString(),Need));
        }
    }
    else
    {
        if(!Catalog->Prices.IsValidIndex(Order.Index)) return Fail(TEXT("请选择商品"));
        const auto& Price=Catalog->Prices[Order.Index];
        if(Price.bSellOnly && Order.Action==ECampAction::Buy)return Fail(TEXT("仅回收"));
        Product=Price.Item;
        if(Price.Buy<1 || Price.Sell<1 || !Warehouse->GetDefinition(Product)) return Fail(TEXT("商品配置无效"));
        if(Order.Action==ECampAction::Sell)
        {
            auto* Stack=Q.Items.FindByPredicate([&](const auto& I){return I.UID==Order.UID && I.ItemID==Product;});
            if(!Stack || Stack->StackCount<Order.Quantity) return Fail(TEXT("选中堆叠的数量不足"));
            const int64 Balance=int64(Q.Credits)+int64(UnitSalePrice(Price.Sell))*Order.Quantity;
            if(Balance>MAX_int32) return Fail(TEXT("余额达到上限"));
            Q.Credits=Balance;
            Stack->StackCount-=Order.Quantity;
            Q.Consumed.Add(Order.UID,Order.Quantity);
            Output=0;
        }
        else
        {
            const int64 Total=int64(Price.Buy)*Order.Quantity;
            if(Total>Q.Credits) return Fail(TEXT("委托币不足"));
            Q.Credits-=Total;
        }
    }
    Q.Items.RemoveAll([](const auto& I){return I.StackCount==0;});
    if(!Output) return Q;
    if(!Warehouse->GetDefinition(Product)) return Fail(TEXT("找不到产物的物品定义"));
    const int32 Limit=FMath::Max(1,Warehouse->GetItemMaxStack(Product));
    for(auto& Stack:Q.Items)
    {
        if(Stack.ItemID!=Product || Stack.StackCount>=Limit) continue;
        const int32 Add=FMath::Min<int64>(Output,Limit-Stack.StackCount);
        Q.Added.Add(Stack.UID,Add);
        Stack.StackCount+=Add;
        Output-=Add;
        if(!Output) return Q;
    }
    auto* Grid=NewObject<UInventoryComponent>();
    Grid->ItemTable=Warehouse->ItemTable;
    Grid->GridWidth=Warehouse->GridWidth;
    Grid->GridHeight=Warehouse->GridHeight;
    Grid->ReserveItemUIDsBelow(Warehouse->GetNextItemUID());
    Grid->LoadContents(Q.Items);
    while(Output>0)
    {
        const int32 Stack=FMath::Min<int64>(Limit,Output);
        const int32 UID=Grid->AddItemAuto(Product,Stack);
        if(UID==INDEX_NONE) {
            int W,H;Warehouse->GetItemSize(Product,W,H);
            return Fail(FString::Printf(TEXT("仓库空间不足，需要连续 %d×%d 格，可旋转"),W,H));
        }
        Q.Added.Add(UID,Stack);
        Output-=Stack;
    }
    Q.Items=Grid->GetGridItems();
    return Q;
}
```

</details>

#### URuinsQuests::ConfirmCamp
以同一订单重算报价，逐项对比，保存后才更新仓库组件。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L117)

Displayed 与重算 Actual → 比余额、库存、扣减和新增 → 一致才写盘 → 成功后仓库组件加载 Actual.Items。

~~~text
玩家看到的 Displayed       点击后重算的 Actual        确认
扣 UID 12 × 2             扣 UID 19 × 2             ✗
同余额、同产物             扣料来源改变              要求重看报价

两份报价逐项一致
        │
        ▼
      Commit ──失败──► 返回 false，仓库组件未切换
        │成功
        ▼
Warehouse.LoadContents(Actual.Items)
~~~

- 第 3 行 · `QuoteCamp` · 按订单在副本模拟扣料、付款或回收，再模拟产物放置。
- 第 5 行 · `SameItems` · 比较两组库存记录以发现确认前的变动。
- 第 8 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 11 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。
- 第 12 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。

**代入一次执行。** Displayed 是用户刚看过的报价，Actual 是按此刻库存重算的报价。除了余额，还比较最终摆放、Consumed 和 Added。即使花的钱一样，只要改成扣另一摞，仍要求玩家重新确认。成功路径先 Commit，随后才 LoadContents；后者负责更新已经打开的仓库组件。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::ConfirmCamp(const FCampOrder& Order,const FCampQuote& Displayed)
{
    const FCampQuote Actual=QuoteCamp(Order);
    if(!Actual.Issue.IsEmpty()){Error=Actual.Issue;return false;}
    if(!Displayed.Issue.IsEmpty() || Actual.Credits!=Displayed.Credits || !SameItems(Actual.Items,Displayed.Items)
       || !Actual.Consumed.OrderIndependentCompareEqual(Displayed.Consumed) || !Actual.Added.OrderIndependentCompareEqual(Displayed.Added))
    {Error=TEXT("仓库或报价已变化，请查看新预览再确认");return false;}
    auto* Next=DuplicateObject(State.Get(),this);
    Next->Credits=Actual.Credits;
    Next->WarehouseItems=Actual.Items;
    if(!Commit(Next)) return false;
    Warehouse->LoadContents(Actual.Items);
    return true;
}
```

</details>

#### URuinsQuests::IngredientCount
按合成台等级折减每份耗料且设置下限。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L146)

~~~text
基础 5 × 单份 → 等级 3 减 2 → 每份 3
两份由调用方乘 2 得 6。最低用量为 1。
~~~


**代入一次执行。** 假设 Base=5，合成台 3 级。先算单份 5−(3−1)=3；QuoteCamp 再乘份数。若基础用量只有 1，Max 会将结果托在 1，所以升级后仍须支付这种材料。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 URuinsQuests::IngredientCount(int32 Base) const
{
    return FMath::Max(1, Base-(State->CraftLevel-1));
}
```

</details>

#### UCampCommerceEntry::NativeOnInitialized
绑定条目按钮到选择回调。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L12)

~~~text
目录行按钮 → 绑定 Choose → 用户点击时才执行该行的选择委托。
~~~

- 第 4 行 · `AddDynamic` · 登记事件接收函数，实际执行发生在事件触发时。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceEntry::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    EntryButton->OnClicked.AddDynamic(this,&UCampCommerceEntry::Choose);
}
```

</details>

#### UCampCommerceEntry::Display
给列表条目填入展示文字。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L17)

~~~text
Delta>0 → 新增标记
Delta<0 → 消耗标记
Delta=0 → 两种标记都收起，保留名称。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceEntry::Display(const FString& Label,int32 Delta)
{
    EntryText->SetText(FText::FromString(Label));
    if(AddedMark)AddedMark->SetVisibility(Delta>0?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
    if(SpentMark)SpentMark->SetVisibility(Delta<0?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
}
```

</details>

#### UCampCommerceScreen::NativeOnInitialized
绑定确认、模式切换、数量和升级等事件。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L23)

~~~text
按钮与数量输入框 → 各自绑定回调
数值输入限制 1 至 99 → 后续改数量触发重新报价。
~~~

- 第 4 行 · `AddDynamic` · 登记事件接收函数，实际执行发生在事件触发时。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if(auto* UpgradeButton=Cast<UButton>(GetWidgetFromName(TEXT("UpgradeButton")))) UpgradeButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::Upgrade);
    CloseButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::Back);
    ConfirmButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::Confirm);
    PreviewButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::PreviewLayout);
    SmallerButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::UseSmaller);
    if(ModeButton)ModeButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::SwitchMode);
    QuantityInput->SetMinValue(1);QuantityInput->SetMaxValue(99);
    QuantityInput->SetMinSliderValue(1);QuantityInput->SetMaxSliderValue(99);
    QuantityInput->SetDelta(1);QuantityInput->SetMaxFractionalDigits(0);
    QuantityInput->OnValueChanged.AddDynamic(this,&UCampCommerceScreen::ChangeQuantity);
}
```

</details>

#### UCampCommerceScreen::Open
初始化商店或合成台的上下文及模式。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L37)

~~~text
档案 + Action + 返回回调 → 保存上下文 → ChangeMode 构建对应目录。
~~~

- 第 3 行 · `ChangeMode` · 按操作模式重建商品、配方或可卖堆叠目录。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::Open(URuinsQuests* InProfile,ECampAction Action,FSimpleDelegate Return)
{
    Profile=InProfile;ReturnAction=Return;ChangeMode(Action);
}
```

</details>

#### UCampCommerceScreen::NameFor
将物品 ID 转成可读名称。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L41)

~~~text
物品 ID → 查显示名 → 组装给目录和报价使用的文字。
~~~

- 第 3 行 · `GetDefinition` · 按 ItemID 查询数据表定义。

<details><summary>展开 C++ 实现</summary>

```cpp
FString UCampCommerceScreen::NameFor(FName ID)const
{
    const auto* D=Profile->Warehouse->GetDefinition(ID);
    return D && !D->DisplayName.IsEmpty()?D->DisplayName.ToString():ID.ToString();
}
```

</details>

#### UCampCommerceScreen::ChangeMode
按操作模式重建商品、配方或可卖堆叠目录。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L46)

~~~text
制作 → 配方行
购买 → 商品行
出售 → 仓库中的具体摞 → 各行绑定下一次 Select 的参数。
~~~

- 第 14 行 · `NameFor` · 将物品 ID 转成可读名称。
- 第 16 行 · `Display` · 给列表条目填入展示文字。
- 第 23 行 · `GetGridItems` · 返回网格物品数组。
- 第 28 行 · `UnitSalePrice` · 按商店等级计算单件回收价。
- 第 38 行 · `UpdateQuote` · 获取新报价，更新按钮、提示和可行数量。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::ChangeMode(ECampAction Action)
{
    Order={};Order.Action=Action;After=Action!=ECampAction::Sell;
    const auto* Settings=GetDefault<UCampCommerceSettings>();
    CatalogList->ClearChildren();
    const bool Craft=Action==ECampAction::Craft;
    if(Action!=ECampAction::Sell){
        int32 Count=Craft?Settings->Recipes.Num():Settings->Prices.Num();
        for(int32 I=0;I<Count;++I){
            if(!Craft && Settings->Prices[I].bSellOnly)continue;
            if(Order.Index==INDEX_NONE)Order.Index=I;
            auto* Entry=CreateWidget<UCampCommerceEntry>(this,ListEntryClass);
            if(!Entry)continue;
            FString Label=Craft?FString::Printf(TEXT("%s × %d"),*NameFor(Settings->Recipes[I].Product),Settings->Recipes[I].Yield)
                              :FString::Printf(TEXT("%s   %d 币"),*NameFor(Settings->Prices[I].Item),Settings->Prices[I].Buy);
            Entry->Display(Label);
            Entry->SelectAction=FSimpleDelegate::CreateUObject(this,&UCampCommerceScreen::Select,I,int32(INDEX_NONE));
            CatalogList->AddChildToVerticalBox(Entry);
        }

    }
    else {
        for(const auto& Stack:Profile->Warehouse->GetGridItems()){
            int32 I=Settings->Prices.IndexOfByPredicate([&](const FCampPrice& P){return P.Item==Stack.ItemID;});
            if(I==INDEX_NONE)continue;
            auto* Entry=CreateWidget<UCampCommerceEntry>(this,ListEntryClass);
            if(!Entry)continue;
            Entry->Display(FString::Printf(TEXT("%s ×%d · %d 币/个"),*NameFor(Stack.ItemID),Stack.StackCount,Profile->UnitSalePrice(Settings->Prices[I].Sell)));
            Entry->SelectAction=FSimpleDelegate::CreateUObject(this,&UCampCommerceScreen::Select,I,Stack.UID);
            CatalogList->AddChildToVerticalBox(Entry);
        }
    }
    if(auto* Heading=Cast<UTextBlock>(GetWidgetFromName(TEXT("CatalogHeading"))))
        Heading->SetText(FText::FromString(Craft?TEXT("配方"):Action==ECampAction::Sell?TEXT("可出售的堆叠"):TEXT("可购买商品")));
    if(ModeText)ModeText->SetText(FText::FromString(Action==ECampAction::Sell?TEXT("切换到购买"):TEXT("切换到出售")));
    ConfirmText->SetText(FText::FromString(Craft?TEXT("确认合成"):After?TEXT("确认购买"):TEXT("确认出售")));
    NoticeText->SetText(FText::GetEmpty());
    QuantityInput->SetValue(1);UpdateQuote();
}
```

</details>

#### UCampCommerceScreen::Select
记录目录下标和实例 UID，把数量重置为一后报价。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L85)

~~~text
点残片摞 UID=19 → Order 记录 Index、19，Quantity 重置为 1 → UpdateQuote。
~~~

- 第 5 行 · `UpdateQuote` · 获取新报价，更新按钮、提示和可行数量。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::Select(int32 Index,int32 UID)
{
    Order.Index=Index;Order.UID=UID;Order.Quantity=1;
    NoticeText->SetText(Index==INDEX_NONE?FText::FromString(TEXT("商店不回收此物品")):FText::GetEmpty());
    QuantityInput->SetValue(1);UpdateQuote();
}
```

</details>

#### UCampCommerceScreen::ChangeQuantity
限制数量范围并重新计算报价。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L91)

~~~text
数值输入 → 取整并限制 1～99 → 新订单数量 → 刷新报价。
~~~

- 第 3 行 · `Clamp` · 将值限制在给定上下限内。
- 第 5 行 · `UpdateQuote` · 获取新报价，更新按钮、提示和可行数量。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::ChangeQuantity(float Value)
{
    int32 N=FMath::Clamp(FMath::RoundToInt(Value),1,99);
    if(!Profile || N==Order.Quantity)return;
    Order.Quantity=N;NoticeText->SetText(FText::GetEmpty());UpdateQuote();
}
```

</details>

#### UCampCommerceScreen::UseSmaller
改用预览建议的可成交数量。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L97)

~~~text
请求 5 份但 Available=2 → 将输入改为 2 → ChangeQuantity
Available=0 → 无操作。
~~~

- 第 3 行 · `ChangeQuantity` · 限制数量范围并重新计算报价。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::UseSmaller()
{
    if(Available>0){QuantityInput->SetValue(Available);ChangeQuantity(Available);}
}
```

</details>

#### UCampCommerceScreen::PreviewLayout
切换 After，重新报价并在成交前和成交后的仓库布局之间切换。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L102)

~~~text
After=false → 点击 → true → 重报并展示成交后布局
再点一次 → false。
~~~

- 第 1 行 · `UpdateQuote` · 获取新报价，更新按钮、提示和可行数量。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::PreviewLayout(){After=!After;UpdateQuote();}
```

</details>

#### UCampCommerceScreen::Confirm
提交显示中的报价并刷新结果，出售后重新列货。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L103)

~~~text
ConfirmCamp 返回 true → 显示已结算，出售时重建出售目录
false → 显示 Error
两条路径最后都更新报价。
~~~

- 第 3 行 · `ConfirmCamp` · 以同一订单重算报价，逐项对比，保存后才更新仓库组件。
- 第 4 行 · `ChangeMode` · 按操作模式重建商品、配方或可卖堆叠目录。
- 第 6 行 · `UpdateQuote` · 获取新报价，更新按钮、提示和可行数量。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::Confirm()
{
    const bool Saved=Profile->ConfirmCamp(Order,Quote);
    if(Saved && Order.Action==ECampAction::Sell)ChangeMode(ECampAction::Sell);
    NoticeText->SetText(FText::FromString(Saved?TEXT("已结算并保存"):Profile->Error));
    UpdateQuote();
}
```

</details>

#### UCampCommerceScreen::UpdateQuote
获取新报价，更新按钮、提示和可行数量。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L116)

~~~text
取设施等级和需求 → QuoteCamp → 报价无效时尝试较小数量 → 更新详情、按钮和仓库预览。
~~~

- 第 4 行 · `UpgradeLabel` · 把等级、费用和升级效果组织成文字。
- 第 5 行 · `FacilityLevel` · 按设施枚举取得对应等级。
- 第 5 行 · `UpgradeRequirements` · 读取下一级材料表，对照仓库持有数生成提示。
- 第 6 行 · `QuoteCamp` · 按订单在副本模拟扣料、付款或回收，再模拟产物放置。
- 第 9 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 11 行 · `NameFor` · 将物品 ID 转成可读名称。
- 第 12 行 · `IngredientCount` · 按合成台等级折减每份耗料且设置下限。
- 第 15 行 · `UnitSalePrice` · 按商店等级计算单件回收价。
- 第 30 行 · `PaintGrid` · 把仓库物品和预览占格画进界面。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::UpdateQuote()
{
    auto Facility=Order.Action==ECampAction::Craft?ECampFacility::Craft:ECampFacility::Shop;
    if(auto* Label=Cast<UTextBlock>(GetWidgetFromName(TEXT("UpgradeText"))))Label->SetText(FText::FromString(Profile->UpgradeLabel(Facility)));
    if(auto* Button=Cast<UButton>(GetWidgetFromName(TEXT("UpgradeButton")))){Button->SetIsEnabled(Profile->FacilityLevel(Facility)<3); Button->SetToolTipText(FText::FromString(Profile->UpgradeRequirements(Facility)));}
    Quote=Profile->QuoteCamp(Order);
    const auto* Settings=GetDefault<UCampCommerceSettings>();
    FString Detail;
    if(Order.Action==ECampAction::Craft && Settings->Recipes.IsValidIndex(Order.Index)){
        const auto& R=Settings->Recipes[Order.Index];
        Detail=TEXT("制作：")+NameFor(R.Product);
        for(const auto& Cost:R.Materials)Detail+=FString::Printf(TEXT("\n%s × %lld"),*NameFor(Cost.Item),int64(Profile->IngredientCount(Cost.Count))*Order.Quantity);
    }else if(Settings->Prices.IsValidIndex(Order.Index) && Order.Action!=ECampAction::Craft){
        const auto& P=Settings->Prices[Order.Index];bool Sell=Order.Action==ECampAction::Sell;
        Detail=FString::Printf(TEXT("%s %s  ·  %lld 委托币"),Sell?TEXT("出售"):TEXT("购买"),*NameFor(P.Item),int64(Sell?Profile->UnitSalePrice(P.Sell):P.Buy)*Order.Quantity);
    }else if(Order.Action==ECampAction::Sell)Detail=TEXT("请在仓库现状中点选要出售的物品。");
    DetailText->SetText(FText::FromString(Detail));
    WalletText->SetText(FText::FromString(FString::Printf(TEXT("委托币  %d"),Profile->State->Credits)));
    const bool Valid=Quote.Issue.IsEmpty(),Preview=Valid && After;
    StatusText->SetText(FText::FromString(Valid?FString::Printf(TEXT("结算后余额：%d"),Quote.Credits):Quote.Issue));
    LayoutText->SetText(FText::FromString(Preview?TEXT("结算后布局 · 绿色标出入库位置"):TEXT("仓库现状 · 橙色标出扣除位置")));
    ConfirmButton->SetIsEnabled(Valid);PreviewButton->SetIsEnabled(Valid);
    Available=0;
    if(!Valid){
        FCampOrder Smaller=Order;
        while(--Smaller.Quantity>0)if(Profile->QuoteCamp(Smaller).Issue.IsEmpty()){Available=Smaller.Quantity;break;}
    }
    SmallerButton->SetVisibility(Available?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(Available)SmallerText->SetText(FText::FromString(FString::Printf(TEXT("改为可完成的 %d 份"),Available)));
    PaintGrid(Preview);
}
```

</details>

#### UCampCommerceScreen::PaintGrid
把仓库物品和预览占格画进界面。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L147)

~~~text
仓库格尺寸 + 当前/预计库存 → 计算物品覆盖区域 → 在格子区显示堆叠及变动。
~~~

- 第 4 行 · `Size` · 将行列数换成区域像素尺寸。
- 第 12 行 · `GetGridItems` · 返回网格物品数组。
- 第 16 行 · `GetItemSize` · 从定义取得物品基础宽高。
- 第 25 行 · `NameFor` · 将物品 ID 转成可读名称。
- 第 28 行 · `Display` · 给列表条目填入展示文字。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::PaintGrid(bool Preview)
{
    auto* Bag=Profile->Warehouse.Get();
    const FIntPoint Size(Bag->GridWidth,Bag->GridHeight);
    if(Size!=GridSize){
        WarehouseGrid->ClearChildren();ItemWidgets.Reset();GridSize=Size;
        for(int Y=0;Y<Size.Y;++Y)for(int X=0;X<Size.X;++X)
            if(auto* Cell=CreateWidget<UUserWidget>(this,EmptyCellClass))WarehouseGrid->AddChildToGrid(Cell,Y,X);
    }
    for(auto Weak:ItemWidgets)if(auto* W=Weak.Get())W->RemoveFromParent();
    ItemWidgets.Reset();
    const auto Items=Preview?Quote.Items:Bag->GetGridItems();
    const auto& Prices=GetDefault<UCampCommerceSettings>()->Prices;
    for(const auto& I:Items){
        auto* Entry=CreateWidget<UCampCommerceEntry>(this,WarehouseItemClass);if(!Entry)continue;
        int W,H;Bag->GetItemSize(I.ItemID,W,H);if(I.bRotated)Swap(W,H);
        // Empty cell templates determine track sizes; long item names must not widen individual columns.
        auto* Footprint=NewObject<USizeBox>(this);
        Footprint->SetWidthOverride(0);Footprint->SetHeightOverride(0);
        Footprint->SetClipping(EWidgetClipping::ClipToBounds);
        Footprint->AddChild(Entry);
        auto* GridSlot=WarehouseGrid->AddChildToGrid(Footprint,I.GridY,I.GridX);
        GridSlot->SetLayer(1);GridSlot->SetColumnSpan(W);GridSlot->SetRowSpan(H);
        int32 Delta=Quote.Issue.IsEmpty()?(Preview?Quote.Added.FindRef(I.UID):-Quote.Consumed.FindRef(I.UID)):0;
        FString Label=FString::Printf(TEXT("%s ×%d"),*NameFor(I.ItemID),I.StackCount);
        if(Delta)Label+=FString::Printf(TEXT(" (%+d)"),Delta);
        Entry->SetToolTipText(FText::FromString(Label));
        Entry->Display(Label,Delta);
        if(Order.Action==ECampAction::Sell && !Preview){
            int32 Index=Prices.IndexOfByPredicate([&](const auto& P){return P.Item==I.ItemID;});
            Entry->SelectAction=FSimpleDelegate::CreateUObject(this,&UCampCommerceScreen::Select,Index,I.UID);
        }
        ItemWidgets.Add(Footprint);
    }
}
```

</details>

#### Choose
商品行触发带有目录位置的选择委托。[定位到实现](Source/wangyi/Public/UI/CampCommerceScreen.h#L26)

~~~text
点击某行 → 执行该行已绑定的 SelectAction → 把创建该行时确定的目录项交回界面。
~~~

- 第 1 行 · `ExecuteIfBound` · 仅在宿主已绑定回调时触发操作。

<details><summary>展开 C++ 实现</summary>

```cpp
UFUNCTION() void Choose(){SelectAction.ExecuteIfBound();}
```

</details>

#### Back
执行返回委托，将界面控制交回宿主。[定位到实现](Source/wangyi/Public/UI/CampCommerceScreen.h#L70)

~~~text
返回按钮 → ReturnAction 已绑定？是 → 执行宿主提供的返回动作
否 → 结束。
~~~

- 第 1 行 · `ExecuteIfBound` · 仅在宿主已绑定回调时触发操作。

<details><summary>展开 C++ 实现</summary>

```cpp
UFUNCTION() void Back(){ReturnAction.ExecuteIfBound();}
```

</details>

### 排查与测试

总空格够但制作失败时，观察扣料后的模拟网格，检查剩余连续矩形能否容纳每一份产物。 [查看项目测试](Source/wangyi/Private/Tests/CampCommerceTests.cpp)

### 实机核对

用五个残片预览一把短剑。确认前改变仓库占位，检查系统是否要求重新报价，以及失败时材料数量是否保持原值。

<a id="feature-4"></a>

## 4. 商店购买与出售

### 设计思路与实现选择

购买时玩家选的是商品种类，出售时玩家选的是仓库里具体的一摞。两种操作都改变钱包和仓库，可以复用同一套报价、复核、提交；但订单必须能表达这两种不同的选择。

~~~text
购买：Index → Prices → 单价 × 数量      出售：Index → ItemID + UID → 唯一堆叠
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | FCampPrice 保存商品与买卖价格；FCampOrder 保存 Action、Index、UID、Quantity。Index 定位目录条目；UID 只在来源容器中标识实例。余额与预计库存一起进入 FCampQuote。 |
| 算法如何运行 | 购买先查商品和余额，再模拟整单放置。出售用谓词同时匹配 UID 与 ItemID，且要求这一摞足量。总价用 int64 运算，确认时重新报价，提交成功才更新实际仓库。 |

两摞同名残片分别有 2 和 6 个。选中第一摞卖 3 个会失败，即使总共有 8 个；这保留了玩家点选某一摞的意图。 [对应源码](Source/wangyi/Private/Quests/CampCommerce.cpp)

~~~mermaid
flowchart TD
 S["Select<br/>买记录目录 Index，卖还记录货摞 UID"] --> U["UpdateQuote<br/>把当前 Order 送去估价"]
 U --> Q["QuoteCamp<br/>复制库存与余额，按 Action 分支"]
 Q -->|Buy| B{"余额够且商品能放下？"}
 Q -->|Sell| C{"UID 和 ItemID 同时匹配<br/>且该摞数量足够？"}
 B -->|是| X["报价副本：扣币、加入商品"]
 C -->|是| Y["报价副本：减该摞、增加回收款"]
 B -->|否| F["返回 Issue，钱包和仓库维持原值"]
 C -->|否| F
 X -.玩家确认.-> T["Confirm → ConfirmCamp<br/>重新报价并核对，再提交"]
 Y -.玩家确认.-> T
~~~

商店收到购买或出售请求后，用 QuoteCamp 预演结算。确认按钮将订单和当时显示的报价交给 ConfirmCamp 复算。两种订单的输入和校验如下。

| 操作 | 举例（一级商店） | 实际检查顺序 |
|---|---|---|
| 买短剑 | 余额 65，Buy=50，买 1 把，预览剩 15 | 从 Prices[Index] 确定商品，验证价格、物品定义，计算总价；余额不足先返回。余额足只是在 Q 上减钱，再模拟仓库放置。没空间不会扣真实余额。 |
| 卖部分残片 | 选 UID 19 的 6 个，卖 2 个，Sell=4，收入 8 | 必须同时匹配 UID **和**商品 ItemID，且选中的那摞至少有 2 个。成功只把这一摞改成 4 个，其他残片不动。卖完才清除空摞。 |
| 选中的摞数量不足 | UID 19 只有 1 个，旁边另一摞有 20 个，仍请求卖 2 个 | 直接拒绝，不去另一摞补足；这点与合成材料可跨多摞扣除不同。 |

买卖金额先用 int64 计算；出售后的余额超出 int32 上限会失败。确认前的余额和数量都是预览，真正结算仍走 ConfirmCamp。委托币对应 State->Credits；不要把局内 AddGold 当成这个钱包的交易入口。

### 源码拆解 · 卖一摞的一部分：谓词如何锁定具体物品

**本段变量：** Price 是选中的价格配置；Product 是商品的物品 ID；Stack 是在模拟仓库中找到的指定实例；Balance 是卖出后的拟定余额；Total 是买入总价；Output 是待放进仓库的件数，卖出时为 0。

源码：[Quests/CampCommerce.cpp，第 59 行](Source/wangyi/Private/Quests/CampCommerce.cpp#L59)。

~~~cpp
    {
        if(!Catalog->Prices.IsValidIndex(Order.Index)) return Fail(TEXT("请选择商品"));
        const auto& Price=Catalog->Prices[Order.Index];
        Product=Price.Item;
        if(Price.Buy<1 || Price.Sell<1 || !Warehouse->GetDefinition(Product)) return Fail(TEXT("商品配置无效"));
        if(Order.Action==ECampAction::Sell)
        {
            auto* Stack=Q.Items.FindByPredicate([&](const auto& I){return I.UID==Order.UID && I.ItemID==Product;});
            if(!Stack || Stack->StackCount<Order.Quantity) return Fail(TEXT("选中堆叠的数量不足"));
            const int64 Balance=int64(Q.Credits)+int64(UnitSalePrice(Price.Sell))*Order.Quantity;
            if(Balance>MAX_int32) return Fail(TEXT("余额达到上限"));
            Q.Credits=Balance;
            Stack->StackCount-=Order.Quantity;
            Q.Consumed.Add(Order.UID,Order.Quantity);
            Output=0;
        }
        else
        {
            const int64 Total=int64(Price.Buy)*Order.Quantity;
~~~

FindByPredicate 的 lambda 必须同时命中实例 UID 和商品 ItemID。比如另一摞残片数量足够，但 UID 不等，它不会被拿来顶替。找到的 Stack 是指向 Q.Items 内元素的指针，所以 Stack->StackCount -= Quantity 仍只修改报价。售出时 Output=0 告诉后续逻辑不用再找格子放商品；买入分支才会保留待放置产量。金额中先转 int64 再乘数量，是为避免还没检查余额就已在较窄整数类型中溢出。

### 本功能的函数实现

#### URuinsQuests::UnitSalePrice
按商店等级计算单件回收价。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L140)

~~~text
基础回收价 4 → 2 级加 10% 得 4.4 → 单件向上取整为 5 → 卖两件得到 10。
~~~


**代入一次执行。** 设基础回收价 Base=4，商店 2 级。单价先乘 110 得 440，加 99 再作整数除法，539 / 100 得 5。加 99 实现向上取整。卖两件时交易函数用这个单价乘 2，因此收入 10。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 URuinsQuests::UnitSalePrice(int32 Base) const
{
    // Round the upgraded price up so low-value salvage also benefits.
    return FMath::Min<int64>(MAX_int32, (int64(Base)*(100+10*(State->ShopLevel-1))+99)/100);
}
```

</details>

#### UCampCommerceScreen::SwitchMode
在商店购买和出售模式之间切换。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L101)

~~~text
Buy → 点击切到 Sell
Sell → 点击切到 Buy → 两边都由 ChangeMode 重建条目。
~~~

- 第 1 行 · `ChangeMode` · 按操作模式重建商品、配方或可卖堆叠目录。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::SwitchMode(){ChangeMode(Order.Action==ECampAction::Buy?ECampAction::Sell:ECampAction::Buy);}
```

</details>

### 本功能调用的共用实现

下面保留本操作实际调用的共用函数，便于在本章连续跟读。

#### UCampCommerceScreen::Select
记录目录下标和实例 UID，把数量重置为一后报价。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L85)

~~~text
点残片摞 UID=19 → Order 记录 Index、19，Quantity 重置为 1 → UpdateQuote。
~~~

- 第 5 行 · `UpdateQuote` · 获取新报价，更新按钮、提示和可行数量。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::Select(int32 Index,int32 UID)
{
    Order.Index=Index;Order.UID=UID;Order.Quantity=1;
    NoticeText->SetText(Index==INDEX_NONE?FText::FromString(TEXT("商店不回收此物品")):FText::GetEmpty());
    QuantityInput->SetValue(1);UpdateQuote();
}
```

</details>

#### UCampCommerceScreen::UpdateQuote
获取新报价，更新按钮、提示和可行数量。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L116)

~~~text
取设施等级和需求 → QuoteCamp → 报价无效时尝试较小数量 → 更新详情、按钮和仓库预览。
~~~

- 第 4 行 · `UpgradeLabel` · 把等级、费用和升级效果组织成文字。
- 第 5 行 · `FacilityLevel` · 按设施枚举取得对应等级。
- 第 5 行 · `UpgradeRequirements` · 读取下一级材料表，对照仓库持有数生成提示。
- 第 6 行 · `QuoteCamp` · 按订单在副本模拟扣料、付款或回收，再模拟产物放置。
- 第 9 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 11 行 · `NameFor` · 将物品 ID 转成可读名称。
- 第 12 行 · `IngredientCount` · 按合成台等级折减每份耗料且设置下限。
- 第 15 行 · `UnitSalePrice` · 按商店等级计算单件回收价。
- 第 30 行 · `PaintGrid` · 把仓库物品和预览占格画进界面。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::UpdateQuote()
{
    auto Facility=Order.Action==ECampAction::Craft?ECampFacility::Craft:ECampFacility::Shop;
    if(auto* Label=Cast<UTextBlock>(GetWidgetFromName(TEXT("UpgradeText"))))Label->SetText(FText::FromString(Profile->UpgradeLabel(Facility)));
    if(auto* Button=Cast<UButton>(GetWidgetFromName(TEXT("UpgradeButton")))){Button->SetIsEnabled(Profile->FacilityLevel(Facility)<3); Button->SetToolTipText(FText::FromString(Profile->UpgradeRequirements(Facility)));}
    Quote=Profile->QuoteCamp(Order);
    const auto* Settings=GetDefault<UCampCommerceSettings>();
    FString Detail;
    if(Order.Action==ECampAction::Craft && Settings->Recipes.IsValidIndex(Order.Index)){
        const auto& R=Settings->Recipes[Order.Index];
        Detail=TEXT("制作：")+NameFor(R.Product);
        for(const auto& Cost:R.Materials)Detail+=FString::Printf(TEXT("\n%s × %lld"),*NameFor(Cost.Item),int64(Profile->IngredientCount(Cost.Count))*Order.Quantity);
    }else if(Settings->Prices.IsValidIndex(Order.Index) && Order.Action!=ECampAction::Craft){
        const auto& P=Settings->Prices[Order.Index];bool Sell=Order.Action==ECampAction::Sell;
        Detail=FString::Printf(TEXT("%s %s  ·  %lld 委托币"),Sell?TEXT("出售"):TEXT("购买"),*NameFor(P.Item),int64(Sell?Profile->UnitSalePrice(P.Sell):P.Buy)*Order.Quantity);
    }else if(Order.Action==ECampAction::Sell)Detail=TEXT("请在仓库现状中点选要出售的物品。");
    DetailText->SetText(FText::FromString(Detail));
    WalletText->SetText(FText::FromString(FString::Printf(TEXT("委托币  %d"),Profile->State->Credits)));
    const bool Valid=Quote.Issue.IsEmpty(),Preview=Valid && After;
    StatusText->SetText(FText::FromString(Valid?FString::Printf(TEXT("结算后余额：%d"),Quote.Credits):Quote.Issue));
    LayoutText->SetText(FText::FromString(Preview?TEXT("结算后布局 · 绿色标出入库位置"):TEXT("仓库现状 · 橙色标出扣除位置")));
    ConfirmButton->SetIsEnabled(Valid);PreviewButton->SetIsEnabled(Valid);
    Available=0;
    if(!Valid){
        FCampOrder Smaller=Order;
        while(--Smaller.Quantity>0)if(Profile->QuoteCamp(Smaller).Issue.IsEmpty()){Available=Smaller.Quantity;break;}
    }
    SmallerButton->SetVisibility(Available?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(Available)SmallerText->SetText(FText::FromString(FString::Printf(TEXT("改为可完成的 %d 份"),Available)));
    PaintGrid(Preview);
}
```

</details>

#### URuinsQuests::QuoteCamp
按订单在副本模拟扣料、付款或回收，再模拟产物放置。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L16)

订单 → 复制余额与库存 → 分支模拟付款 / 扣材料 / 回收 → 清空零数量堆叠 → 试放新增物 → 返回 Q。

~~~text
买短剑：65 币 → 扣 50（副本剩 15）→ 试放短剑
                          ├─ 放得下：有效报价，等确认
                          └─ 放不下：Issue，真实钱包仍为 65

卖残片：点 UID 19，卖 2 个，假设单价 4
                     UID 12      UID 19      余额
报价前                  5           6         65
报价后                  5           4         73
若 UID 19 只剩 1 个，返回数量不足；不会从 UID 12 补足。
~~~

- 第 5 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 9 行 · `GetGridItems` · 返回网格物品数组。
- 第 14 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 21 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 22 行 · `IngredientCount` · 按合成台等级折减每份耗料且设置下限。
- 第 52 行 · `FindByPredicate` · 用谓词逐项匹配，返回首个匹配项或空指针。
- 第 54 行 · `UnitSalePrice` · 按商店等级计算单件回收价。
- 第 71 行 · `GetItemMaxStack` · 查询堆叠上限。
- 第 86 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。
- 第 90 行 · `AddItemAuto` · 构造试放实例，找空位并加入网格。
- 第 92 行 · `GetItemSize` · 从定义取得物品基础宽高。

<details><summary>展开 C++ 实现</summary>

```cpp
FCampQuote URuinsQuests::QuoteCamp(const FCampOrder& Order) const
{
    FCampQuote Q;
    auto Fail=[&](FString Reason){Q.Issue=MoveTemp(Reason);return Q;};
    if(!Hub() || !Warehouse || !State) return Fail(TEXT("请返回营地"));
    if(Order.Quantity<1 || Order.Quantity>99) return Fail(TEXT("每次可选 1 至 99 份"));
    const auto* Catalog=GetDefault<UCampCommerceSettings>();
    Q.Credits=State->Credits;
    Q.Items=Warehouse->GetGridItems();
    FName Product;
    int64 Output=Order.Quantity;
    if(Order.Action==ECampAction::Craft)
    {
        if(!Catalog->Recipes.IsValidIndex(Order.Index)) return Fail(TEXT("请选择配方"));
        const auto& Recipe=Catalog->Recipes[Order.Index];
        Product=Recipe.Product;
        if(Recipe.Yield<1 || Recipe.Materials.IsEmpty()) return Fail(TEXT("配方缺少有效的产量或材料"));
        Output*=Recipe.Yield;
        for(const auto& Cost:Recipe.Materials)
        {
            if(Cost.Count<1 || !Warehouse->GetDefinition(Cost.Item)) return Fail(TEXT("配方材料配置无效"));
            int64 Need=int64(IngredientCount(Cost.Count))*Order.Quantity;
            TArray<int32> Candidates;
            for(int32 I=0;I<Q.Items.Num();++I)
                if(Q.Items[I].ItemID==Cost.Item && Q.Items[I].StackCount>0) Candidates.Add(I);
            Candidates.Sort([&](int32 A,int32 B){
                const auto& L=Q.Items[A];const auto& R=Q.Items[B];
                if(L.StackCount!=R.StackCount) return L.StackCount<R.StackCount;
                return L.GridY!=R.GridY ? L.GridY<R.GridY : L.GridX<R.GridX;
            });
            for(int32 I:Candidates)
            {
                auto& Stack=Q.Items[I];
                const int32 Take=FMath::Min<int64>(Need,Stack.StackCount);
                Q.Consumed.FindOrAdd(Stack.UID)+=Take;
                Stack.StackCount-=Take;
                Need-=Take;
                if(!Need) break;
            }
            if(Need) return Fail(FString::Printf(TEXT("材料不足：%s 还差 %lld"),*Cost.Item.ToString(),Need));
        }
    }
    else
    {
        if(!Catalog->Prices.IsValidIndex(Order.Index)) return Fail(TEXT("请选择商品"));
        const auto& Price=Catalog->Prices[Order.Index];
        if(Price.bSellOnly && Order.Action==ECampAction::Buy)return Fail(TEXT("仅回收"));
        Product=Price.Item;
        if(Price.Buy<1 || Price.Sell<1 || !Warehouse->GetDefinition(Product)) return Fail(TEXT("商品配置无效"));
        if(Order.Action==ECampAction::Sell)
        {
            auto* Stack=Q.Items.FindByPredicate([&](const auto& I){return I.UID==Order.UID && I.ItemID==Product;});
            if(!Stack || Stack->StackCount<Order.Quantity) return Fail(TEXT("选中堆叠的数量不足"));
            const int64 Balance=int64(Q.Credits)+int64(UnitSalePrice(Price.Sell))*Order.Quantity;
            if(Balance>MAX_int32) return Fail(TEXT("余额达到上限"));
            Q.Credits=Balance;
            Stack->StackCount-=Order.Quantity;
            Q.Consumed.Add(Order.UID,Order.Quantity);
            Output=0;
        }
        else
        {
            const int64 Total=int64(Price.Buy)*Order.Quantity;
            if(Total>Q.Credits) return Fail(TEXT("委托币不足"));
            Q.Credits-=Total;
        }
    }
    Q.Items.RemoveAll([](const auto& I){return I.StackCount==0;});
    if(!Output) return Q;
    if(!Warehouse->GetDefinition(Product)) return Fail(TEXT("找不到产物的物品定义"));
    const int32 Limit=FMath::Max(1,Warehouse->GetItemMaxStack(Product));
    for(auto& Stack:Q.Items)
    {
        if(Stack.ItemID!=Product || Stack.StackCount>=Limit) continue;
        const int32 Add=FMath::Min<int64>(Output,Limit-Stack.StackCount);
        Q.Added.Add(Stack.UID,Add);
        Stack.StackCount+=Add;
        Output-=Add;
        if(!Output) return Q;
    }
    auto* Grid=NewObject<UInventoryComponent>();
    Grid->ItemTable=Warehouse->ItemTable;
    Grid->GridWidth=Warehouse->GridWidth;
    Grid->GridHeight=Warehouse->GridHeight;
    Grid->ReserveItemUIDsBelow(Warehouse->GetNextItemUID());
    Grid->LoadContents(Q.Items);
    while(Output>0)
    {
        const int32 Stack=FMath::Min<int64>(Limit,Output);
        const int32 UID=Grid->AddItemAuto(Product,Stack);
        if(UID==INDEX_NONE) {
            int W,H;Warehouse->GetItemSize(Product,W,H);
            return Fail(FString::Printf(TEXT("仓库空间不足，需要连续 %d×%d 格，可旋转"),W,H));
        }
        Q.Added.Add(UID,Stack);
        Output-=Stack;
    }
    Q.Items=Grid->GetGridItems();
    return Q;
}
```

</details>

#### UCampCommerceScreen::Confirm
提交显示中的报价并刷新结果，出售后重新列货。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L103)

~~~text
ConfirmCamp 返回 true → 显示已结算，出售时重建出售目录
false → 显示 Error
两条路径最后都更新报价。
~~~

- 第 3 行 · `ConfirmCamp` · 以同一订单重算报价，逐项对比，保存后才更新仓库组件。
- 第 4 行 · `ChangeMode` · 按操作模式重建商品、配方或可卖堆叠目录。
- 第 6 行 · `UpdateQuote` · 获取新报价，更新按钮、提示和可行数量。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::Confirm()
{
    const bool Saved=Profile->ConfirmCamp(Order,Quote);
    if(Saved && Order.Action==ECampAction::Sell)ChangeMode(ECampAction::Sell);
    NoticeText->SetText(FText::FromString(Saved?TEXT("已结算并保存"):Profile->Error));
    UpdateQuote();
}
```

</details>

#### SameItems
比较两组库存记录以发现确认前的变动。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L7)

~~~text
两数组长度 2 与 3 → 立即 false
同长 → 按下标逐项比较结构字段 → 任一位置不同即 false。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool SameItems(const TArray<FInventoryItem>& A,const TArray<FInventoryItem>& B)
{
    if(A.Num()!=B.Num()) return false;
    for(int32 Index=0;Index<A.Num();++Index)
        if(!FInventoryItem::StaticStruct()->CompareScriptStruct(&A[Index],&B[Index],0)) return false;
    return true;
}
```

</details>

#### URuinsQuests::ConfirmCamp
以同一订单重算报价，逐项对比，保存后才更新仓库组件。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L117)

Displayed 与重算 Actual → 比余额、库存、扣减和新增 → 一致才写盘 → 成功后仓库组件加载 Actual.Items。

~~~text
玩家看到的 Displayed       点击后重算的 Actual        确认
扣 UID 12 × 2             扣 UID 19 × 2             ✗
同余额、同产物             扣料来源改变              要求重看报价

两份报价逐项一致
        │
        ▼
      Commit ──失败──► 返回 false，仓库组件未切换
        │成功
        ▼
Warehouse.LoadContents(Actual.Items)
~~~

- 第 3 行 · `QuoteCamp` · 按订单在副本模拟扣料、付款或回收，再模拟产物放置。
- 第 5 行 · `SameItems` · 比较两组库存记录以发现确认前的变动。
- 第 8 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 11 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。
- 第 12 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。

**代入一次执行。** Displayed 是用户刚看过的报价，Actual 是按此刻库存重算的报价。除了余额，还比较最终摆放、Consumed 和 Added。即使花的钱一样，只要改成扣另一摞，仍要求玩家重新确认。成功路径先 Commit，随后才 LoadContents；后者负责更新已经打开的仓库组件。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::ConfirmCamp(const FCampOrder& Order,const FCampQuote& Displayed)
{
    const FCampQuote Actual=QuoteCamp(Order);
    if(!Actual.Issue.IsEmpty()){Error=Actual.Issue;return false;}
    if(!Displayed.Issue.IsEmpty() || Actual.Credits!=Displayed.Credits || !SameItems(Actual.Items,Displayed.Items)
       || !Actual.Consumed.OrderIndependentCompareEqual(Displayed.Consumed) || !Actual.Added.OrderIndependentCompareEqual(Displayed.Added))
    {Error=TEXT("仓库或报价已变化，请查看新预览再确认");return false;}
    auto* Next=DuplicateObject(State.Get(),this);
    Next->Credits=Actual.Credits;
    Next->WarehouseItems=Actual.Items;
    if(!Commit(Next)) return false;
    Warehouse->LoadContents(Actual.Items);
    return true;
}
```

</details>

### 排查与测试

出售选中堆叠后检查 Order.UID、报价中的 Consumed 和新的 Credits；购买时可分别制造余额不足和仓库装不下两种失败。 [查看项目测试](Source/wangyi/Private/Tests/CampCommerceTests.cpp)

### 实机核对

选中一摞 6 个残片卖出 2 个。检查该 UID 剩 4 个、另一摞数量保持原值，余额增加两件的回收款。

<a id="feature-5"></a>

## 5. 营地设施升级

### 设计思路与实现选择

商店、合成台、仓库共用“支付成本升一级”，但升级后的效果分别落在回收单价、单份耗料和网格高度上。配置负责说明要收什么，交易及仓库代码读取等级产生效果。

~~~text
设施 + 当前等级 → 下一级成本表 → 仓库副本扣材料和币 → 保存 → 新等级影响对应功能
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | 每种设施有一份 FCampUpgradeCosts。Level2、Level3 均为 TMap<FName,int32>，键为材料 ID，值为所需数量。档案分别保存设施等级与 WarehouseRows。 |
| 算法如何运行 | 先按设施及等级选材料表，再逐种核对并在副本扣减。全部满足后才更新等级和币。商店按等级调整回收单价，合成按等级减少每份材料，仓库升级则增加 8 行。 |

材料表回答的是“需要什么种类、多少个”，库存数组回答的是“从哪些实例取”。如果第二种材料不足，第一种在副本上试扣的数量不会影响真实仓库。 [对应源码](Source/wangyi/Public/Quests/CampCommerce.h)

~~~mermaid
flowchart TD
 UI["UpgradeRequirements<br/>生成界面上的材料需求与持有数"] --> M["UpgradeMaterials<br/>取该设施下一等级的材料配置"]
 A["UpgradeFacility<br/>处理实际升级请求"] --> M
 A --> L["FacilityLevel<br/>读取设施当前等级"]
 A -->|等级、余额、材料均满足| C["Commit<br/>保存新等级、扣币及扣料后的库存"]
 A -->|写盘成功| W["LoadContents<br/>让仓库组件显示结算后的库存"]
 C -.下次回收时读等级.-> P["UnitSalePrice<br/>计算商店单件回收价"]
 C -.下次合成时读等级.-> I["IngredientCount<br/>计算每份配方实际耗料"]
 C -.仓库升级.-> H["WarehouseRows 增加 8 行"]
~~~

在 **项目设置 → Game → 营地合成与商店** 调整 Recipes、Prices、ShopCosts、CraftCosts、StorageCosts。每个设施有独立的 Level2、Level3 材料表，键是物品 ID，值是数量。Level2 表示“从 1 升到 2 所需”，不是“设施已到 2 级时扣”。

UpgradeRequirements 用于显示需求和持有数；真正点击后走 UpgradeFacility。先查营地、最高等级 3 和委托币（100 × 当前等级），再查材料配置非空、物品有效、数量为正。从仓库副本逐摞扣材料；有任一项不足就返回。全部足够才扣币、升对应设施并 Commit。材料来自仓库，背包里即使有同名物品也不抵扣。

| 设施 | 代码中的实际效果 | 示例 |
|---|---|---|
| 合成台 | IngredientCount = max(1, 基础数量 − (等级−1))，先单份减免再乘制作份数 | 3 级做两把短剑：(5−2)×2=6 个残片。 |
| 商店 | UnitSalePrice 按等级每级提高基础回收价 10%，单件向上取整，再乘数量 | 残片基础价 4，2 级单件为 5，卖 2 个得 10；不改变购买价。 |
| 仓库 | 升一级给 WarehouseRows 加 8 | 增加真实可放置行数；可视窗口无需增加高度，通过滚动访问后面的行。 |

升级材料可在编辑器改；上限、币价公式、每级行数和折扣公式是 CampCommerce.cpp 中的 C++ 规则，修改材料表不会改变这些公式。

### 本功能的函数实现

#### URuinsQuests::FacilityLevel
按设施枚举取得对应等级。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L133)

~~~text
Craft → State.CraftLevel
Shop → ShopLevel
仓库 → StorageLevel。读的是玩家档案等级。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
int32 URuinsQuests::FacilityLevel(ECampFacility Facility) const
{
    if (Facility == ECampFacility::Craft) return State->CraftLevel;
    if (Facility == ECampFacility::Shop) return State->ShopLevel;
    return State->StorageLevel;
}
```

</details>

#### URuinsQuests::UpgradeLabel
把等级、费用和升级效果组织成文字。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L151)

~~~text
当前等级 + 设施类型 → 选择币价及效果文字
等级已满 → 改为满级提示。
~~~

- 第 3 行 · `FacilityLevel` · 按设施枚举取得对应等级。

<details><summary>展开 C++ 实现</summary>

```cpp
FString URuinsQuests::UpgradeLabel(ECampFacility Facility) const
{
    const int32 Level=FacilityLevel(Facility);
    const TCHAR* Effect=Facility==ECampFacility::Shop ? TEXT("回收价 +10%") :
        Facility==ECampFacility::Craft ? TEXT("每种材料少 1 个，最低 1 个") : TEXT("仓库 +8 行");
    if (Level>=3) return FString::Printf(TEXT("Lv.%d · 已满级"),Level);
    return FString::Printf(TEXT("Lv.%d → %d · %d 币 · %s"),Level,Level+1,100*Level,Effect);
}
```

</details>

#### URuinsQuests::UpgradeRequirements
读取下一级材料表，对照仓库持有数生成提示。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L160)

~~~text
当前 1 级 → 选升 2 级的成本项 → 按每种 ItemID 统计仓库数量 → 显示“持有 / 需要”。
~~~

- 第 3 行 · `FacilityLevel` · 按设施枚举取得对应等级。
- 第 4 行 · `UpgradeLabel` · 把等级、费用和升级效果组织成文字。
- 第 5 行 · `UpgradeMaterials` · 按设施先选成本表，再根据当前等级选升二级或三级的材料映射。
- 第 11 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 14 行 · `Contents` · 收集网格和已占装备槽作为容器快照。

<details><summary>展开 C++ 实现</summary>

```cpp
FString URuinsQuests::UpgradeRequirements(ECampFacility Facility) const
{
    const int32 Level=FacilityLevel(Facility);
    if(Level>=3)return UpgradeLabel(Facility);
    const auto& Costs=GetDefault<UCampCommerceSettings>()->UpgradeMaterials(Facility,Level);
    TArray<FString> Lines{UpgradeLabel(Facility),TEXT("仓库材料（持有 / 需要）")};
    TArray<FName> Keys;
    Costs.GetKeys(Keys);
    Keys.Sort(FNameLexicalLess());
    for(FName ID:Keys){
        const auto* Def=Warehouse->GetDefinition(ID);
        const FString Name=Def && !Def->DisplayName.IsEmpty()?Def->DisplayName.ToString():ID.ToString();
        int64 Have=0;
        for(const auto& Stack:Warehouse->Contents())if(Stack.ItemID==ID)Have+=Stack.StackCount;
        Lines.Add(FString::Printf(TEXT("%s  %lld / %d"),*Name,Have,Costs[ID]));
    }
    if(Costs.IsEmpty())Lines.Add(TEXT("尚未配置升级材料"));
    return FString::Join(Lines,TEXT("\n"));
}
```

</details>

#### URuinsQuests::UpgradeFacility
校验等级、币和材料，在副本扣费升级，成功提交后更新实际仓库。[定位到实现](Source/wangyi/Private/Quests/CampCommerce.cpp#L180)

等级与币足够 → 副本逐种扣材料 → 全部成功才扣币并提升等级 → Commit → 更新仓库；途中缺料 → 原仓库不变。

~~~text
示例：仓库从 1 升 2，假设编辑器要求某材料 ×3

                        仓库材料    委托币    等级    总行数
真实状态                    3         120       1       H
准备好的档案副本            0          20       2       H+8
Commit 失败后的真实状态     3         120       1       H
Commit 成功后的真实状态     0          20       2       H+8
~~~

- 第 3 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 4 行 · `FacilityLevel` · 按设施枚举取得对应等级。
- 第 7 行 · `UpgradeMaterials` · 按设施先选成本表，再根据当前等级选升二级或三级的材料映射。
- 第 9 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 11 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 24 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 33 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。
- 第 35 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::UpgradeFacility(ECampFacility Facility)
{
    if (!Hub() || !State || !Warehouse) { Error=TEXT("请返回营地"); return false; }
    const int32 Level=FacilityLevel(Facility);
    if (Level>=3) { Error=TEXT("设施已满级"); return false; }
    if (State->Credits<100*Level) { Error=TEXT("委托币不足"); return false; }
    const auto& Costs=GetDefault<UCampCommerceSettings>()->UpgradeMaterials(Facility,Level);
    if(Costs.IsEmpty()){Error=TEXT("尚未配置升级材料");return false;}
    auto Items=Warehouse->Contents();
    for(const auto& Cost:Costs){
        const auto* Def=Warehouse->GetDefinition(Cost.Key);
        if(Cost.Key.IsNone() || Cost.Value<=0 || !Def){Error=TEXT("升级材料配置无效");return false;}
        int32 Need=Cost.Value;
        for(auto& Stack:Items){
            if(Stack.ItemID!=Cost.Key || Stack.StackCount<=0)continue;
            const int32 Take=FMath::Min(Need,Stack.StackCount);
            Stack.StackCount-=Take;
            Need-=Take;
            if(!Need)break;
        }
        if(Need){Error=FString::Printf(TEXT("仓库材料不足：%s 还差 %d 个"),*Def->DisplayName.ToString(),Need);return false;}
    }
    Items.RemoveAll([](const FInventoryItem& Stack){return Stack.StackCount==0;});
    auto* Next=DuplicateObject(State.Get(),this);
    Next->WarehouseItems=Items;
    Next->Credits-=100*Level;
    switch (Facility)
    {
    case ECampFacility::Shop: ++Next->ShopLevel; break;
    case ECampFacility::Craft: ++Next->CraftLevel; break;
    case ECampFacility::Storage: ++Next->StorageLevel; Next->WarehouseRows+=8; break;
    }
    if (!Commit(Next)) return false;
    Warehouse->GridHeight=Next->WarehouseRows;
    Warehouse->LoadContents(Items);
    return true;
}
```

</details>

#### UpgradeStorage
调用仓库升级并刷新反馈。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L77)

~~~text
仓库按钮 → UpgradeFacility(Storage) → 成功显示新增 8 行，失败显示错误 → 更新容量标题。
~~~

- 第 3 行 · `UpgradeFacility` · 校验等级、币和材料，在副本扣费升级，成功提交后更新实际仓库。
- 第 5 行 · `RefreshCaption` · 同步容量、状态和提示文字。

<details><summary>展开 C++ 实现</summary>

```cpp
void UpgradeStorage()
 {
    bool Saved=Profile->UpgradeFacility(ECampFacility::Storage);
    Design->HintText->SetText(FText::FromString(Saved?TEXT("扩建成功，新增 8 行已可使用"):Profile->Error));
    RefreshCaption();
 }
```

</details>

#### UCampCommerceScreen::Upgrade
请求提升当前设施等级并刷新界面。[定位到实现](Source/wangyi/Private/UI/CampCommerceScreen.cpp#L110)

~~~text
当前为合成或商店 → 选择对应设施升级 → 用结果刷新费用、提示与当前报价。
~~~

- 第 3 行 · `UpgradeFacility` · 校验等级、币和材料，在副本扣费升级，成功提交后更新实际仓库。
- 第 4 行 · `ChangeMode` · 按操作模式重建商品、配方或可卖堆叠目录。

<details><summary>展开 C++ 实现</summary>

```cpp
void UCampCommerceScreen::Upgrade()
{
    const bool Saved=Profile->UpgradeFacility(Order.Action==ECampAction::Craft?ECampFacility::Craft:ECampFacility::Shop);
    if(Saved)ChangeMode(Order.Action);
    NoticeText->SetText(FText::FromString(Saved?TEXT("设施已升级并保存"):Profile->Error));
}
```

</details>

#### UpgradeMaterials
按设施先选成本表，再根据当前等级选升二级或三级的材料映射。[定位到实现](Source/wangyi/Public/Quests/CampCommerce.h#L57)

~~~text
设施选成本表 → 当前 1 级取 Level2
从 2 升 3 取 Level3 → 返回这一组物品 ID 与数量。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
const TMap<FName,int32>& UpgradeMaterials(ECampFacility Facility,int32 Level) const
    {
        const auto& Costs=Facility==ECampFacility::Shop?ShopCosts:Facility==ECampFacility::Craft?CraftCosts:StorageCosts;
        return Level==1?Costs.Level2:Costs.Level3;
    }
```

</details>

#### UpgradeClicked
点击后执行已绑定的升级委托。[定位到实现](Source/wangyi/Public/UI/StorageScreen.h#L44)

~~~text
UMG 按钮事件 → UpgradeAction → 仓库控件处理升级
未设置委托则直接结束。
~~~

- 第 1 行 · `ExecuteIfBound` · 仅在宿主已绑定回调时触发操作。

<details><summary>展开 C++ 实现</summary>

```cpp
UFUNCTION() void UpgradeClicked(){UpgradeAction.ExecuteIfBound();}
```

</details>

### 实机核对

材料足够时升级仓库，核对扣料、扣币和行数同时生效；缺一份材料时检查三者是否均保持原值。

<a id="feature-6"></a>

## 6. 格子背包、装备与拖拽

### 设计思路与实现选择

背包画出来是格子，存档里保存的是物品矩形。一把 1×3 的剑只需记录一次实例、左上角和朝向。绘制、拖动、碰撞检测和读档都能从这些字段还原它的三格占位。

~~~text
屏幕点 → 命中格 Cell → 左上角 Cell−Grip → 旋转后宽高 → 边界检查 → 矩形相交检查
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | FItemDefinition 存基础尺寸、类别及堆叠上限。FInventoryItem 存 UID、ItemID、数量、GridX/Y、bRotated 等实例状态。网格与装备槽各有自己的数组；拖动期间额外保存 Grip、目标和预览朝向。 |
| 算法如何运行 | FitsGrid 先检查矩形边界，再扫描现有实例，用两个轴的半开区间判断重叠。跨容器不能忽略目标中的同号 UID。自动旋转优先保留当前朝向；失败才尝试另一朝向与抓取偏移。R 则立即改变预览朝向。 |

检测一次已知落点，最多检查 n 个已放物品；自动找第一处空位还要枚举候选格。好处是旋转、移动和恢复只需维护一份实例记录。 [对应源码](Source/wangyi/Private/Inventory/InventoryComponent.cpp)

~~~mermaid
flowchart TD
 M["OnMouseMove → Move<br/>更新指针，用 Hit 找目标格"] -->|目标改变| P["Preview：允许自动转向<br/>先试当前形状"]
 R["OnKeyDown：R<br/>手动指定方向"] --> T["Turn<br/>翻转 Rotated 并换算 Grip"]
 R --> P2["Preview：禁止自动转向<br/>保留指定方向，重新验格"]
 P --> F["Fits<br/>以命中格减 Grip 得到物品左上角"]
 P2 --> F
 P -->|初试失败且允许自动转向| T
 F --> C["CanTransfer<br/>根据目标检查装备槽、堆叠或空格"]
 F -->|地面来源还可尝试部分合摞| SR["StackRoom<br/>计算目标摞还能接多少"]
 C --> G["FitsGrid<br/>查网格边界及已有物品占位"]
 G --> O["RectOverlap<br/>判断两个矩形内部是否重叠"]
 UP["OnMouseButtonUp<br/>按最后指针位置更新预览"] -->|有效放置| X["TransferItem<br/>复核访问权限并执行转移"]
 X -->|普通来源| N["Transfer<br/>复核可放性后写入真实容器"]
 X -->|地面来源| J["MoveLootStack<br/>尝试整摞移动或部分合摞"]
 X -->|营地或涉及保险箱| SS["SaveStorage<br/>提交容器内容，失败则调用方还原快照"]
~~~

以保险箱中的 1×3 短剑为例。格子坐标从 0 开始，(X,Y) 是占用矩形左上角，不一定是鼠标指着的格。

1. **按下左键**：Pick 记住 Source、Item、原朝向和 Grip（鼠标抓在物品内部第几格）。此时短剑仍在保险箱。移动时 Hit 把鼠标位置映射到目标容器、格子或装备槽。
2. **预览**：左上角 = 命中格 − Grip。Fits 让目标组件 CanTransfer 检查能不能放。装备槽走 DoesFitSlot 和空闲检查；普通网格检查叠放或矩形。容器内原地整理会忽略自己的 UID，跨容器不会忽略目标里恰好同号的另一件物品。
3. **自动旋转**：Preview(true) 先试当前方向。失败且没有手动锁定时 Turn 交换长宽、换算抓取点，再试另一方向。如果旋转后原抓取点仍不行，代码会尝试图形内部其他抓取偏移，让物品仍覆盖鼠标所在格。旋转也找不到位置就恢复方向，预览无效。
4. **按 R**：第一次按下立即 Turn，设置 Manual=true，走 Preview(false)。所以即使新朝向放不下，仍显示玩家指定的朝向，不会在同一格自动转回去。移动到新的命中目标后 Move 会清除 Manual，再开启自动尝试；长按 R 的重复键事件不会连续旋转。
5. **松手**：普通放置只有 Valid 才调用 TransferItem。它检查容器访问权限，记录移动前内容，再由目标组件 Transfer 重新检查可放性。成功后才从来源移除、在目标合并或放入，广播变更；跨容器新放置会分配目标 UID。Esc 取消拖动只清理预览，无须“把剑还回去”。

### 一把短剑从保险箱移到背包，参数怎样传下去

| 阶段 | 函数拿到什么 | 它交给下一层什么 |
|---|---|---|
| 抓起 | Pick 在保险箱找到 UID 17 的短剑 | Source 指向保险箱，Item 是这把剑的记录，Grip 记住手抓在哪一格 |
| 横放预览 | 鼠标在背包 (3,2)，旋转后的 Grip 为 (1,0) | Fits 用 (3,2) − (1,0) 得到左上角 (2,2)，询问背包能否接收 3×1 的剑 |
| 松手 | TransferItem 收到来源、UID、目标、朝向、坐标、槽位 | 让**目标背包**调用 Transfer，把**来源保险箱**作为参数传入；UID 17 用于在来源查找 |
| 落盘 | 涉及保险箱，所以 TransferItem 调 SaveStorage | 若提交失败，用移动前的两份 Contents 还原来源和目标 |

### FitsGrid / RectOverlap 手算一次

假设背包宽 5、高 4，尝试从 (2,2) 放剑。竖放占 x=[2,3)、y=[2,5)，下边界 5 超过背包高度 4，失败。横放占 x=[2,5)、y=[2,3)，刚好抵住右边，边界合法。接着还必须与每件现有物品比较：

~~~cpp
// 半开区间：右边界和下边界不属于这件物品。
重叠 = x1 < x2+w2 && x1+w1 > x2
    && y1 < y2+h2 && y1+h1 > y2;
~~~

若已有 1×1 道具在 (4,2)，两个方向都交叠，横放也失败。若道具在 (4,3)，它的上边恰等于剑的下边，只有边缘相接，允许放置。同理，1×3 的空条不能放 2×2，旋转正方形不改变宽高。叠放另走 CanStack，而且目标落点要对准已有堆叠的起始格。



### 源码拆解 · 放置：用矩形分离判断，为什么相邻两件不算碰撞

**本段变量：** X1、Y1 是待比较矩形一的左上角，W1、H1 是宽高；后缀 2 表示第二个矩形。全都以格为单位，不是屏幕像素，也不是角色的世界坐标。

源码：[Inventory/InventoryComponent.cpp，第 150 行](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L150)。

~~~cpp
bool UInventoryComponent::RectOverlap(int32 X1, int32 Y1, int32 W1, int32 H1, int32 X2, int32 Y2, int32 W2, int32 H2) const
{
	return !(X1 + W1 <= X2 || X2 + W2 <= X1 || Y1 + H1 <= Y2 || Y2 + H2 <= Y1);
}
~~~

括号里的四项按顺序表示：1 完全在 2 左侧、2 完全在 1 左侧、1 完全在 2 上方、2 完全在 1 上方。任一成立就分离；最外面的 ! 把“没有任何方向能分开”变成“发生重叠”。<= 必须允许等号：第一件 x=2、宽 3，第二件 x=5，前者最后占第 4 列，不能把第 5 列也判为占用。

### 源码拆解 · FitsGrid：一次判定既要看背包边界，又要看已有物品

**本段变量：** Def 是物品定义；W、H 是候选朝向的宽高；Other 是目标网格中的一件现有物品，OW、OH 是它按自身朝向计算的宽高；IgnoreUID 表示这一次检测可跳过哪个实例。

源码：[Inventory/InventoryComponent.cpp，第 295 行](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L295)。

~~~cpp
bool UInventoryComponent::FitsGrid(FName ItemID,bool bRotated,int32 X,int32 Y,int32 IgnoreUID) const
{
    const FItemDefinition* Def = GetDefinition(ItemID);
	if (!Def)
	{
		return false;
	}
	int32 W = bRotated ? Def->SizeY : Def->SizeX;
	int32 H = bRotated ? Def->SizeX : Def->SizeY;

	// 边界检查
	if (W <= 0 || H <= 0 || X < 0 || Y < 0 || X > GridWidth-W || Y > GridHeight-H)
	{
		return false;
	}

	// 重叠检查：与每个已放物品的矩形比对
	for (const FInventoryItem& Other : GridItems)
	{
		if(Other.UID==IgnoreUID) continue;
		int32 OW = 0, OH = 0;
		GetEffectiveSize(Other, OW, OH);
		if (RectOverlap(X, Y, W, H, Other.GridX, Other.GridY, OW, OH))
		{
			return false;
		}
	}
	return true;
}
~~~

传入的是物品 ID、候选朝向、左上角和要忽略的实例。W/H 只根据 bRotated 交换，查询不会真的旋转物品。X > GridWidth-W 表示左上角超过了最右合法起点：5 列背包放宽 3 的剑，X=2 合法，X=3 不合法。边界检查通过仅代表装得进空背包，接下来还要遍历实际物品。

Other 也可能已经旋转，所以要调用 GetEffectiveSize，而不能直接取定义里的原始宽高。同容器整理时跳过自己的 UID，否则从 (1,1) 移到部分覆盖旧位置的 (2,1) 会被自己挡住。这里的 const 和一连串 return 体现了它是查询：不会为了试放就删除原物品。

### 源码拆解 · 自动旋转和手动 R：为什么翻转宽高还得改 Grip

**本段变量：** Source 是拿起物品的容器；Last 是最近命中的目标，含 Bag、Cell、Slot；Grip 是鼠标相对物品左上角的格子偏移；Rotated 是拖影方向；Valid 是当前能否落下；Manual 表示在当前命中处按过 R。

源码：[UI/RuinsStorageView.cpp，第 193 行](Source/wangyi/Private/UI/RuinsStorageView.cpp#L193)。

~~~cpp
 void Turn()
 {
    const FIntPoint D=Extent(Source.Get(),Item,Rotated);
    Grip=Rotated ? FIntPoint(Grip.Y,D.X-1-Grip.X) : FIntPoint(D.Y-1-Grip.Y,Grip.X);
    Rotated=!Rotated;
 }
 bool Fits()const
 {
    if(Last.Bag && Last.Slot==INDEX_NONE && Source.IsValid() && Cast<ARaidGroundLoot>(Source->GetOwner()) && Last.Bag->StackRoom(Source.Get(),Item.UID,Last.Cell-Grip)>0)return true;
    return Last.Bag && Last.Bag->CanTransfer(Source.Get(),Item.UID,Rotated,Last.Slot==-1?Last.Cell-Grip:FIntPoint::ZeroValue,Last.Slot);
 }
 void Preview(bool Auto)
 {
    Invalidate(EInvalidateWidgetReason::Paint);
    Valid=Fits();
    if(!Valid && Last.Bag && Auto && !Manual)
    {
        Turn();
        Valid=Fits();
        if(!Valid && Last.Slot==INDEX_NONE)
        {
            const FIntPoint OriginalGrip=Grip;
            const FIntPoint D=Extent(Source.Get(),Item,Rotated);
            for(int y=0;y<D.Y && !Valid;y++)for(int x=0;x<D.X && !Valid;x++)
            {
                Grip={x,y};Valid=Fits();
            }
            if(!Valid) Grip=OriginalGrip;
        }
        if(!Valid)Turn();
    }
 }
 void Move(FVector2D P)
 {
~~~

以鼠标捏住竖剑底端为例：初始尺寸 D=(1,3)，Grip=(0,2)。第一次 Turn 按未旋转分支得新 Grip=(3−1−2,0)=(0,0)，朝向翻成横向。这个换算保证鼠标仍抓着剑上原来那一点。Fits 用 Last.Cell-Grip 算左上角，直接把 Last.Cell 当左上角会让拖影突然跳开。

Preview 的 Auto 是本次调用是否允许代试，Manual 是当前命中位置是否曾手动选方向。两者都允许且当前放不下才翻面。旋转后若抓取点不合适，双循环枚举物品内部偏移；它是在鼠标所盖住的范围内找起点，并非偷偷在整个背包另找空间。按 R 的处理则是 Turn → Manual=true → Preview(false)，所以即使无效也忠实显示刚选的方向，直到玩家移动或取消。

### 本功能的函数实现

#### URuinsQuests::TransferItem
复核两边访问权，拍快照，转移后按需存档；失败还原，成功同步点位。[定位到实现](Source/wangyi/Private/Quests/QuestStorage.cpp#L81)

来源/目标权限 → 保存两边快照 → 移动 → 若涉及营地或保险箱则保存 → 写失败用快照复原，否则同步点位。

~~~text
允许访问 From 和 To？
 ├─ 否 → 不移动
 └─ 是 → 保存 Before 和 Other，拒绝将地面容器作为目标
           ├─ 地面来源 → MoveLootStack
           └─ 普通来源 → Transfer
                │移动成功
                ▼
        在营地，或任一端为保险箱？
           ├─ 否 → 同步有关的箱子 / 地面点位
           └─ 是 → SaveStorage
                      ├─ ✓ → 同步有关点位
                      └─ ✗ → 分别恢复来源与目标快照
~~~

- 第 6 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 6 行 · `CanUseLoot` · 验证来源容器属于当前可用的箱子或可触及的地面掉落。
- 第 9 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 12 行 · `MoveLootStack` · 先试整摞普通转移；不能整摞转入时再按可用容量部分合摞。
- 第 12 行 · `Transfer` · 先复核，再从来源移动到目标位置，处理同容器和跨容器差异。
- 第 13 行 · `SaveStorage` · 取保险箱快照，在营地还取背包和仓库，然后统一提交。
- 第 14 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。
- 第 17 行 · `SyncLoot` · 将剩余箱物和已搜标记写回本局记录。
- 第 18 行 · `Sync` · 回写剩余物品，已拿空则销毁地面对象。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::TransferItem(UInventoryComponent* From,int32 UID,UInventoryComponent* To,bool Rotated,FIntPoint Cell,int32 Slot)
{
    auto* Player=RunBag.IsValid()?Cast<ARuinsMapCharacter>(RunBag->GetOwner()):nullptr;
    auto Allowed=[this,Player](UInventoryComponent* C)
    {
        return C && (Hub() ? C==Safe || C==Warehouse || C==CampPack : bRun && (C==RunBag.Get() || C==Safe || (Player && Player->CanUseLoot(C))));
    };
    if(!Allowed(From) || !Allowed(To))return false;
    const auto Before=From->Contents(),Other=To->Contents();
    if(Cast<ARaidGroundLoot>(To->GetOwner()))return false;
    bool GroundSource=From->GetOwner() && From->GetOwner()->IsA<ARaidGroundLoot>();
    if(!(GroundSource?To->MoveLootStack(From,UID,Rotated,Cell,Slot):To->Transfer(From,UID,Rotated,Cell,Slot)))return false;
    if((Hub() || From==Safe || To==Safe) && !SaveStorage()){
        From->LoadContents(Before);if(From!=To)To->LoadContents(Other);return false;
    }
    for(auto* Bag:{From,To}){
        if(auto* Chest=Cast<AExtractionChest>(Bag->GetOwner()))Chest->SyncLoot();
        if(auto* Ground=Cast<ARaidGroundLoot>(Bag->GetOwner()))Ground->Sync();
    }
    return true;
}
```

</details>

#### UInventoryComponent::Contents
收集网格和已占装备槽作为容器快照。[定位到实现](Source/wangyi/Private/Inventory/GridTransfer.cpp#L3)

~~~text
网格 [剑,残片] + 已占槽 [胸甲] + 空槽 → 快照 [剑,残片,胸甲]，元素保留原容器信息。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
TArray<FInventoryItem> UInventoryComponent::Contents() const
{
    TArray<FInventoryItem> Out=GridItems;
    for(const auto& S:Slots) if(!S.Item.IsEmpty()) Out.Add(S.Item);
    return Out;
}
```

</details>

#### UInventoryComponent::LoadContents
重建网格与槽位，并维护后续分配 UID 所需状态。[定位到实现](Source/wangyi/Private/Inventory/GridTransfer.cpp#L9)

~~~text
清网格及槽 → 按快照逐项 RestoreItem → NextUID 至少大于所有恢复的 UID → 广播一次刷新。
~~~

- 第 7 行 · `RestoreItem` · 根据原 Container 将失败操作中的物品放回。
- 第 10 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
void UInventoryComponent::LoadContents(const TArray<FInventoryItem>& Items)
{
    GridItems.Reset();
    for(auto& S:Slots) S.Item={};
    for(const auto& I:Items)
    {
        RestoreItem(I);
        NextUID=FMath::Max(NextUID,I.UID+1);
    }
    OnInventoryChanged.Broadcast();
}
```

</details>

#### UInventoryComponent::CanTransfer
根据来源、目标槽位、形状和堆叠情况预判可转移性。[定位到实现](Source/wangyi/Private/Inventory/GridTransfer.cpp#L20)

~~~text
目标槽 → 查适配与占用
目标已有其它摞 → 要求对准起始格且可整摞合并
其它网格 → FitsGrid。
~~~

- 第 4 行 · `FindItem` · 按 UID 查找网格或槽中实例并输出副本。
- 第 4 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 7 行 · `DoesFitSlot` · 用槽位约束判断物品规格是否相容。
- 第 8 行 · `FindGridItemAtPoint` · 按坐标定位覆盖该格的物品。
- 第 9 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 10 行 · `CanStack` · 比较物品类型和余量能否接收整摞。
- 第 11 行 · `FitsGrid` · 检查边界，再与现有矩形逐一比较，跳过 IgnoreUID。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::CanTransfer(const UInventoryComponent* Source,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot) const
{
    FInventoryItem I;
    if(!Source || !Source->FindItem(UID,I) || !GetDefinition(I.ItemID)) return false;
    int32 Ignore=Source==this ? UID : INDEX_NONE;
    if(Slot!=INDEX_NONE)
        return DoesFitSlot(I.ItemID,Rotated,Slot) && (Slots[Slot].Item.IsEmpty() || Slots[Slot].Item.UID==Ignore);
    int32 Index=FindGridItemAtPoint(Cell.X,Cell.Y);
    if(GridItems.IsValidIndex(Index) && GridItems[Index].UID!=Ignore)
        return GridItems[Index].GridX==Cell.X && GridItems[Index].GridY==Cell.Y && CanStack(I,GridItems[Index]);
    return FitsGrid(I.ItemID,Rotated,Cell.X,Cell.Y,Ignore);
}
```

</details>

#### UInventoryComponent::Transfer
先复核，再从来源移动到目标位置，处理同容器和跨容器差异。[定位到实现](Source/wangyi/Private/Inventory/GridTransfer.cpp#L32)

~~~text
校验成功 → 从来源取出实例 → 命中堆叠则加数量，否则写新坐标并放置 → 通知受影响的容器。
~~~

- 第 3 行 · `CanTransfer` · 根据来源、目标槽位、形状和堆叠情况预判可转移性。
- 第 5 行 · `RemoveItemByUID` · 按 UID 取出实例并移除，保留原信息供转移或回滚。
- 第 6 行 · `FindGridItemAtPoint` · 按坐标定位覆盖该格的物品。
- 第 13 行 · `RestoreItem` · 根据原 Container 将失败操作中的物品放回。
- 第 15 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::Transfer(UInventoryComponent* Source,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot)
{
    if(!CanTransfer(Source,UID,Rotated,Cell,Slot)) return false;
    FInventoryItem I;
    if(!Source->RemoveItemByUID(UID,I)) return false;
    const int32 Index=Slot==INDEX_NONE ? FindGridItemAtPoint(Cell.X,Cell.Y) : INDEX_NONE;
    if(Index!=INDEX_NONE) GridItems[Index].StackCount+=I.StackCount;
    else
    {
        if(Source!=this) I.UID=NextUID++;
        I.bRotated=Rotated;I.SlotIndex=Slot;I.GridX=Cell.X;I.GridY=Cell.Y;
        I.Container=Slot==INDEX_NONE ? EContainerType::Grid : EContainerType::Slot;
        RestoreItem(I);
    }
    OnInventoryChanged.Broadcast();
    if(Source!=this) Source->OnInventoryChanged.Broadcast();
    return true;
}
```

</details>

#### UInventoryComponent::ConsumeOne
查找指定物品并扣一个，扣空则移除并通知。[定位到实现](Source/wangyi/Private/Inventory/GridTransfer.cpp#L64)

~~~text
找到残片摞×2 → 减成×1并通知
若原本×1 → 减为零并移除
没有匹配项 → false。
~~~

- 第 5 行 · `RemoveAt` · 移除数组元素；其后元素的下标会前移。
- 第 6 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::ConsumeOne(FName ID)
{
    int32 Index=GridItems.IndexOfByPredicate([ID](const auto& I){return I.ItemID==ID && I.StackCount>0;});
    if(Index==INDEX_NONE)return false;
    if(--GridItems[Index].StackCount==0)GridItems.RemoveAt(Index);
    OnInventoryChanged.Broadcast();return true;
}
```

</details>

#### UInventoryComponent::UInventoryComponent
初始化背包组件及装备槽。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L4)

~~~text
组件创建 → 初始化默认槽位和组件属性 → 后续物品放置可按槽下标查询。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 默认专用槽位：主武器 3x3、副武器 2x3、护甲 2x2、头盔 2x2
	FInventorySlot Primary;
	Primary.SlotName = TEXT("Primary");
	Primary.AcceptedType = EItemType::Weapon;
	Primary.SizeX = 3;
	Primary.SizeY = 3;

	FInventorySlot Secondary;
	Secondary.SlotName = TEXT("Secondary");
	Secondary.AcceptedType = EItemType::Weapon;
	Secondary.SizeX = 2;
	Secondary.SizeY = 3;

	FInventorySlot Armor;
	Armor.SlotName = TEXT("Armor");
	Armor.AcceptedType = EItemType::Equipment;
	Armor.SizeX = 2;
	Armor.SizeY = 2;

	FInventorySlot Helmet;
	Helmet.SlotName = TEXT("Helmet");
	Helmet.AcceptedType = EItemType::Equipment;
	Helmet.SizeX = 2;
	Helmet.SizeY = 2;

	Slots = { Primary, Secondary, Armor, Helmet };
}
```

</details>

#### UInventoryComponent::GetDefinition
按 ItemID 查询数据表定义。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L38)

~~~text
ItemID → 先查配置数据表 → 未命中再查内置定义 → 无定义返回空。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
const FItemDefinition* UInventoryComponent::GetDefinition(FName ItemID) const
{
	if (ItemTable)
	{
		for (const auto& Pair : ItemTable->GetRowMap())
		{
			const auto* Row = reinterpret_cast<const FItemDefinition*>(Pair.Value);
			if (Row && Row->ItemID == ItemID) return Row;
		}
	}
	static const TArray<FItemDefinition> Gear=[]{
        TArray<FItemDefinition> Entries;
        auto Add=[&](FName ID,const TCHAR* Name,int W,int H,EItemType Type){
            FItemDefinition D;D.ItemID=ID;D.DisplayName=FText::FromString(Name);D.SizeX=W;D.SizeY=H;D.Type=Type;Entries.Add(D);
        };
        Add(TEXT("SurveyBlade"),TEXT("勘探短剑"),1,3,EItemType::Weapon);
        Add(TEXT("StoneVest"),TEXT("石纹护甲"),2,2,EItemType::Equipment);
        Entries.Last().RequiredSlot=TEXT("Armor");Entries.Last().DamageTakenScale=.85f;
        Add(TEXT("SunSigil"),TEXT("日轮徽记"),1,1,EItemType::Relic);Entries.Last().ExtractionValue=20;
        Add(TEXT("AltarCrystal"),TEXT("祭坛晶核"),1,2,EItemType::Relic);Entries.Last().ExtractionValue=55;
        return Entries;
    }();
    for(const auto& D:Gear) if(D.ItemID==ItemID) return &D;
    if (ItemID == TEXT("RuinsShard"))
	{
		static const FItemDefinition Shard = [] {
			FItemDefinition Definition;
			Definition.ItemID = TEXT("RuinsShard");
			Definition.DisplayName = FText::FromString(TEXT("遗迹残片"));
			Definition.Type = EItemType::Relic;
			Definition.MaxStackSize = 10;
			Definition.ExtractionValue = 5;
			return Definition;
		}();
		return &Shard;
	}
	return nullptr;
}
```

</details>

#### UInventoryComponent::GetItemSize
从定义取得物品基础宽高。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L77)

~~~text
勘探短剑定义 → OutSizeX=1、OutSizeY=3
定义缺失 → 两个输出均为 0。
~~~

- 第 3 行 · `GetDefinition` · 按 ItemID 查询数据表定义。

<details><summary>展开 C++ 实现</summary>

```cpp
void UInventoryComponent::GetItemSize(FName ItemID, int32& OutSizeX, int32& OutSizeY) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	if (Def)
	{
		OutSizeX = Def->SizeX;
		OutSizeY = Def->SizeY;
	}
	else
	{
		OutSizeX = 0;
		OutSizeY = 0;
	}
}
```

</details>

#### UInventoryComponent::GetItemType
查询物品类别。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L92)

~~~text
物品 ID → 取定义中的 Type
找不到定义 → Other。
~~~

- 第 3 行 · `GetDefinition` · 按 ItemID 查询数据表定义。

<details><summary>展开 C++ 实现</summary>

```cpp
EItemType UInventoryComponent::GetItemType(FName ItemID) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	return Def ? Def->Type : EItemType::Other;
}
```

</details>

#### UInventoryComponent::GetItemMaxStack
查询堆叠上限。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L98)

~~~text
物品 ID → 取 MaxStackSize
找不到定义 → 1。
~~~

- 第 3 行 · `GetDefinition` · 按 ItemID 查询数据表定义。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 UInventoryComponent::GetItemMaxStack(FName ItemID) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	return Def ? Def->MaxStackSize : 1;
}
```

</details>

#### UInventoryComponent::GetGridItems
返回网格物品数组。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L104)

~~~text
组件中的 GridItems → 按值返回数组 → 修改返回数组只改本地副本。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
TArray<FInventoryItem> UInventoryComponent::GetGridItems() const
{
	return GridItems;
}
```

</details>

#### UInventoryComponent::GetSlots
返回装备槽数组。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L109)

~~~text
Slots → 返回槽位数组副本 → UI 可读取各槽物品，无需移动实例。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
TArray<FInventorySlot> UInventoryComponent::GetSlots() const
{
	return Slots;
}
```

</details>

#### UInventoryComponent::FindItem
按 UID 查找网格或槽中实例并输出副本。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L114)

~~~text
UID → 搜索网格和槽 → 命中就把实例写入 OutItem 并返回 true
均未找到 → false。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::FindItem(int32 UID, FInventoryItem& OutItem) const
{
	for (const FInventoryItem& It : GridItems)
	{
		if (It.UID == UID)
		{
			OutItem = It;
			return true;
		}
	}
	for (const FInventorySlot& Slot : Slots)
	{
		if (!Slot.Item.IsEmpty() && Slot.Item.UID == UID)
		{
			OutItem = Slot.Item;
			return true;
		}
	}
	return false;
}
```

</details>

#### UInventoryComponent::GetEffectiveSize
根据 bRotated 把基础尺寸换算为实际宽高。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L137)

~~~text
基础宽高 1×3 → bRotated=false：1×3
true：3×1 → 输出给占格检测。
~~~

- 第 3 行 · `GetDefinition` · 按 ItemID 查询数据表定义。

<details><summary>展开 C++ 实现</summary>

```cpp
void UInventoryComponent::GetEffectiveSize(const FInventoryItem& Item, int32& OutW, int32& OutH) const
{
	const FItemDefinition* Def = GetDefinition(Item.ItemID);
	if (!Def)
	{
		OutW = 0;
		OutH = 0;
		return;
	}
	OutW = Item.bRotated ? Def->SizeY : Def->SizeX;
	OutH = Item.bRotated ? Def->SizeX : Def->SizeY;
}
```

</details>

#### UInventoryComponent::RectOverlap
在 X 和 Y 两轴同时测试矩形是否重叠。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L150)

横向区间相交 ∧ 纵向区间相交 → 重叠；边界恰好贴在一起 → 严格不等式失败 → 不重叠。

~~~text
一维投影        X 区间         Y 区间
剑              [2,5)          [2,3)
石片 A          [4,5)          [3,4)   X 重合，Y 贴边 → ✓ 可放
石片 B          [4,5)          [2,3)   X 重合，Y 重合 → ✗ 拒绝

右、下边界采用开区间。A 的 y=3 是下一行的起点。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::RectOverlap(int32 X1, int32 Y1, int32 W1, int32 H1, int32 X2, int32 Y2, int32 W2, int32 H2) const
{
	return !(X1 + W1 <= X2 || X2 + W2 <= X1 || Y1 + H1 <= Y2 || Y2 + H2 <= Y1);
}
```

</details>

#### UInventoryComponent::FindGridItemIndex
按 UID 找网格数组下标。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L155)

~~~text
UID=17 → 扫网格实例的 UID → 返回数组下标
未命中 → INDEX_NONE。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
int32 UInventoryComponent::FindGridItemIndex(int32 UID) const
{
	for (int32 i = 0; i < GridItems.Num(); ++i)
	{
		if (GridItems[i].UID == UID)
		{
			return i;
		}
	}
	return INDEX_NONE;
}
```

</details>

#### UInventoryComponent::FindGridItemAtPoint
按坐标定位覆盖该格的物品。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L167)

~~~text
输入一格 (x,y) → 检查每个实例的旋转后矩形 → 返回覆盖此格的下标
空格返回 INDEX_NONE。
~~~

- 第 6 行 · `GetEffectiveSize` · 根据 bRotated 把基础尺寸换算为实际宽高。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 UInventoryComponent::FindGridItemAtPoint(int32 X, int32 Y) const
{
	for (int32 i = 0; i < GridItems.Num(); ++i)
	{
		int32 W = 0, H = 0;
		GetEffectiveSize(GridItems[i], W, H);
		if (X >= GridItems[i].GridX && X < GridItems[i].GridX + W &&
			Y >= GridItems[i].GridY && Y < GridItems[i].GridY + H)
		{
			return i;
		}
	}
	return INDEX_NONE;
}
```

</details>

#### UInventoryComponent::CanStack
比较物品类型和余量能否接收整摞。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L182)

~~~text
同类、可堆叠且两摞总数 ≤ 上限 → true
例：上限 10，8+2 ✓，8+3 ✗。
~~~

- 第 7 行 · `GetDefinition` · 按 ItemID 查询数据表定义。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::CanStack(const FInventoryItem& A, const FInventoryItem& B) const
{
	if (A.ItemID != B.ItemID)
	{
		return false;
	}
	const FItemDefinition* Def = GetDefinition(A.ItemID);
	if (!Def || Def->MaxStackSize <= 1)
	{
		return false;
	}
	return A.StackCount + B.StackCount <= Def->MaxStackSize;
}
```

</details>

#### UInventoryComponent::FindFirstFit
逐格测试候选左上角，找到就返回坐标。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L196)

~~~text
保持当前朝向 → 按扫描顺序试每个左上角 → 首个通过位置写入 OutX、OutY
扫完仍无 → false。
~~~

- 第 4 行 · `GetEffectiveSize` · 根据 bRotated 把基础尺寸换算为实际宽高。
- 第 9 行 · `CanPlaceInGrid` · 以无忽略项的方式检查网格位置。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::FindFirstFit(const FInventoryItem& Item, int32& OutX, int32& OutY) const
{
	int32 W = 0, H = 0;
	GetEffectiveSize(Item, W, H);
	for (int32 Y = 0; Y + H <= GridHeight; ++Y)
	{
		for (int32 X = 0; X + W <= GridWidth; ++X)
		{
			if (CanPlaceInGrid(Item.ItemID, Item.bRotated, X, Y))
			{
				OutX = X;
				OutY = Y;
				return true;
			}
		}
	}
	return false;
}
```

</details>

#### UInventoryComponent::RemoveItemByUID
按 UID 取出实例并移除，保留原信息供转移或回滚。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L217)

~~~text
给定 UID → 查找并保存原实例 → 从网格移除或清空槽位 → 交给调用方决定新位置。
~~~

- 第 3 行 · `FindGridItemIndex` · 按 UID 找网格数组下标。
- 第 7 行 · `RemoveAt` · 移除数组元素；其后元素的下标会前移。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::RemoveItemByUID(int32 UID, FInventoryItem& OutItem)
{
	int32 GridIdx = FindGridItemIndex(UID);
	if (GridIdx != INDEX_NONE)
	{
		OutItem = GridItems[GridIdx];
		GridItems.RemoveAt(GridIdx); // 保序移除，保证后续索引稳定
		return true;
	}

	for (FInventorySlot& Slot : Slots)
	{
		if (!Slot.Item.IsEmpty() && Slot.Item.UID == UID)
		{
			OutItem = Slot.Item;
			Slot.Item = FInventoryItem();
			return true;
		}
	}
	return false;
}
```

</details>

#### UInventoryComponent::TryAddToGrid
检查目标矩形并写入网格坐标。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L239)

~~~text
待移动实例 + 新左上角 → 校验放置 → 在副本写 Container=Grid 和新坐标 → 加入网格。
~~~

- 第 3 行 · `CanPlaceInGrid` · 以无忽略项的方式检查网格位置。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::TryAddToGrid(const FInventoryItem& Item, int32 X, int32 Y)
{
	if (!CanPlaceInGrid(Item.ItemID, Item.bRotated, X, Y))
	{
		return false;
	}
	FInventoryItem Copy = Item;
	Copy.Container = EContainerType::Grid;
	Copy.GridX = X;
	Copy.GridY = Y;
	Copy.SlotIndex = INDEX_NONE;
	GridItems.Add(Copy);
	return true;
}
```

</details>

#### UInventoryComponent::TryAddToSlot
检查槽位并写入装备记录。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L254)

~~~text
实例 + 槽号 → 校验适配与占用 → 设置槽索引 → 写入该槽。
~~~

- 第 3 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 7 行 · `DoesFitSlot` · 用槽位约束判断物品规格是否相容。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::TryAddToSlot(const FInventoryItem& Item, int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].Item.IsEmpty())
	{
		return false;
	}
	if (!DoesFitSlot(Item.ItemID, Item.bRotated, SlotIndex))
	{
		return false;
	}
	FInventoryItem Copy = Item;
	Copy.Container = EContainerType::Slot;
	Copy.SlotIndex = SlotIndex;
	Copy.GridX = 0;
	Copy.GridY = 0;
	Slots[SlotIndex].Item = Copy;
	return true;
}
```

</details>

#### UInventoryComponent::RestoreItem
根据原 Container 将失败操作中的物品放回。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L273)

~~~text
记录的 Container → Slot：写回有效槽
Grid：加回网格 → 重建该条记录的位置。
~~~

- 第 5 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。

<details><summary>展开 C++ 实现</summary>

```cpp
void UInventoryComponent::RestoreItem(const FInventoryItem& Item)
{
	if (Item.Container == EContainerType::Slot)
	{
		if (Slots.IsValidIndex(Item.SlotIndex))
		{
			Slots[Item.SlotIndex].Item = Item;
		}
	}
	else
	{
		GridItems.Add(Item);
	}
}
```

</details>

#### UInventoryComponent::CanPlaceInGrid
以无忽略项的方式检查网格位置。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L290)

~~~text
ItemID + 朝向 + 坐标 → FitsGrid，忽略项为空 → 返回是否能占据整块矩形。
~~~

- 第 3 行 · `FitsGrid` · 检查边界，再与现有矩形逐一比较，跳过 IgnoreUID。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::CanPlaceInGrid(FName ItemID, bool bRotated, int32 X, int32 Y) const
{
	return FitsGrid(ItemID,bRotated,X,Y,INDEX_NONE);
}
```

</details>

#### UInventoryComponent::FitsGrid
检查边界，再与现有矩形逐一比较，跳过 IgnoreUID。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L295)

左上角、旋转后宽高 → 越界即拒绝 → 逐一跳过 IgnoreUID 并查矩形碰撞 → 都通过才允许。

~~~text
同一把短剑，从 (2,2) 开始放。背包 5 列 × 4 行，坐标从 0 开始。
· 空格    S 短剑    # 已有物品

       竖放 1×3             横放 3×1
      x 0 1 2 3 4           x 0 1 2 3 4
y=0     · · · · ·             · · · · ·
y=1     · · · · ·             · · · · ·
y=2     · · S · ·             · · S S S
y=3     · · S · #             · · · · #
边界 ───────────────      ───────────────
y=4         S  ✗              通过 ✓

竖放先在边界判断退出。横放才继续检查 #；两件物品只贴边。
~~~

- 第 3 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 22 行 · `GetEffectiveSize` · 根据 bRotated 把基础尺寸换算为实际宽高。
- 第 23 行 · `RectOverlap` · 在 X 和 Y 两轴同时测试矩形是否重叠。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::FitsGrid(FName ItemID,bool bRotated,int32 X,int32 Y,int32 IgnoreUID) const
{
    const FItemDefinition* Def = GetDefinition(ItemID);
	if (!Def)
	{
		return false;
	}
	int32 W = bRotated ? Def->SizeY : Def->SizeX;
	int32 H = bRotated ? Def->SizeX : Def->SizeY;

	// 边界检查
	if (W <= 0 || H <= 0 || X < 0 || Y < 0 || X > GridWidth-W || Y > GridHeight-H)
	{
		return false;
	}

	// 重叠检查：与每个已放物品的矩形比对
	for (const FInventoryItem& Other : GridItems)
	{
		if(Other.UID==IgnoreUID) continue;
		int32 OW = 0, OH = 0;
		GetEffectiveSize(Other, OW, OH);
		if (RectOverlap(X, Y, W, H, Other.GridX, Other.GridY, OW, OH))
		{
			return false;
		}
	}
	return true;
}
```

</details>

#### UInventoryComponent::DoesFitSlot
用槽位约束判断物品规格是否相容。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L325)

~~~text
先验证槽号和定义 → 计算当前方向尺寸 → 依槽位的规格与物品条件决定适配结果。
~~~

- 第 3 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 8 行 · `GetDefinition` · 按 ItemID 查询数据表定义。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::DoesFitSlot(FName ItemID, bool bRotated, int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}
	const FInventorySlot& Slot = Slots[SlotIndex];
	const FItemDefinition* Def = GetDefinition(ItemID);
	if (!Def)
	{
		return false;
	}
	int32 W = bRotated ? Def->SizeY : Def->SizeX;
	int32 H = bRotated ? Def->SizeX : Def->SizeY;
	return W > 0 && H > 0 && W <= Slot.SizeX && H <= Slot.SizeY && Def->Type == Slot.AcceptedType && (Def->RequiredSlot.IsNone() || Def->RequiredSlot==Slot.SlotName);
}
```

</details>

#### UInventoryComponent::CanPlaceInSlot
在槽位适配基础上检查是否可占用。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L342)

~~~text
目标槽可适配 + 槽内有无既有实例 → 给出此物能否直接放入空槽。
~~~

- 第 3 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 7 行 · `DoesFitSlot` · 用槽位约束判断物品规格是否相容。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::CanPlaceInSlot(FName ItemID, bool bRotated, int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].Item.IsEmpty())
	{
		return false;
	}
	return DoesFitSlot(ItemID, bRotated, SlotIndex);
}
```

</details>

#### UInventoryComponent::AddItemToGrid
构造带新 UID 的网格实例并返回结果。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L353)

~~~text
新物品 ID + 数量 + 坐标 → 检查参数和占位 → 建立网格实例并分配 UID → 返回新 UID。
~~~

- 第 3 行 · `CanPlaceInGrid` · 以无忽略项的方式检查网格位置。
- 第 17 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 UInventoryComponent::AddItemToGrid(FName ItemID, int32 X, int32 Y, int32 StackCount, bool bRotated)
{
	if (!CanPlaceInGrid(ItemID, bRotated, X, Y))
	{
		return -1;
	}
	FInventoryItem Item;
	Item.UID = NextUID++;
	Item.ItemID = ItemID;
	Item.Container = EContainerType::Grid;
	Item.GridX = X;
	Item.GridY = Y;
	Item.StackCount = StackCount;
	Item.bRotated = bRotated;
	GridItems.Add(Item);

	OnInventoryChanged.Broadcast();
	return Item.UID;
}
```

</details>

#### UInventoryComponent::AddItemToSlot
创建新实例放进指定槽。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L373)

~~~text
新物品 + 槽号 → 检查参数及槽 → 成功将新 UID 写到装备槽，失败返回 INDEX_NONE。
~~~

- 第 3 行 · `CanPlaceInSlot` · 在槽位适配基础上检查是否可占用。
- 第 15 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 UInventoryComponent::AddItemToSlot(FName ItemID, int32 SlotIndex, int32 StackCount)
{
	if (!CanPlaceInSlot(ItemID, false, SlotIndex))
	{
		return -1;
	}
	FInventoryItem Item;
	Item.UID = NextUID++;
	Item.ItemID = ItemID;
	Item.Container = EContainerType::Slot;
	Item.SlotIndex = SlotIndex;
	Item.StackCount = StackCount;
	Slots[SlotIndex].Item = Item;

	OnInventoryChanged.Broadcast();
	return Item.UID;
}
```

</details>

#### UInventoryComponent::AddItemAuto
构造试放实例，找空位并加入网格。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L391)

~~~text
按物品尺寸试找位置 → 空间合适则调用 AddItemToGrid → 返回具体 UID
找不到时返回 INDEX_NONE。
~~~

- 第 8 行 · `FindFirstFit` · 逐格测试候选左上角，找到就返回坐标。
- 第 13 行 · `AddItemToGrid` · 构造带新 UID 的网格实例并返回结果。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 UInventoryComponent::AddItemAuto(FName ItemID, int32 StackCount)
{
	FInventoryItem Probe;
	Probe.ItemID = ItemID;
	Probe.StackCount = StackCount;

	int32 X = 0, Y = 0;
	if (!FindFirstFit(Probe, X, Y))
    {
        Probe.bRotated=true;
        if (!FindFirstFit(Probe,X,Y)) return INDEX_NONE;
    }
    return AddItemToGrid(ItemID,X,Y,StackCount,Probe.bRotated);
}
```

</details>

#### UInventoryComponent::PlaceItem
把已有实例移动到给定格，处理旧位置与放置失败。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L406)

~~~text
已有 UID → 找原位置 → 尝试目标坐标 → 成功采用新位置，失败恢复原实例。
~~~

- 第 5 行 · `RemoveItemByUID` · 按 UID 取出实例并移除，保留原信息供转移或回滚。
- 第 10 行 · `FindGridItemAtPoint` · 按坐标定位覆盖该格的物品。
- 第 14 行 · `TryAddToGrid` · 检查目标矩形并写入网格坐标。
- 第 16 行 · `Broadcast` · 通知监听者重新读取已变化的状态。
- 第 19 行 · `RestoreItem` · 根据原 Container 将失败操作中的物品放回。
- 第 33 行 · `CanStack` · 比较物品类型和余量能否接收整摞。
- 第 42 行 · `RemoveAt` · 移除数组元素；其后元素的下标会前移。
- 第 54 行 · `TryAddToSlot` · 检查槽位并写入装备记录。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::PlaceItem(int32 UID, int32 X, int32 Y)
{
	// 先把来源从任意容器移除（之后所有判定都不再和它自己冲突）
	FInventoryItem Src;
	if (!RemoveItemByUID(UID, Src))
	{
		return false;
	}

	int32 TargetIndex = FindGridItemAtPoint(X, Y);
	if (TargetIndex == INDEX_NONE)
	{
		// 空位：直接放
		if (TryAddToGrid(Src, X, Y))
		{
			OnInventoryChanged.Broadcast();
			return true;
		}
		RestoreItem(Src);
		return false;
	}

	FInventoryItem Tgt = GridItems[TargetIndex];

	// 落在自己身上：无操作
	if (Tgt.UID == Src.UID)
	{
		RestoreItem(Src);
		return true;
	}

	// 同种可堆叠：合并
	if (CanStack(Tgt, Src))
	{
		Tgt.StackCount += Src.StackCount;
		GridItems[TargetIndex] = Tgt;
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 交换：把目标也移除，双向验证（尺寸 + 剩余空间）
	GridItems.RemoveAt(TargetIndex);

	bool bSrcPlaced = false;
	bool bTgtPlaced = false;

	if (Src.Container == EContainerType::Slot)
	{
		// 槽 → 网格：Src 去 Tgt 的格子，Tgt 去 Src 的原槽位
		int32 SrcSlot = Src.SlotIndex;
		bSrcPlaced = TryAddToGrid(Src, Tgt.GridX, Tgt.GridY);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToSlot(Tgt, SrcSlot);
		}
	}
	else
	{
		// 网格 ↔ 网格：互换左上角位置
		int32 SrcX = Src.GridX;
		int32 SrcY = Src.GridY;
		bSrcPlaced = TryAddToGrid(Src, Tgt.GridX, Tgt.GridY);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToGrid(Tgt, SrcX, SrcY);
		}
	}

	if (bSrcPlaced && bTgtPlaced)
	{
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 有一边放不下：整体回滚
	FInventoryItem Dummy;
	if (bSrcPlaced)
	{
		RemoveItemByUID(Src.UID, Dummy);
	}
	if (bTgtPlaced)
	{
		RemoveItemByUID(Tgt.UID, Dummy);
	}
	RestoreItem(Src);
	RestoreItem(Tgt);
	return false;
}
```

</details>

#### UInventoryComponent::PlaceItemInSlot
将指定 UID 移至装备槽并处理原位置。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L495)

~~~text
已有实例 → 验证目标槽 → 处理原占位再试放 → 失败时恢复原位置。
~~~

- 第 3 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 9 行 · `RemoveItemByUID` · 按 UID 取出实例并移除，保留原信息供转移或回滚。
- 第 15 行 · `DoesFitSlot` · 用槽位约束判断物品规格是否相容。
- 第 17 行 · `RestoreItem` · 根据原 Container 将失败操作中的物品放回。
- 第 24 行 · `TryAddToSlot` · 检查槽位并写入装备记录。
- 第 26 行 · `Broadcast` · 通知监听者重新读取已变化的状态。
- 第 58 行 · `TryAddToGrid` · 检查目标矩形并写入网格坐标。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::PlaceItemInSlot(int32 UID, int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}

	FInventoryItem Src;
	if (!RemoveItemByUID(UID, Src))
	{
		return false;
	}

	// 尺寸/类型不匹配，直接回滚
	if (!DoesFitSlot(Src.ItemID, Src.bRotated, SlotIndex))
	{
		RestoreItem(Src);
		return false;
	}

	if (Slots[SlotIndex].Item.IsEmpty())
	{
		// 空槽：直接放
		if (TryAddToSlot(Src, SlotIndex))
		{
			OnInventoryChanged.Broadcast();
			return true;
		}
		RestoreItem(Src);
		return false;
	}

	// 槽位已被占：交换
	FInventoryItem Tgt = Slots[SlotIndex].Item;
	Slots[SlotIndex].Item = FInventoryItem();

	bool bSrcPlaced = false;
	bool bTgtPlaced = false;

	if (Src.Container == EContainerType::Slot)
	{
		// 槽 ↔ 槽：互换
		int32 SrcSlot = Src.SlotIndex;
		bSrcPlaced = TryAddToSlot(Src, SlotIndex);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToSlot(Tgt, SrcSlot);
		}
	}
	else
	{
		// 网格 → 槽：Tgt 去 Src 的原网格位置
		int32 SrcX = Src.GridX;
		int32 SrcY = Src.GridY;
		bSrcPlaced = TryAddToSlot(Src, SlotIndex);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToGrid(Tgt, SrcX, SrcY);
		}
	}

	if (bSrcPlaced && bTgtPlaced)
	{
		OnInventoryChanged.Broadcast();
		return true;
	}

	FInventoryItem Dummy;
	if (bSrcPlaced)
	{
		RemoveItemByUID(Src.UID, Dummy);
	}
	if (bTgtPlaced)
	{
		RemoveItemByUID(Tgt.UID, Dummy);
	}
	RestoreItem(Src);
	RestoreItem(Tgt);
	return false;
}
```

</details>

#### UInventoryComponent::RotateItem
对已有网格物品尝试改变朝向，验证新占位。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L576)

~~~text
实际网格的剑 → 暂时移除自身 → 原坐标试放横剑 → 成功保留新朝向，失败翻回并恢复。
~~~

- 第 3 行 · `FindGridItemIndex` · 按 UID 找网格数组下标。
- 第 12 行 · `RemoveAt` · 移除数组元素；其后元素的下标会前移。
- 第 13 行 · `CanPlaceInGrid` · 以无忽略项的方式检查网格位置。
- 第 16 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

**代入一次执行。** 这条路径直接操作真实网格。先复制记录并翻转副本，再临时从 GridItems 移除原记录，以免旧矩形挡住自己。在原左上角试放成功才广播；失败时再翻转一次并放回。拖拽中的 R 走界面的 Turn，只改预览，直到松手才进入实际转移。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::RotateItem(int32 UID)
{
	int32 GridIdx = FindGridItemIndex(UID);
	if (GridIdx == INDEX_NONE)
	{
		return false;
	}

	FInventoryItem Item = GridItems[GridIdx];
	Item.bRotated = !Item.bRotated;

	GridItems.RemoveAt(GridIdx);
	if (CanPlaceInGrid(Item.ItemID, Item.bRotated, Item.GridX, Item.GridY))
	{
		GridItems.Add(Item);
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 旋转后放不下：回滚
	Item.bRotated = !Item.bRotated;
	GridItems.Add(Item);
	return false;
}
```

</details>

#### UInventoryComponent::DropItem
按 UID 移出物品并返回掉出的实例。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L601)

~~~text
UID → 从组件移除并返回物品实例 → 生成地面对象是调用方后续工作。
~~~

- 第 4 行 · `RemoveItemByUID` · 按 UID 取出实例并移除，保留原信息供转移或回滚。
- 第 6 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
FInventoryItem UInventoryComponent::DropItem(int32 UID)
{
	FInventoryItem Item;
	if (RemoveItemByUID(UID, Item))
	{
		OnInventoryChanged.Broadcast();
		return Item;
	}
	return FInventoryItem();
}
```

</details>

#### UInventoryComponent::ClearInventory
清空网格与槽位中的物品。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L624)

~~~text
清理前 [网格物品 + 装备槽物品] → 清理后 [空网格 + 空槽] → 刷新监听者。
~~~

- 第 5 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
void UInventoryComponent::ClearInventory()
{
 GridItems.Empty();
 for (FInventorySlot& Entry: Slots) Entry.Item=FInventoryItem();
 OnInventoryChanged.Broadcast();
}
```

</details>

#### operator==
比较目标容器、格子和槽是否都是同一命中。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L38)

~~~text
旧命中与新命中逐项比 Bag、Cell、Slot → 三者都相同才相等
仅改变槽位也会触发重新预览。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool operator==(const FGridHit& Other)const{return Bag==Other.Bag && Cell==Other.Cell && Slot==Other.Slot;}
```

</details>

#### Construct
保存面板需要的子系统、背包和关闭委托。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L44)

~~~text
接收档案、背包与关闭回调 → 保存控件运行上下文 → 后续命中与绘制从这些引用取数据。
~~~

- 第 2 行 · `UpdateNearby` · 更新附近可访问的掉落物。

<details><summary>展开 C++ 实现</summary>

```cpp
void Construct(const FArguments&,URuinsQuests* Q,UInventoryComponent* Bag,FSimpleDelegate Done)
 {Profile=Q;Pack=Bag;Close=Done;bAtCamp=Bag==Q->CampPack;Player=Cast<ARuinsMapCharacter>(Bag->GetOwner());UpdateNearby();}
```

</details>

#### SupportsKeyboardFocus
让格子控件可取得键盘焦点。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L46)

~~~text
Slate 查询能否聚焦 → true → 控件获得焦点后可收到 R、Esc 等键盘事件。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
virtual bool SupportsKeyboardFocus()const override{return true;}
```

</details>

#### ComputeDesiredSize
报告布局所需尺寸。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L47)

~~~text
布局系统请求期望大小 → 返回 (900,590) → 作为布局尺寸依据。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
virtual FVector2D ComputeDesiredSize(float)const override{return {900,590};}
```

</details>

#### AttachDesign
连接 UMG 布局中的操作和区域。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L62)

~~~text
查找设计器区域 → 绑定入库操作 → 营地再绑定升级与滚动条 → 刷新标题。
~~~

- 第 14 行 · `RefreshCaption` · 同步容量、状态和提示文字。

<details><summary>展开 C++ 实现</summary>

```cpp
void AttachDesign(UStorageScreen* InDesign)
 {
    Design=InDesign;
    SourceCaption=InDesign->SourceTitle->GetText().ToString();
    for(int i=0;i<Pack->Slots.Num();++i)
        EquipmentRegions.Add(InDesign->GetWidgetFromName(FName(*FString::Printf(TEXT("Equip%d"),i))));
    InDesign->DepositAction=FSimpleDelegate::CreateSP(this,&SStorageGrid::Deposit);
    if(bAtCamp){
        InDesign->UpgradeAction=FSimpleDelegate::CreateSP(this,&SStorageGrid::UpgradeStorage);
        if(auto* Host=Cast<UNativeWidgetHost>(InDesign->GetWidgetFromName(TEXT("WarehouseScrollBar")))){
            Host->SetContent(SAssignNew(Bar,SScrollBar).AlwaysShowScrollbar(true).OnUserScrolled(this,&SStorageGrid::ScrollTo));
        }
    }
    RefreshCaption();
 }
```

</details>

#### RefreshCaption
同步容量、状态和提示文字。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L96)

~~~text
营地：Scroll=0、可见9行 → 标题从第1行起
搜索箱子：用 LootLabel → 标题随上下文切换。
~~~

- 第 7 行 · `UpgradeLabel` · 把等级、费用和升级效果组织成文字。
- 第 8 行 · `FacilityLevel` · 按设施枚举取得对应等级。
- 第 8 行 · `UpgradeRequirements` · 读取下一级材料表，对照仓库持有数生成提示。
- 第 12 行 · `LootLabel` · 生成容器显示名称。

<details><summary>展开 C++ 实现</summary>

```cpp
void RefreshCaption()
 {
    if(!Design.IsValid())return;
    if(bAtCamp){
        const float Rows=FMath::Max(1,Profile->Warehouse->GridHeight);
        if(Bar)Bar->SetState(Scroll/Rows,FMath::Min(1.f,VisibleRows/Rows));
        if(auto* Label=Cast<UTextBlock>(Design->GetWidgetFromName(TEXT("UpgradeText"))))Label->SetText(FText::FromString(Profile->UpgradeLabel(ECampFacility::Storage)));
        if(auto* Button=Cast<UButton>(Design->GetWidgetFromName(TEXT("UpgradeButton")))){Button->SetIsEnabled(Profile->FacilityLevel(ECampFacility::Storage)<3); Button->SetToolTipText(FText::FromString(Profile->UpgradeRequirements(ECampFacility::Storage)));}
    }
    FString S=SourceCaption;
    if(bAtCamp)S+=FString::Printf(TEXT("   %d–%d / %d"),Scroll+1,FMath::Min(Scroll+VisibleRows,Profile->Warehouse->GridHeight),Profile->Warehouse->GridHeight);
    else if(Player.IsValid())if(auto Chest=Player->SearchedChest.Get())S=Chest->LootLabel();
    Design->SourceTitle->SetText(FText::FromString(S));
 }
```

</details>

#### Bounds
换算设计器区域的屏幕矩形。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L111)

~~~text
区域本地角点 → 转成绝对坐标 → 转成宿主本地坐标 → 算出原点和尺寸
区域缺失/不可见则给零矩形。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
FPanelRect Bounds(const UWidget* Widget)const
 {
    if(!Widget || !Widget->IsVisible())return {{0,0},{0,0}};
    const auto& Region=Widget->GetCachedGeometry();
    const auto& Host=GetCachedGeometry();
    FVector2D A=Host.AbsoluteToLocal(Region.LocalToAbsolute(FVector2D::ZeroVector));
    FVector2D B=Host.AbsoluteToLocal(Region.LocalToAbsolute(Region.GetLocalSize()));
    return {A,B-A};
 }
```

</details>

#### SourceBounds
取得来源栏显示边界。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L120)

~~~text
已挂 UMG → 取 SourceRegion 的真实边界
备用布局 → 按营地或局内的默认位置造矩形。
~~~

- 第 3 行 · `Bounds` · 换算设计器区域的屏幕矩形。

<details><summary>展开 C++ 实现</summary>

```cpp
FPanelRect SourceBounds()const
 {
    if(Design.IsValid())return Bounds(Design->SourceRegion);
    return {{bAtCamp?505.:520.,100},{8*Tile,VisibleRows*Tile}};
 }
```

</details>

#### DropHit
判断鼠标是否落入丢弃目标区。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L125)

~~~text
鼠标点 P + 丢弃区域矩形 → Inside → true 表示本次命中丢弃区。
~~~

- 第 3 行 · `Inside` · 判断鼠标点是否位于矩形内。
- 第 4 行 · `Bounds` · 换算设计器区域的屏幕矩形。

<details><summary>展开 C++ 实现</summary>

```cpp
bool DropHit(FVector2D P)const
 {
    if(!Design.IsValid())return Inside(P,{520,505},{350,40});
    auto R=Bounds(Design->DropZone);return Inside(P,R.Origin,R.Extent);
 }
```

</details>

#### Areas
组装当前可见的网格区域。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L130)

~~~text
背包、保险、装备、外部区域 → 各自计算起点和步长 → 生成供绘制与鼠标命中共用的区域表。
~~~

- 第 7 行 · `Bounds` · 换算设计器区域的屏幕矩形。

<details><summary>展开 C++ 实现</summary>

```cpp
TArray<FGridArea> Areas()const
 {
    TArray<FGridArea> Out;
    if(!Profile.IsValid() || !Pack.IsValid())return Out;
    if(Design.IsValid()){
        auto Add=[&](UInventoryComponent* Bag,UWidget* Region,int Rows,int Cols,int Slot,int First,int LayoutCols,int LayoutRows){
            auto R=Bounds(Region);
            double Step=FMath::Min(R.Extent.X/FMath::Max(LayoutCols,1),R.Extent.Y/FMath::Max(LayoutRows,1));
            if(Step>0)Out.Add({Bag,R.Origin,First,Rows,Cols,Slot,Step});
        };
        Add(Pack.Get(),Design->PackRegion,Pack->GridHeight,Pack->GridWidth,-1,0,Pack->GridWidth,Pack->GridHeight);
        Add(Profile->Safe,Design->SafeRegion,Profile->Safe->GridHeight,Profile->Safe->GridWidth,-1,0,Profile->Safe->GridWidth,Profile->Safe->GridHeight);
        for(int i=0;i<EquipmentRegions.Num();++i)Add(Pack.Get(),EquipmentRegions[i].Get(),1,3,i,0,3,1);
        UInventoryComponent* External=bAtCamp?Profile->Warehouse.Get():nullptr;
        if(!bAtCamp && Player.IsValid())if(auto C=Player->SearchedChest.Get())External=C->Loot;
        if(External)Add(External,Design->SourceRegion,bAtCamp?FMath::Min(VisibleRows,External->GridHeight):External->GridHeight,External->GridWidth,-1,bAtCamp?Scroll:0,8,VisibleRows);
        return Out;
    }
    if(!bAtCamp){
        Out.Add({Pack.Get(),{210,100},0,Pack->GridHeight,Pack->GridWidth,-1});
        Out.Add({Profile->Safe,{24,385},0,Profile->Safe->GridHeight,Profile->Safe->GridWidth,-1});
        for(int i=0;i<Pack->Slots.Num();++i)Out.Add({Pack.Get(),{24.,100.+i*55},0,1,3,i});
        if(Player.IsValid())if(auto Chest=Player->SearchedChest.Get())
            Out.Add({Chest->Loot,{520,100},0,Chest->Loot->GridHeight,Chest->Loot->GridWidth,-1});
        return Out;
    }
    Out.Add({Pack.Get(),{24,100},0,Pack->GridHeight,Pack->GridWidth,-1});
    Out.Add({Profile->Safe,{310,100},0,Profile->Safe->GridHeight,Profile->Safe->GridWidth,-1});
    for(int i=0;i<Pack->Slots.Num();++i)
        Out.Add({Pack.Get(),{24.+(i%2)*145,418.+(i/2)*57},0,1,3,i});
    if(bAtCamp)Out.Add({Profile->Warehouse,{505,100},Scroll,VisibleRows,Profile->Warehouse->GridWidth,-1});
    return Out;
 }
```

</details>

#### Size
将行列数换成区域像素尺寸。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L163)

~~~text
列数×步长 = 像素宽，行数×步长 = 像素高。例：3列×2行、步长44 → 132×88。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
static FVector2D Size(const FGridArea& A){return {A.Cols*A.Step,A.Rows*A.Step};}
```

</details>

#### Inside
判断鼠标点是否位于矩形内。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L164)

~~~text
鼠标位置与矩形原点、尺寸比较 → 在区域内返回 true → 供区域命中函数复用。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
static bool Inside(FVector2D P,FVector2D O,FVector2D S)
 {return P.X>=O.X && P.Y>=O.Y && P.X<O.X+S.X && P.Y<O.Y+S.Y;}
```

</details>

#### Hit
根据指针定位容器、格坐标或装备槽。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L166)

~~~text
鼠标位置 → 找覆盖它的区域 → 换算该区域的行列和槽号 → 返回容器、格和槽。
~~~

- 第 3 行 · `Areas` · 组装当前可见的网格区域。
- 第 3 行 · `Inside` · 判断鼠标点是否位于矩形内。
- 第 3 行 · `Size` · 将行列数换成区域像素尺寸。

<details><summary>展开 C++ 实现</summary>

```cpp
FGridHit Hit(FVector2D P)const
 {
    for(const auto& A:Areas()) if(Inside(P,A.Origin,Size(A)))
    {
        FVector2D V=(P-A.Origin)/A.Step;
        return {A.Bag,{FMath::FloorToInt32(V.X),FMath::FloorToInt32(V.Y)+A.First},A.Slot};
    }
    return {};
 }
```

</details>

#### Extent
按预览朝向计算占格宽高。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L175)

~~~text
物品定义宽高 + 拖动中的 Rotated → 得到本次预览的宽与高
预览尺寸可与来源实例不同。
~~~

- 第 2 行 · `GetItemSize` · 从定义取得物品基础宽高。

<details><summary>展开 C++ 实现</summary>

```cpp
static FIntPoint Extent(UInventoryComponent* Bag,const FInventoryItem& I,bool Rotated)
 {int W,H;Bag->GetItemSize(I.ItemID,W,H);return Rotated?FIntPoint(H,W):FIntPoint(W,H);}
```

</details>

#### Pick
记录来源实例、朝向与鼠标在物品内的偏移。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L177)

~~~text
按中短剑中间一格 → 保存 Source、Item、Rotated 和 Grip → 物品原实例仍在来源。
~~~

- 第 4 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 8 行 · `Extent` · 按预览朝向计算占格宽高。
- 第 12 行 · `Areas` · 组装当前可见的网格区域。
- 第 13 行 · `Preview` · 先试原方向，再有条件试旋转与其它抓取点，更新 Valid。

<details><summary>展开 C++ 实现</summary>

```cpp
bool Pick(const FGridHit& H)
 {
    if(!H.Bag)return false;
    for(const auto& I:H.Bag->Contents())
    {
        if(H.Slot!=I.SlotIndex)continue;
        FIntPoint Off=H.Cell-FIntPoint(I.GridX,I.GridY);
        FIntPoint D=Extent(H.Bag,I,I.bRotated);
        if(H.Slot==-1 && (Off.X<0 || Off.Y<0 || Off.X>=D.X || Off.Y>=D.Y))continue;
        Item=I;Source=H.Bag;Rotated=I.bRotated;Grip=H.Slot==-1?Off:FIntPoint::ZeroValue;
        DragStep=Tile;
        for(const auto& Area:Areas())if(Area.Bag==H.Bag && Area.Slot==H.Slot){DragStep=Area.Step;break;}
        Last=H;Manual=false;Preview(false);return true;
    }
    return false;
 }
```

</details>

#### Turn
旋转预览并同步换算抓取偏移。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L193)

竖剑 D=(1,3)、Grip=(0,2) → 新 Grip=(0,0)、横向 3×1 → 同一个物理抓取点继续跟随指针。

~~~text
抓住剑底端，@ 表示鼠标抓住的那一格

转前          R / Turn          转后
 [S]                            [@][S][S]
 [S]            ────────►
 [@]
 Grip=(0,2)                     Grip=(0,0)

若鼠标指着背包 (3,2)，新左上角 = (3,2) − (0,0) = (3,2)。
Turn 本身只改朝向与抓取点；格子是否有效由随后的 Preview 检查。
~~~

- 第 3 行 · `Extent` · 按预览朝向计算占格宽高。

<details><summary>展开 C++ 实现</summary>

```cpp
void Turn()
 {
    const FIntPoint D=Extent(Source.Get(),Item,Rotated);
    Grip=Rotated ? FIntPoint(Grip.Y,D.X-1-Grip.X) : FIntPoint(D.Y-1-Grip.Y,Grip.X);
    Rotated=!Rotated;
 }
```

</details>

#### Fits
将目标格减抓取偏移，向目标组件查询可放性。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L199)

~~~text
目标格减 Grip → 目标左上角 → 地面合摞有余量即可预览，否则用 CanTransfer 查整件。
~~~

- 第 3 行 · `StackRoom` · 对准落点的目标堆叠，计算该摞可再接收多少。
- 第 4 行 · `CanTransfer` · 根据来源、目标槽位、形状和堆叠情况预判可转移性。

<details><summary>展开 C++ 实现</summary>

```cpp
bool Fits()const
 {
    if(Last.Bag && Last.Slot==INDEX_NONE && Source.IsValid() && Cast<ARaidGroundLoot>(Source->GetOwner()) && Last.Bag->StackRoom(Source.Get(),Item.UID,Last.Cell-Grip)>0)return true;
    return Last.Bag && Last.Bag->CanTransfer(Source.Get(),Item.UID,Rotated,Last.Slot==-1?Last.Cell-Grip:FIntPoint::ZeroValue,Last.Slot);
 }
```

</details>

#### Preview
先试原方向，再有条件试旋转与其它抓取点，更新 Valid。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L204)

试当前朝向 → 失败且允许自动旋转 → Turn 再试 → 再试不同抓取偏移 → 均失败恢复朝向并标无效。

~~~text
当前方向 Fits？
 ├─ ✓ → Valid=true，结束
 └─ ✗ → 有目标、Auto=true 且 Manual=false？
          ├─ 否 → 保留玩家方向，Valid=false
          └─ 是 → Turn → 再 Fits
                          ├─ ✓ → 保留新方向和抓取点
                          └─ ✗ → 网格内再试物品上的其它抓取点
                                   ├─ ✓ → 采用找到的偏移
                                   └─ ✗ → 恢复抓取点和朝向
~~~

- 第 4 行 · `Fits` · 将目标格减抓取偏移，向目标组件查询可放性。
- 第 7 行 · `Turn` · 旋转预览并同步换算抓取偏移。
- 第 12 行 · `Extent` · 按预览朝向计算占格宽高。

<details><summary>展开 C++ 实现</summary>

```cpp
void Preview(bool Auto)
 {
    Invalidate(EInvalidateWidgetReason::Paint);
    Valid=Fits();
    if(!Valid && Last.Bag && Auto && !Manual)
    {
        Turn();
        Valid=Fits();
        if(!Valid && Last.Slot==INDEX_NONE)
        {
            const FIntPoint OriginalGrip=Grip;
            const FIntPoint D=Extent(Source.Get(),Item,Rotated);
            for(int y=0;y<D.Y && !Valid;y++)for(int x=0;x<D.X && !Valid;x++)
            {
                Grip={x,y};Valid=Fits();
            }
            if(!Valid) Grip=OriginalGrip;
        }
        if(!Valid)Turn();
    }
 }
```

</details>

#### Move
更新鼠标位置，跨目标时清除手动锁并重算。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L225)

~~~text
位置变化 → Hit → 同一命中只更新指针
命中格/槽/容器变了 → Manual=false → Preview(true)。
~~~

- 第 3 行 · `Hit` · 根据指针定位容器、格坐标或装备槽。
- 第 4 行 · `Preview` · 先试原方向，再有条件试旋转与其它抓取点，更新 Valid。

<details><summary>展开 C++ 实现</summary>

```cpp
void Move(FVector2D P)
 {
    Pointer=P;Invalidate(EInvalidateWidgetReason::Paint);FGridHit NewHit=Hit(P);
    if(!(NewHit==Last)){Last=NewHit;Manual=false;Preview(true);}
 }
```

</details>

#### Cancel
清空拖拽状态并归还鼠标捕获。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L230)

~~~text
拖动中按取消 → 清空 Source 与 Valid → 释放鼠标捕获 → 来源库存仍保留物品。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
FReply Cancel(){Source.Reset();Valid=false;Invalidate(EInvalidateWidgetReason::Paint);return FReply::Handled().ReleaseMouseCapture();}
```

</details>

#### OnMouseButtonDown
命中按钮或物品后分派操作，拖拽时捕获鼠标。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L231)

~~~text
鼠标按下 → 先识别面板操作区 → 命中物品则 Pick → 建立拖动预览与鼠标捕获。
~~~

- 第 5 行 · `Inside` · 判断鼠标点是否位于矩形内。
- 第 5 行 · `ExecuteIfBound` · 仅在宿主已绑定回调时触发操作。
- 第 7 行 · `DepositAll` · 遍历营地包网格逐件尝试入库，最后统一保存，写盘失败恢复快照。
- 第 8 行 · `GetGridItems` · 返回网格物品数组。
- 第 10 行 · `SourceBounds` · 取得来源栏显示边界。
- 第 13 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 14 行 · `Reachable` · 用角色位置与遮挡判定掉落物是否可达。
- 第 14 行 · `Pick` · 记录来源实例、朝向与鼠标在物品内的偏移。
- 第 17 行 · `Hit` · 根据指针定位容器、格坐标或装备槽。

<details><summary>展开 C++ 实现</summary>

```cpp
virtual FReply OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E)override
 {
    if(E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Unhandled();
    Pointer=G.AbsoluteToLocal(E.GetScreenSpacePosition());
    if(!Design.IsValid() && Inside(Pointer,{786,14},{95,45})){Close.ExecuteIfBound();return FReply::Handled();}
    if(!Design.IsValid() && bAtCamp && Inside(Pointer,{505,514},{158,38})){
        bool Saved=Profile->DepositAll();Invalidate(EInvalidateWidgetReason::Paint);
        Message=Saved?(Pack->GetGridItems().IsEmpty()?TEXT("已全部入库"):TEXT("剩余物品没有合适的空位")):Profile->Error;
        return FReply::Handled().SetUserFocus(AsShared());}
    const auto Right=SourceBounds();
    if(!bAtCamp && Inside(Pointer,Right.Origin,Right.Extent)){
        int Row=Scroll+FMath::FloorToInt((Pointer.Y-Right.Origin.Y)/(Right.Extent.Y/VisibleRows));
        if(Player.IsValid() && Player->SearchedChest.IsExplicitlyNull() && Nearby.IsValidIndex(Row))
            if(auto Ground=Nearby[Row].Get();Ground && Ground->Reachable(Player.Get()) && Pick({Ground->Items,{0,0},INDEX_NONE}))
                return FReply::Handled().CaptureMouse(AsShared()).SetUserFocus(AsShared());
    }
    if(Pick(Hit(Pointer)))return FReply::Handled().CaptureMouse(AsShared()).SetUserFocus(AsShared());
    return FReply::Handled().SetUserFocus(AsShared());
 }
```

</details>

#### OnMouseMove
移动指针并刷新预览。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L250)

~~~text
鼠标事件给出屏幕点 → 转为控件本地点 → Move → 预览跟随鼠标。
~~~

- 第 2 行 · `Move` · 更新鼠标位置，跨目标时清除手动锁并重算。

<details><summary>展开 C++ 实现</summary>

```cpp
virtual FReply OnMouseMove(const FGeometry& G,const FPointerEvent& E)override
 {if(Source.IsValid())Move(G.AbsoluteToLocal(E.GetScreenSpacePosition()));return FReply::Handled();}
```

</details>

#### OnMouseButtonUp
检查最终落点，执行丢弃或转移并结束拖动。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L252)

~~~text
松手 → 更新最后命中 → 丢弃区走 DropAtFeet，有效格走 TransferItem → 清理拖动态。
~~~

- 第 4 行 · `Move` · 更新鼠标位置，跨目标时清除手动锁并重算。
- 第 5 行 · `DropHit` · 判断鼠标是否落入丢弃目标区。
- 第 6 行 · `DropAtFeet` · 检查来源和角色位置，将指定实例转为脚下的地面掉落。
- 第 7 行 · `TransferItem` · 复核两边访问权，拍快照，转移后按需存档；失败还原，成功同步点位。
- 第 8 行 · `RefreshCaption` · 同步容量、状态和提示文字。
- 第 10 行 · `Cancel` · 清空拖拽状态并归还鼠标捕获。

<details><summary>展开 C++ 实现</summary>

```cpp
virtual FReply OnMouseButtonUp(const FGeometry& G,const FPointerEvent& E)override
 {
    if(E.GetEffectingButton()==EKeys::LeftMouseButton && Source.IsValid()){
        Move(G.AbsoluteToLocal(E.GetScreenSpacePosition()));
        if(Player.IsValid() && DropHit(Pointer)){
            if(!Player->DropAtFeet(Source.Get(),Item.UID))Message=TEXT("无法丢弃此物品");
        }else if(Valid && !Profile->TransferItem(Source.Get(),Item.UID,Last.Bag,Rotated,Last.Slot==-1?Last.Cell-Grip:FIntPoint::ZeroValue,Last.Slot))Message=Profile->Error;
        if(bAtCamp)RefreshCaption();
        if(Design.IsValid() && !Message.IsEmpty())Design->HintText->SetText(FText::FromString(Message));
        return Cancel();
    }
    return FReply::Handled();
 }
```

</details>

#### OnMouseCaptureLost
失去捕获时清理拖拽显示。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L265)

~~~text
捕获意外丢失 → Source 清空、Valid=false → 请求重绘 → 消除遗留拖影。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
virtual void OnMouseCaptureLost(const FCaptureLostEvent&)override{Source.Reset();Valid=false;Invalidate(EInvalidateWidgetReason::Paint);}
```

</details>

#### OnKeyDown
处理旋转、取消及关闭等按键。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L266)

~~~text
拖动 + R 首次按下 → Turn、Manual=true、Preview(false)
取消键 → 清理拖动或关闭面板。
~~~

- 第 4 行 · `Turn` · 旋转预览并同步换算抓取偏移。
- 第 4 行 · `Preview` · 先试原方向，再有条件试旋转与其它抓取点，更新 Valid。
- 第 6 行 · `Cancel` · 清空拖拽状态并归还鼠标捕获。
- 第 7 行 · `ExecuteIfBound` · 仅在宿主已绑定回调时触发操作。

<details><summary>展开 C++ 实现</summary>

```cpp
virtual FReply OnKeyDown(const FGeometry&,const FKeyEvent& E)override
 {
    if(E.GetKey()==EKeys::R && Source.IsValid()){
        if(!E.IsRepeat()){Turn();Manual=true;Preview(false);}return FReply::Handled();}
    if(E.GetKey()==EKeys::Escape || E.GetKey()==EKeys::Tab){
        if(Source.IsValid() && E.GetKey()==EKeys::Escape)return Cancel();
        if(!E.IsRepeat())Close.ExecuteIfBound();return FReply::Handled().ReleaseMouseCapture();}
    return FReply::Handled();
 }
```

</details>

#### OnPaint
从区域、物品、占格和拖拽状态绘制面板。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L290)

~~~text
区域矩形与物品占位 → 绘制底格与已有物品 → 叠加当前拖动预览 → 返回绘制层号。
~~~

- 第 17 行 · `LootLabel` · 生成容器显示名称。
- 第 19 行 · `SourceBounds` · 取得来源栏显示边界。
- 第 22 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 24 行 · `GetGridItems` · 返回网格物品数组。
- 第 25 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 28 行 · `Clamp` · 将值限制在给定上下限内。
- 第 69 行 · `Areas` · 组装当前可见的网格区域。
- 第 70 行 · `Size` · 将行列数换成区域像素尺寸。
- 第 79 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 81 行 · `Extent` · 按预览朝向计算占格宽高。

<details><summary>展开 C++ 实现</summary>

```cpp
virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,int32 L,const FWidgetStyle&,bool)const override
 {
    auto Geo=[&](FVector2D P,FVector2D S){return G.ToPaintGeometry(FVector2f(S),FSlateLayoutTransform(FVector2f(P)));};
    auto Box=[&](FVector2D P,FVector2D S,FLinearColor C,int Layer){FSlateDrawElement::MakeBox(Out,L+Layer,Geo(P,S),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,C);};
    auto Text=[&](FVector2D P,const FString& S,int Font,int Layer){FSlateDrawElement::MakeText(Out,L+Layer,Geo(P,{850,48}),S,FCoreStyle::GetDefaultFontStyle("Regular",Font),ESlateDrawEffect::None,Design.IsValid()?Design->ItemTextColor:FLinearColor(.93,.88,.74));};
    if(!Design.IsValid())Box({0,0},{900,590},FLinearColor(.023,.039,.043,1),0);
    if(!Profile.IsValid() || !Pack.IsValid())return L+1;
    if(!Design.IsValid()){Text({24,18},bAtCamp?TEXT("营地整备"):TEXT("随身装备"),22,1);
    Text({790,22},TEXT("关闭 ×"),14,1);
    if(bAtCamp){Text({24,66},TEXT("背包"),15,1);Text({310,66},TEXT("保险箱 · 阵亡保留"),13,1);Text({24,378},TEXT("装备栏"),15,1);}
    }
    if(!bAtCamp){
        if(!Design.IsValid()){Text({24,66},TEXT("装备"),15,1);Text({24,350},TEXT("保险箱 · 阵亡保留"),13,1);
        Text({210,66},TEXT("随身背包"),15,1);
        }
        auto Chest=Player.IsValid()?Player->SearchedChest.Get():nullptr;
        if(!Design.IsValid())Text({520,66},Chest?Chest->LootLabel():TEXT("附近地面物品"),15,1);
        if(!Chest){
            auto Right=SourceBounds();
            double RowHeight=Right.Extent.Y/VisibleRows;
            if(Nearby.IsEmpty())Text(Right.Origin+FVector2D(10,17),TEXT("附近没有可拾取物品"),12,2);
            for(int Row=0;Row<VisibleRows && Nearby.IsValidIndex(Scroll+Row);++Row){
                auto Ground=Nearby[Scroll+Row].Get();if(!Ground)continue;
                auto Items=Ground->Items->GetGridItems();if(Items.IsEmpty())continue;
                auto& I=Items[0];auto D=Pack->GetDefinition(I.ItemID);
                FVector2D P=Right.Origin+FVector2D(0,Row*RowHeight);
                Box(P,{Right.Extent.X,FMath::Max(1.,RowHeight-2)},FLinearColor(.09,.14,.15,1),1);
                const double Side=FMath::Clamp(RowHeight-4.,1.,40.);
                if(D && D->Icon){
                    FSlateBrush Brush;Brush.SetResourceObject(D->Icon);
                    FSlateDrawElement::MakeBox(Out,L+2,Geo(P+FVector2D(3,2),FVector2D(Side)),&Brush);
                }
                Text(P+FVector2D(D && D->Icon?Side+7:7,8),FString::Printf(TEXT("%s  ×%d     %.1f m"),D?*D->DisplayName.ToString():*I.ItemID.ToString(),I.StackCount,Ground->GetDistanceTo(Player.Get())*.01),12,2);
            }
        }
        if(!Design.IsValid()){Box({520,505},{350,40},FLinearColor(.17,.105,.07,1),1);Text({535,513},TEXT("拖到这里 · 丢到脚边"),13,2);}
    }
    if(!Design.IsValid() && bAtCamp){
        Text({505,66},FString::Printf(TEXT("仓库    %d–%d / %d 行"),Scroll+1,Scroll+VisibleRows,Profile->Warehouse->GridHeight),15,1);
        Text({510,520},TEXT("全部入库 →"),15,1);
    }
    if(!Design.IsValid())Text({24,555},Message.IsEmpty()?TEXT("左键拖拽　 R 旋转　 Esc 取消或关闭"):Message,12,1);
    auto DrawItem=[&](UInventoryComponent* Bag,const FInventoryItem& I,FVector2D P,FVector2D S,bool R,int Layer,bool Ghost){
        const FLinearColor C=Ghost?(Valid?FLinearColor(.09,.42,.27,.92):FLinearColor(.52,.12,.11,.92)):FLinearColor(.16,.23,.25,1);
        Box(P+FVector2D(1),S-FVector2D(2),Design.IsValid()?(Ghost?(Valid?Design->ValidColor:Design->InvalidColor):Design->ItemColor):C,Layer);
        const auto* D=Bag->GetDefinition(I.ItemID);
        if(D && D->Icon){
          FSlateBrush Brush;Brush.SetResourceObject(D->Icon);Brush.DrawAs=ESlateBrushDrawType::Image;
          FVector2D ImageSize=FVector2D(FMath::Min(S.X,S.Y));
          FSlateDrawElement::MakeRotatedBox(Out,L+Layer+1,Geo(P+(S-ImageSize)*.5,ImageSize),&Brush,ESlateDrawEffect::None,R?HALF_PI:0.f);
        }
        else
        {
            TArray<FVector2f> Shape;
            if(I.ItemID==TEXT("SurveyBlade")) Shape={{.5f,.05f},{.68f,.22f},{.56f,.69f},{.81f,.70f},{.81f,.75f},{.56f,.75f},{.56f,.94f},{.44f,.94f},{.44f,.75f},{.19f,.75f},{.19f,.70f},{.44f,.69f},{.32f,.22f},{.5f,.05f}};
            else if(I.ItemID==TEXT("StoneVest")) Shape={{.2f,.18f},{.36f,.1f},{.45f,.23f},{.55f,.23f},{.64f,.1f},{.8f,.18f},{.79f,.4f},{.7f,.45f},{.72f,.82f},{.5f,.94f},{.28f,.82f},{.3f,.45f},{.21f,.4f},{.2f,.18f}};
            else Shape={{.5f,.12f},{.78f,.4f},{.55f,.88f},{.24f,.61f},{.5f,.12f}};
            for(auto& V:Shape){
                if(R)V={1.f-V.Y,V.X};
                V=FVector2f(P)+V*FVector2f(S);
            }
            FSlateDrawElement::MakeLines(Out,L+Layer+1,G.ToPaintGeometry(),Shape,ESlateDrawEffect::None,Design.IsValid()?Design->IconColor:FLinearColor(.71,.64,.39),true,2.f);
        }
        Out.PushClip(FSlateClippingZone(G.MakeChild(FVector2f(S),FSlateLayoutTransform(FVector2f(P)))));
        Text(P+FVector2D(3,3),D?D->DisplayName.ToString():I.ItemID.ToString(),Design.IsValid()?Design->ItemFontSize:9,Layer+2);
        if(I.StackCount>1)Text(P+FVector2D(4,S.Y-22),FString::FromInt(I.StackCount),10,Layer+2);
        Out.PopClip();
    };
    for(const auto& A:Areas()){
        Out.PushClip(FSlateClippingZone(G.MakeChild(FVector2f(Size(A)),FSlateLayoutTransform(FVector2f(A.Origin)))));
        for(int y=0;y<A.Rows;y++)for(int x=0;x<A.Cols;x++)
            Box(A.Origin+FVector2D(x,y)*A.Step,FVector2D(A.Step-1),Design.IsValid()?Design->CellColor:FLinearColor(.071,.102,.11,1),1);
        if(A.Slot!=-1){
            static const TMap<FName,FString> Names={{TEXT("Primary"),TEXT("主武器")},{TEXT("Secondary"),TEXT("副武器")},{TEXT("Armor"),TEXT("护甲")},{TEXT("Helmet"),TEXT("头盔")}};
            const FName SlotName=Pack->Slots[A.Slot].SlotName;
            const auto* Name=Names.Find(SlotName);
            Text(A.Origin+FVector2D(5,10),Name?*Name:SlotName.ToString(),11,2);
        }
        for(const auto& I:A.Bag->Contents()){
            if(I.SlotIndex!=A.Slot)continue;
            FIntPoint D=Extent(A.Bag,I,I.bRotated);
            FVector2D P=A.Slot==-1?A.Origin+FVector2D(I.GridX,I.GridY-A.First)*A.Step:A.Origin;
            const FVector2D ItemSize=A.Slot==-1?FVector2D(D)*A.Step:Size(A);
            DrawItem(A.Bag,I,P,ItemSize,I.bRotated,3,false);
            if(Source.Get()==A.Bag && Item.UID==I.UID)Box(P,ItemSize,FLinearColor(.03,.04,.05,.65),6);
        }
        if(Source.IsValid() && Last.Bag==A.Bag && Last.Slot==A.Slot){
            FIntPoint D=Extent(Source.Get(),Item,Rotated),Cell=Last.Cell-Grip;
            FVector2D P=A.Slot==-1?A.Origin+FVector2D(Cell.X,Cell.Y-A.First)*A.Step:A.Origin;
            DrawItem(Source.Get(),Item,P,A.Slot==-1?FVector2D(D)*A.Step:Size(A),Rotated,7,true);
        }
        Out.PopClip();
    }
    if(Source.IsValid() && !Last.Bag)DrawItem(Source.Get(),Item,Pointer-FVector2D(Grip)*DragStep,FVector2D(Extent(Source.Get(),Item,Rotated))*DragStep,Rotated,8,true);
    return L+12;
 }
```

</details>

#### FStorageView::Make
创建格子控件并接入设计器布局或备用视图。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L406)

~~~text
上下文 → 构造格子控件 → 尝试挂入设计器布局 → 保存焦点目标并返回最终视图。
~~~

- 第 12 行 · `AttachDesign` · 连接 UMG 布局中的操作和区域。

<details><summary>展开 C++ 实现</summary>

```cpp
TSharedRef<SWidget> FStorageView::Make(URuinsQuests* Q,UInventoryComponent* Bag,FSimpleDelegate Close)
{
 auto Grid=SNew(SStorageGrid,Q,Bag,Close);
 FocusTarget=Grid;
 TSharedRef<SWidget> Body=Grid;
 if(auto* GI=Q->GetGameInstance();GI && GI->GetWorld()){
    const TCHAR* Path=Bag==Q->CampPack?TEXT("/Game/界面/营地/WBP_仓库.WBP_仓库_C"):TEXT("/Game/界面/背包/WBP_搜刮背包.WBP_搜刮背包_C");
    if(auto Class=LoadClass<UStorageScreen>(nullptr,Path)){
        if(auto* Screen=CreateWidget<UStorageScreen>(GI,Class)){
            Body=Screen->TakeWidget();
            if(Screen->InteractionSurface && Screen->SourceTitle && Screen->HintText){
                Grid->AttachDesign(Screen);Screen->CloseAction=Close;Screen->InteractionSurface->SetContent(Grid);
            }else Body=Grid;
        }
    }
 }
 return SNew(SBorder).BorderBackgroundColor(FLinearColor(.01,.014,.019,.93))
 [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(900).HeightOverride(590)[Body]]];
}
```

</details>

#### UStorageRegion::RebuildWidget
设计时生成格子占位预览，运行时给实际网格留出空间。[定位到实现](Source/wangyi/Private/UI/StorageScreen.cpp#L9)

~~~text
设计器预览 → 行列限制在 1～32 后画格子
运行时 → Spacer，将实际物品绘制交给运行控件。
~~~

- 第 5 行 · `Clamp` · 将值限制在给定上下限内。

<details><summary>展开 C++ 实现</summary>

```cpp
TSharedRef<SWidget> UStorageRegion::RebuildWidget()
{
    if(!IsDesignTime())return SNew(SSpacer);
    auto Preview=SNew(SUniformGridPanel).SlotPadding(1);
    for(int Y=0;Y<FMath::Clamp(PreviewRows,1,32);++Y)
        for(int X=0;X<FMath::Clamp(PreviewColumns,1,32);++X)
            Preview->AddSlot(X,Y)[SNew(SBorder).BorderBackgroundColor(FLinearColor(.11,.19,.21,1))];
    return Preview;
}
```

</details>

#### UStorageScreen::NativeOnInitialized
查找并绑定升级、关闭和入库按钮。[定位到实现](Source/wangyi/Private/UI/StorageScreen.cpp#L18)

~~~text
查找三个操作按钮 → 有哪个就绑定哪个 → 点击时转交 Close / Deposit / Upgrade 委托。
~~~

- 第 4 行 · `AddDynamic` · 登记事件接收函数，实际执行发生在事件触发时。

<details><summary>展开 C++ 实现</summary>

```cpp
void UStorageScreen::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if(auto* B=Cast<UButton>(GetWidgetFromName(TEXT("UpgradeButton"))))B->OnClicked.AddDynamic(this,&UStorageScreen::UpgradeClicked);
    if(CloseButton)CloseButton->OnClicked.AddDynamic(this,&UStorageScreen::CloseClicked);
    if(DepositButton)DepositButton->OnClicked.AddDynamic(this,&UStorageScreen::DepositClicked);
}
```

</details>

#### ARuinsMapCharacter::ToggleStorage
已有面板就关闭；否则结束冲刺与移动，建立背包视图并把输入交给 UI。[定位到实现](Source/wangyi/Private/Characters/RuinsMapCharacter.cpp#L192)

~~~text
已开 → CloseStorage
关闭状态 → 停止角色、锁移动和视角、显示鼠标 → 输入切到 UI。
~~~

- 第 3 行 · `CloseStorage` · 移除视口面板，清空搜索对象，恢复游戏输入并隐藏鼠标。
- 第 13 行 · `Make` · 创建格子控件并接入设计器布局或备用视图。
- 第 15 行 · `SetInputMode` · 切换后续输入由界面还是游戏接收。

<details><summary>展开 C++ 实现</summary>

```cpp
void ARuinsMapCharacter::ToggleStorage()
{
    if(StoragePanel){CloseStorage();return;}
    auto* PC=Cast<APlayerController>(GetController());
    auto* View=GetWorld()->GetGameViewport();
    if(!CanControl() || !PC || !View) return;
    StorageController=PC;
    bInventoryOpen=true;
    FireReleased();StopSprint();StopJumping();ConsumeMovementInputVector();
    GetCharacterMovement()->StopMovementImmediately();
    PC->SetIgnoreMoveInput(true);PC->SetIgnoreLookInput(true);
    FStorageView Builder;
    StoragePanel=Builder.Make(GetGameInstance()->GetSubsystem<URuinsQuests>(),InventoryComponent,FSimpleDelegate::CreateUObject(this,&ARuinsMapCharacter::CloseStorage));
    View->AddViewportWidgetContent(StoragePanel.ToSharedRef(),80);
    FInputModeUIOnly Input;Input.SetWidgetToFocus(Builder.FocusTarget.Pin());PC->SetInputMode(Input);
    PC->bShowMouseCursor=true;OnInventoryOpened();
}
```

</details>

#### ARuinsMapCharacter::CloseStorage
移除视口面板，清空搜索对象，恢复游戏输入并隐藏鼠标。[定位到实现](Source/wangyi/Private/Characters/RuinsMapCharacter.cpp#L209)

~~~text
移除视图 → 清除 SearchedChest、面板与打开标志 → 解锁移动视角、收起鼠标。
~~~

- 第 9 行 · `SetInputMode` · 切换后续输入由界面还是游戏接收。

<details><summary>展开 C++ 实现</summary>

```cpp
void ARuinsMapCharacter::CloseStorage()
{
    if(!StoragePanel)return;
    if(auto* View=GetWorld()->GetGameViewport())View->RemoveViewportWidgetContent(StoragePanel.ToSharedRef());
    SearchedChest.Reset();StoragePanel.Reset();bInventoryOpen=false;
    if(auto* PC=StorageController.Get())
    {
        PC->SetIgnoreMoveInput(false);PC->SetIgnoreLookInput(false);
        PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;
    }
    StorageController.Reset();OnInventoryClosed();
}
```

</details>

#### CloseClicked
点击后将关闭请求传回宿主。[定位到实现](Source/wangyi/Public/UI/StorageScreen.h#L47)

~~~text
关闭钮 → CloseAction 已绑定 → 调用宿主的关闭逻辑，宿主负责还原输入。
~~~

- 第 1 行 · `ExecuteIfBound` · 仅在宿主已绑定回调时触发操作。

<details><summary>展开 C++ 实现</summary>

```cpp
UFUNCTION() void CloseClicked(){CloseAction.ExecuteIfBound();}
```

</details>

### 排查与测试

预览有效但松手失败时，依次查看 Valid、TransferItem 的来源访问权限、目标 CanTransfer 的复核结果，以及 SaveStorage 失败后的还原分支。 [查看项目测试](Source/wangyi/Private/Tests/GridStorageTests.cpp)

### 实机核对

抓住 1×3 短剑底格，拖到只有 3×1 空间的位置。分别观察自动转向、按 R 后的预览，以及松手前后两个容器的内容。

<a id="feature-9"></a>

## 7. 仓库滚动与一键入库

### 设计思路与实现选择

滚动改变的是玩家看见哪几行；入库改变的是物品属于哪个容器。二者共用仓库数据，但滚轮只改视图偏移，一键入库才会写库存。

~~~text
视图：可见第 r 行 + Scroll → 仓库真实行        入库：来源 UID → 合摞 / 找空位 → Transfer
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | Scroll 记录第一条可见行的偏移；GridHeight 是真实容量。DepositAll 保存营地包和仓库的 Contents 快照，并按来源物品 UID 发起逐件转移。 |
| 算法如何运行 | 滚动偏移限制在 0 到 max(0,总行数−可见行数)。入库优先整摞合并，再按行从上到下、每行从左到右找首个空位；原朝向无解时翻转再试。最后统一保存，写盘失败则两端都用快照恢复。 |

若只剩一个 3×1 空间，一把剑可以横放入库，后面一件 2×2 护甲仍留在包中。该策略保留现有物品位置，结果受处理顺序影响。 [对应源码](Source/wangyi/Private/Inventory/GridTransfer.cpp)

~~~mermaid
flowchart TD
 D["DepositAll<br/>记录营地包和仓库快照，遍历包中网格物品"] --> A["Warehouse.AutoTransfer<br/>为当前 UID 找一个可接收位置"]
 A --> S["CanStack<br/>判断能否并入某个现有堆叠"]
 A -->|无合适堆叠| F["FindFirstFit<br/>寻找首个空位；原方向失败就转向再找"]
 A -->|有落点| T["Transfer<br/>执行这件物品的转移"]
 A -.单件无落点.-> N["留在营地包，循环继续"]
 D -->|遍历结束| Save["SaveStorage<br/>一次保存本轮已移入的物品"]
 D -->|保存失败| Undo["LoadContents<br/>分别还原两个容器的快照"]
~~~

**一键入库与滚动**：DepositAll 只枚举营地背包的网格物品，逐件 AutoTransfer，先尝试合摞，再尝试当前和另一朝向的空位。能放的先放，放不下的留在背包；不是合成那样整单失败。仓库滚轮调的是首个可见行 Scroll，上限为 GridHeight−VisibleRows（最低 0），不会移动物品本身。拖动中滚动还会重新计算鼠标命中位置。

### 本功能的函数实现

#### AQuestHubMode::OpenStorage
把营地包和关闭回调交给仓库界面。[定位到实现](Source/wangyi/Private/Quests/QuestHub.cpp#L34)

~~~text
营地模式 → 把 CampPack 与档案交给 Builder.Make → 接入视口 → 返回回调指向 ReturnToHouse。
~~~

- 第 8 行 · `Make` · 创建格子控件并接入设计器布局或备用视图。
- 第 11 行 · `SetInputMode` · 切换后续输入由界面还是游戏接收。

<details><summary>展开 C++ 实现</summary>

```cpp
void AQuestHubMode::OpenStorage()
{
 auto* Q=GetGameInstance()->GetSubsystem<URuinsQuests>();
 auto* View=GetWorld()->GetGameViewport();
 if(!View || !Q)return;
 if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
 FStorageView Builder;
 Board=Builder.Make(Q,Q->CampPack,FSimpleDelegate::CreateUObject(this,&AQuestHubMode::ReturnToHouse));
 View->AddViewportWidgetContent(Board.ToSharedRef(),30);
 if(auto* PC=GetWorld()->GetFirstPlayerController()){
  FInputModeUIOnly Input;Input.SetWidgetToFocus(Builder.FocusTarget.Pin());PC->SetInputMode(Input);PC->bShowMouseCursor=true;
 }
}
```

</details>

#### URuinsQuests::DepositAll
遍历营地包网格逐件尝试入库，最后统一保存，写盘失败恢复快照。[定位到实现](Source/wangyi/Private/Quests/QuestStorage.cpp#L102)

背包 [能放A,放不下B] → 逐件 AutoTransfer → 仓库得 A、包留 B → 统一保存；保存失败恢复两份快照。

~~~text
                         营地包          仓库
开始                     剑、残片         一条空位
剑能放下                  残片            剑
残片放不下                残片            剑
             ┌─ 保存成功：保留这一结果
最后统一保存 ┤
             └─ 保存失败：营地包恢复剑、残片；仓库恢复原快照
~~~

- 第 3 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 4 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 5 行 · `AutoTransfer` · 优先找能合摞的位置，再用两种朝向查首个空位。
- 第 6 行 · `SaveStorage` · 取保险箱快照，在营地还取背包和仓库，然后统一提交。
- 第 7 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::DepositAll()
{
    if(!Hub())return false;
    const auto Before=CampPack->Contents(),Other=Warehouse->Contents();
    for(const auto& I:Before) if(I.Container==EContainerType::Grid) Warehouse->AutoTransfer(CampPack,I.UID);
    if(SaveStorage())return true;
    CampPack->LoadContents(Before);Warehouse->LoadContents(Other);return false;
}
```

</details>

#### UInventoryComponent::AutoTransfer
优先找能合摞的位置，再用两种朝向查首个空位。[定位到实现](Source/wangyi/Private/Inventory/GridTransfer.cpp#L50)

~~~text
找同类且能整摞合并 → 否则用原朝向 FindFirstFit → 再试旋转 → 找到才 Transfer。
~~~

- 第 4 行 · `FindItem` · 按 UID 查找网格或槽中实例并输出副本。
- 第 6 行 · `CanStack` · 比较物品类型和余量能否接收整摞。
- 第 6 行 · `Transfer` · 先复核，再从来源移动到目标位置，处理同容器和跨容器差异。
- 第 8 行 · `FindFirstFit` · 逐格测试候选左上角，找到就返回坐标。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::AutoTransfer(UInventoryComponent* Source,int32 UID)
{
    FInventoryItem I;
    if(!Source || Source==this || !Source->FindItem(UID,I)) return false;
    for(const auto& Other:GridItems)
        if(CanStack(I,Other)) return Transfer(Source,UID,I.bRotated,{Other.GridX,Other.GridY},INDEX_NONE);
    int X,Y;
    if(!FindFirstFit(I,X,Y))
    {
        I.bRotated=!I.bRotated;
        if(!FindFirstFit(I,X,Y))return false;
    }
    return Transfer(Source,UID,I.bRotated,{X,Y},INDEX_NONE);
}
```

</details>

#### ScrollTo
限制首个可见行并更新显示。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L83)

~~~text
Offset × 仓库总行数 → 四舍五入 → 限于 0 至 总行数−可见行数 → 更新可见窗口。
~~~

- 第 3 行 · `Clamp` · 将值限制在给定上下限内。
- 第 4 行 · `RefreshCaption` · 同步容量、状态和提示文字。

<details><summary>展开 C++ 实现</summary>

```cpp
void ScrollTo(float Offset)
 {
    Scroll=FMath::Clamp(FMath::RoundToInt(Offset*Profile->Warehouse->GridHeight),0,FMath::Max(0,Profile->Warehouse->GridHeight-VisibleRows));
    RefreshCaption();Invalidate(EInvalidateWidgetReason::Paint);
 }
```

</details>

#### Deposit
执行一键入库并反馈结果。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L88)

~~~text
点击入库 → DepositAll → 包中还有格子物品？有则提示剩余物无合适空位
存档失败则显示 Error。
~~~

- 第 3 行 · `DepositAll` · 遍历营地包网格逐件尝试入库，最后统一保存，写盘失败恢复快照。
- 第 4 行 · `RefreshCaption` · 同步容量、状态和提示文字。
- 第 5 行 · `GetGridItems` · 返回网格物品数组。

<details><summary>展开 C++ 实现</summary>

```cpp
void Deposit()
 {
    bool Saved=Profile->DepositAll();
    RefreshCaption();
    Message=Saved?(Pack->GetGridItems().IsEmpty()?TEXT("已全部入库"):TEXT("剩余物品没有合适的空位")):Profile->Error;
    if(Design.IsValid())Design->HintText->SetText(FText::FromString(Message));
    Invalidate(EInvalidateWidgetReason::Paint);
 }
```

</details>

#### OnMouseWheel
换算滚轮偏移并在拖动时更新命中。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L275)

~~~text
滚轮增量 → 更新并限制首个可见行 → 重绘
拖动中还需重新计算指针下实际指向哪格。
~~~

- 第 4 行 · `SourceBounds` · 取得来源栏显示边界。
- 第 5 行 · `Inside` · 判断鼠标点是否位于矩形内。
- 第 6 行 · `Clamp` · 将值限制在给定上下限内。
- 第 12 行 · `RefreshCaption` · 同步容量、状态和提示文字。
- 第 12 行 · `Move` · 更新鼠标位置，跨目标时清除手动锁并重算。

<details><summary>展开 C++ 实现</summary>

```cpp
virtual FReply OnMouseWheel(const FGeometry& G,const FPointerEvent& E)override
 {
    FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
    const auto Right=SourceBounds();
    if(!bAtCamp && Inside(P,Right.Origin,Right.Extent)){
        Scroll=FMath::Clamp(Scroll-FMath::RoundToInt(E.GetWheelDelta()*3),0,FMath::Max(0,Nearby.Num()-VisibleRows));
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    if(bAtCamp && Inside(P,Right.Origin,Right.Extent)){
        Scroll=FMath::Clamp(Scroll-FMath::RoundToInt(E.GetWheelDelta()*3),0,FMath::Max(0,Profile->Warehouse->GridHeight-VisibleRows));
        Invalidate(EInvalidateWidgetReason::Paint);
        RefreshCaption();if(Source.IsValid())Move(P);
    }
    return FReply::Handled();
 }
```

</details>

#### DepositClicked
点击后执行已绑定的一键入库委托。[定位到实现](Source/wangyi/Public/UI/StorageScreen.h#L48)

~~~text
UMG 入库按钮 → 已绑定的 DepositAction → 仓库控件执行 Deposit。
~~~

- 第 1 行 · `ExecuteIfBound` · 仅在宿主已绑定回调时触发操作。

<details><summary>展开 C++ 实现</summary>

```cpp
UFUNCTION() void DepositClicked(){DepositAction.ExecuteIfBound();}
```

</details>

### 本功能调用的共用实现

下面保留本操作实际调用的共用函数，便于在本章连续跟读。

#### URuinsQuests::SaveStorage
取保险箱快照，在营地还取背包和仓库，然后统一提交。[定位到实现](Source/wangyi/Private/Quests/QuestStorage.cpp#L74)

~~~text
始终取保险箱快照
若在营地再取 CampPack、Warehouse → 合成档案副本 → Commit。
~~~

- 第 3 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 4 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 5 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 6 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::SaveStorage()
{
    auto* N=DuplicateObject(State.Get(),this);
    N->SafeItems=Safe->Contents();
    if(Hub()){N->PackItems=CampPack->Contents();N->WarehouseItems=Warehouse->Contents();}
    return Commit(N);
}
```

</details>

### 排查与测试

仓库滚到底时，比较 Scroll 与实际 GridHeight；定位滚动问题时观察命中格的行偏移。 [查看项目测试](Source/wangyi/Private/Tests/StorageDesignTests.cpp)

### 实机核对

用只能接收一部分物品的仓库执行一键入库，检查成功项进入仓库、其余留在包内；滚动后对照同一 UID 的实际格坐标。

<a id="feature-7"></a>

## 8. 固定容器搜索与开箱

### 设计思路与实现选择

箱子要同时满足三件事：位置固定、首次搜索有随机性、再次打开能找回上次剩余的物品。把配置、点位身份和本局结果分开，才能让多个箱子共用同一种池又各自记账。

~~~text
LootPool → 生成规则     PointID → 本局 FLootRecord     SearchedChest → 当前右栏来源
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | FRaidLootPool 中，TierWeights 是稀有度权重映射，Choices 是候选数组，ContinueChances 按顺序存续刷概率。世界子系统以 TMap<FString,FLootRecord> 保存每个点位的结果。 |
| 算法如何运行 | 首次搜索使用点位随机流：先判空箱，再逐份判是否续刷；每份先按权重抽档位，再在该档按权重抽物品。候选无法放入会移除并尝试同档其它候选。搜过后直接展示已记录库存。 |

权重 3:1 表示在这两个有效选项中按比例选一个；续刷 60%、30% 表示依次过两道门。忽略空间失败时，进入第一份后到达第三份的概率是 18%。 [对应源码](Source/wangyi/Private/Gameplay/RaidLoot.cpp)

~~~mermaid
flowchart TD
 E["AExtractionChest::Open<br/>处理玩家主动搜索"] --> C["CanSearch<br/>检查锁、距离、遮挡"]
 E -->|首次成功搜索| R["FRaidLootPool::Roll<br/>抽份数、稀有度、物品和数量"]
 R --> V["ReceiveLoot<br/>按剩余格子及堆叠容量接收"]
 E -->|首次生成后| S["SyncLoot<br/>把箱中剩余内容记入本局点位记录"]
 E -->|首次或再次搜索成功| Show["Show 局部函数<br/>关闭旧面板，设置 SearchedChest"]
 Show --> T["ToggleStorage<br/>锁定角色输入并打开背包"]
 Tab([直接按 Tab]) -.输入事件.-> T
 T --> Make["FStorageView::Make<br/>构建背包视图"]
 Make -.右栏数据源.-> Src{"有已搜索的箱子？"}
 Src -->|有| Chest["该箱的格子"]
 Src -->|无| Ground["附近地面物品"]
~~~

站在宝箱旁按 Tab 与搜索宝箱虽然都打开背包，但数据源不同。默认附近列表由地面掉落组成。AExtractionChest::Open 通过检查后先关闭旧界面、写 SearchedChest=this，再打开背包。因此右侧绑定的是这个箱子的容器，而非把附近所有箱子都视作可访问仓库。

- **权限**：Open 检查权威端、对局正在进行、玩家身份、存活状态和 CanSearch。CanSearch 拒绝锁住的箱子及距离超过 200 的玩家，并用可见性射线检查遮挡。实际转移时 TransferItem 还会询问角色 CanUseLoot；窗口仍显示不等于仍有权限拿。
- **首次搜索**：按 LootPool 找设置，按 PointID 取本局随机流。网格宽限制为 1～8、高为 1～9；有指定 RelicID 时先尝试放一份，再 Roll 随机内容。随机池抽空不等于移除先前放入的指定物品。
- **抽几份、每份抽什么**：先判断 EmptyChance，再试第一份；后续每一份先过 ContinueChances 对应的续刷判定，失败即停。例如续刷 60%、30%，在进入第一份后，能走到第三份抽取的概率是 0.6×0.3=18%，不是 30%。每份先按 TierWeights 抽稀有度，再在该档有效候选内按 Weight 抽物品，用 MinCount～MaxCount 取数量。实际入箱仍受格子和堆叠上限约束。
- **再次打开**：bOpened 已为真就只显示剩余内容，不重新抽奖，也不重复发开箱奖励。SyncLoot 把剩余格子写回本局点位记录。固定位置不等于固定内容；不同点位应有不同 PointID，容器种类可指向不同物品池。


### 源码拆解 · 掉落概率：先抽稀有度，再抽该稀有度中的一种物品

**本段变量：** Part 是第几次尝试抽取（从 0 起）；Continue 是本轮续刷概率；Ticket 是抽稀有度的随机票值；Tier 是选中的档；Options 是该档有效候选；Draw 是抽具体物品的另一张票；Placed 表示至少放进了一个；Single 表示最多尝试生成一份。

源码：[Gameplay/RaidLoot.cpp，第 16 行](Source/wangyi/Private/Gameplay/RaidLoot.cpp#L16)。

~~~cpp
    if(Random.FRand()<EmptyChance)return;
    float Continue=1.f;
    for(int32 Part=0;Part<=ContinueChances.Num();++Part)
    {
        if(Part){Continue=FMath::Clamp(ContinueChances[Part-1],0.f,Continue);if(Random.FRand()>=Continue)break;}
        float Total=0;
        for(const auto& T:TierWeights)Total+=FMath::Max(0.f,T.Value);
        if(Total<=0)break;
        float Ticket=Random.FRand()*Total;
        ELootTier Tier=ELootTier::Common;
        for(const auto& T:TierWeights){Ticket-=FMath::Max(0.f,T.Value);if(Ticket<0){Tier=T.Key;break;}}
        TArray<const FLootChoice*> Options;
        for(const auto& C:Choices)
            if(C.Tier==Tier && C.Weight>0 && Grid->GetDefinition(C.Item))Options.Add(&C);
        bool Placed=false;
        while(!Options.IsEmpty() && !Placed)
        {
            double Sum=0;for(auto C:Options)Sum+=C->Weight;
            double Draw=Random.FRand()*Sum;
            int32 Index=0;
            while(Index+1<Options.Num() && (Draw-=Options[Index]->Weight)>=0)++Index;
            auto C=Options[Index];Options.RemoveAt(Index);
            int32 Count=Random.RandRange(FMath::Max(1,C->MinCount),FMath::Max3(1,C->MinCount,C->MaxCount));
            if(Single)Count=FMath::Min(Count,Grid->GetItemMaxStack(C->Item));
            Placed=Grid->ReceiveLoot(C->Item,Count)>0;
        }
        if(!Placed || Single)break;
    }
~~~

Part=0 时 if(Part) 不执行，这是第一份；先前若命中 EmptyChance，则连第一份也没有。后续每轮 Clamp 的上限是上一轮 Continue，防止后面的续刷率反而升高。TierWeights 是权重而非百分比：权重 6、3、1 的总和为 10，Ticket 在 [0,10) 中落点，逐项减权重，减成负数的档中奖。下一层 Options 再筛掉稀有度不符、权重无效、物品未定义的条目。

Options.RemoveAt 在试放前执行：如果某件太大放不进去，本轮还可以换同档其他候选，而且不会死循环。ReceiveLoot(...)>0 判的是至少放进一个，不是必须整份放下。候选耗尽而未放进任何东西就结束，不假定“抽中了”等于“玩家一定能在箱里看到”。

### 本功能的函数实现

#### AExtractionChest::AExtractionChest
创建箱子和搜刮容器组件。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L23)

~~~text
创建场景箱子 → 安装表示箱体与搜刮库存的组件 → Open 能对该独立容器执行操作。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
AExtractionChest::AExtractionChest()
{
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
 Loot=CreateDefaultSubobject<UInventoryComponent>(TEXT("Loot"));Loot->Slots.Reset();
}
```

</details>

#### AExtractionChest::BeginPlay
按固定点位恢复搜过的内容及锁状态。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L28)

~~~text
固定点位出现 → 查本局 PointID 记录 → 曾搜索则恢复剩余物，曾解锁则恢复锁状态。
~~~

- 第 11 行 · `Clamp` · 将值限制在给定上下限内。
- 第 13 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。

<details><summary>展开 C++ 实现</summary>

```cpp
void AExtractionChest::BeginPlay()
{
 Super::BeginPlay();
 if(PointID.IsEmpty())PointID=GetPathName();
 const bool Underground=GetLevel()->GetOutermost()->GetName().Contains(TEXT("Underground")) || GetActorLocation().Z < -2500;
 if(LootPool.IsNone())LootPool=Underground?TEXT("Altar"):((FCrc::StrCrc32(*GetName())%3)==0?TEXT("Armory"):TEXT("Crate"));
 auto* State=GetWorld()->GetSubsystem<URaidLootState>();
 if(auto R=State->Records.Find(PointID)){
    bOpened=R->Searched;if(R->Unlocked)bLocked=false;
    if(auto Pool=GetDefault<URaidLootSettings>()->Find(LootPool)){
        Loot->GridWidth=FMath::Clamp(Pool->Width,1,8);Loot->GridHeight=FMath::Clamp(Pool->Height,1,9);
    }
    Loot->LoadContents(R->Items);
 }
 if(!HasAuthority() || !bPlaceGroundPoint)return;
 const FString GroundID=PointID+TEXT("/Ground");
 for(TActorIterator<ARaidGroundLoot> It(GetWorld());It;++It)if(It->PointID==GroundID)return;
 const FVector Start=GetActorTransform().TransformPositionNoScale(GroundOffset)+FVector(0,0,50);
 FHitResult Floor;
 if(!GetWorld()->LineTraceSingleByChannel(Floor,Start,Start-FVector(0,0,360),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(LootFloor),false,this)) || Floor.ImpactNormal.Z<.6f)return;
 FActorSpawnParameters Params;Params.OverrideLevel=GetLevel();Params.bDeferConstruction=true;
 FTransform T(Floor.ImpactPoint+FVector(0,0,14));
 auto* Ground=GetWorld()->SpawnActor<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T,Params);
 if(Ground){Ground->PointID=GroundID;Ground->Pool=Underground?TEXT("DungeonGround"):TEXT("SurfaceGround");
 Ground->AppearanceChance=GetDefault<URaidLootSettings>()->GroundChance;Ground->FinishSpawning(T);}
}
```

</details>

#### AExtractionChest::LootLabel
生成容器显示名称。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L54)

~~~text
箱子实例 → 取容器的识别文字 → 显示在右侧来源栏。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
FString AExtractionChest::LootLabel()const
{
 auto P=GetDefault<URaidLootSettings>()->Find(LootPool);return P?P->Label:TEXT("容器");
}
```

</details>

#### AExtractionChest::SyncLoot
将剩余箱物和已搜标记写回本局记录。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L58)

~~~text
箱子当前格子、搜索状态 → 对应 PointID 的本局记录 → 再次查看时得到剩余物品。
~~~

- 第 4 行 · `GetGridItems` · 返回网格物品数组。

<details><summary>展开 C++ 实现</summary>

```cpp
void AExtractionChest::SyncLoot()
{
 auto& Record=GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(PointID);
 Record.Items=Loot->GetGridItems();Record.Searched=bOpened;
}
```

</details>

#### AExtractionChest::CanSearch
检查锁定、距离和射线遮挡。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L63)

~~~text
未上锁 + 在交互距离内 + 视线可达 → 允许搜索
任一条件失败拒绝。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool AExtractionChest::CanSearch(const AActor* Player)const
{
 if(!IsValid(Player)||bLocked||GetDistanceTo(Player)>200.f)return false;
 FHitResult Hit;FVector End=GetActorLocation()+FVector(0,0,35);
 return !GetWorld()->LineTraceSingleByChannel(Hit,Player->GetActorLocation()+FVector(0,0,35),End,ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(SearchChest),false,Player))
 || Hit.GetActor()==this || (Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RuinsLootVisual")) && FVector::Dist(Hit.ImpactPoint,End)<=100);
}
```

</details>

#### AExtractionChest::Open
检验搜索资格；第一次抽取并记账，再次搜索直接展示剩余物品。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L70)

资格通过 → bOpened？是：显示剩余库存；否：取池、放固定物、Roll、SyncLoot → 显示并记录本次搜索对象。

~~~text
同一点位的三次操作                 bOpened     右栏
站在箱边，直接按 Tab                  否         附近物
首次主动搜索，假设抽中残片×3          否 → 是    箱：残片×3
拿走 1 个，关闭，再次主动搜索         是         箱：残片×2
                                                ↑
                                已开分支直接 Show，不再 Roll
~~~

- 第 4 行 · `CanSearch` · 检查锁定、距离和射线遮挡。
- 第 5 行 · `CloseStorage` · 移除视口面板，清空搜索对象，恢复游戏输入并隐藏鼠标。
- 第 5 行 · `ToggleStorage` · 已有面板就关闭；否则结束冲刺与移动，建立背包视图并把输入交给 UI。
- 第 11 行 · `Clamp` · 将值限制在给定上下限内。
- 第 12 行 · `ReceiveLoot` · 先补未满堆叠，再安排剩余数量，返回实际接收数。
- 第 15 行 · `Roll` · 逐份判断是否续刷，按稀有度与候选权重抽物品，再尝试入格。
- 第 16 行 · `SyncLoot` · 将剩余箱物和已搜标记写回本局记录。

<details><summary>展开 C++ 实现</summary>

```cpp
bool AExtractionChest::Open(ACombatCharacter* Player)
{
 auto* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if(!HasAuthority() || !Mode || !Mode->IsRunning() || !Player || Player!=Mode->GetRunPlayer() || Player->Health<=0 || !CanSearch(Player))return false;
 auto Show=[&](){if(auto* Explorer=Cast<ARuinsMapCharacter>(Player)){Explorer->CloseStorage();Explorer->SearchedChest=this;Explorer->ToggleStorage();}};
 if(bOpened){Show();return true;}
 auto P=GetDefault<URaidLootSettings>()->Find(LootPool);
 if(!P)return false;
 if(auto* Bag=Player->FindComponentByClass<UInventoryComponent>())Loot->ItemTable=Bag->ItemTable;
 auto Random=GetWorld()->GetSubsystem<URaidLootState>()->Stream(PointID);
 Loot->GridWidth=FMath::Clamp(P->Width,1,8);Loot->GridHeight=FMath::Clamp(P->Height,1,9);
 if(ChainGroup=="Market_Key")Loot->ReceiveLoot("TaxSilver",1);
 if(ChainGroup=="Astral_Key")Loot->ReceiveLoot("StarRubbing",1);
 if(!RelicID.IsNone())Loot->ReceiveLoot(RelicID,1);
 P->Roll(Loot,Random);
 bOpened=true;SyncLoot();Mode->AddGold(GoldReward);
 if (bTriggersChain && !ChainGroup.IsNone())
 {
  for (TActorIterator<AExtractionChest> It(GetWorld()); It; ++It)
  {
   if (*It!=this && It->ChainGroup==ChainGroup && It->bLocked) { It->bLocked=false; GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(It->PointID).Unlocked=true; It->OnUnlocked(); }
  }
 }
 OnOpened();Show();return true;
}
```

</details>

#### URaidLootSettings::Find
按点位池 ID 查配置。[定位到实现](Source/wangyi/Private/Gameplay/RaidLoot.cpp#L8)

~~~text
点位上的池 ID → 扫描 Pools → 命中配置就返回指针
ID 不存在则为空。
~~~

- 第 3 行 · `FindByPredicate` · 用谓词逐项匹配，返回首个匹配项或空指针。

<details><summary>展开 C++ 实现</summary>

```cpp
const FRaidLootPool* URaidLootSettings::Find(FName ID)const
{
    return Pools.FindByPredicate([ID](const auto& P){return P.ID==ID;});
}
```

</details>

#### FRaidLootPool::Roll
逐份判断是否续刷，按稀有度与候选权重抽物品，再尝试入格。[定位到实现](Source/wangyi/Private/Gameplay/RaidLoot.cpp#L12)

抽空箱 → 各份续刷 → 抽稀有度 → 同档内按权重抽候选 → 放不进则移除该候选再试 → 本份失败或 Single 就结束。

~~~text
例：续刷率 [60%, 30%]；条件是已过空箱判定，且前面每份都能放入。

第 1 份        第 2 份                 第 3 份
  ● ──60%──►     ● ──30%────────────►    ●
                60 / 100                18 / 100

每个 ● 内部：抽档位 → 收集同档有效候选 → 按权重抽一项
                 ┌─ 实收数量 > 0 → 这一份成功
尝试 ReceiveLoot ┤
                 └─ 实收 0 → 去掉这个候选，改试同档剩余项
~~~

- 第 3 行 · `Clamp` · 将值限制在给定上下限内。
- 第 18 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 26 行 · `RemoveAt` · 移除数组元素；其后元素的下标会前移。
- 第 27 行 · `RandRange` · 在配置区间内选取数量或随机值。
- 第 28 行 · `GetItemMaxStack` · 查询堆叠上限。
- 第 29 行 · `ReceiveLoot` · 先补未满堆叠，再安排剩余数量，返回实际接收数。

<details><summary>展开 C++ 实现</summary>

```cpp
void FRaidLootPool::Roll(UInventoryComponent* Grid,FRandomStream& Random,bool Single)const
{
    Grid->GridWidth=FMath::Clamp(Width,1,8);
    Grid->GridHeight=FMath::Clamp(Height,1,9);
    if(Random.FRand()<EmptyChance)return;
    float Continue=1.f;
    for(int32 Part=0;Part<=ContinueChances.Num();++Part)
    {
        if(Part){Continue=FMath::Clamp(ContinueChances[Part-1],0.f,Continue);if(Random.FRand()>=Continue)break;}
        float Total=0;
        for(const auto& T:TierWeights)Total+=FMath::Max(0.f,T.Value);
        if(Total<=0)break;
        float Ticket=Random.FRand()*Total;
        ELootTier Tier=ELootTier::Common;
        for(const auto& T:TierWeights){Ticket-=FMath::Max(0.f,T.Value);if(Ticket<0){Tier=T.Key;break;}}
        TArray<const FLootChoice*> Options;
        for(const auto& C:Choices)
            if(C.Tier==Tier && C.Weight>0 && Grid->GetDefinition(C.Item))Options.Add(&C);
        bool Placed=false;
        while(!Options.IsEmpty() && !Placed)
        {
            double Sum=0;for(auto C:Options)Sum+=C->Weight;
            double Draw=Random.FRand()*Sum;
            int32 Index=0;
            while(Index+1<Options.Num() && (Draw-=Options[Index]->Weight)>=0)++Index;
            auto C=Options[Index];Options.RemoveAt(Index);
            int32 Count=Random.RandRange(FMath::Max(1,C->MinCount),FMath::Max3(1,C->MinCount,C->MaxCount));
            if(Single)Count=FMath::Min(Count,Grid->GetItemMaxStack(C->Item));
            Placed=Grid->ReceiveLoot(C->Item,Count)>0;
        }
        if(!Placed || Single)break;
    }
}
```

</details>

#### URaidLootSettings::PostEditChangeProperty
编辑器改配置时检查权重、候选等并汇总错误。[定位到实现](Source/wangyi/Private/Gameplay/RaidLoot.cpp#L89)

~~~text
设计器改概率/池内容 → 遍历配置核对权重和候选 → 错误集合汇成 PoolReport。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
void URaidLootSettings::PostEditChangeProperty(FPropertyChangedEvent& Change)
{
    TSet<FName> Names;TArray<FString> Errors;
    for(const auto& P:Pools){
        if(P.ID.IsNone() || Names.Contains(P.ID))Errors.Add(TEXT("物品池 ID 为空或重复：")+P.ID.ToString());
        Names.Add(P.ID);
        float Previous=1.f;
        for(float Chance:P.ContinueChances){
            if(Chance<0 || Chance>Previous){Errors.Add(P.ID.ToString()+TEXT("：续刷概率须在 0～1 内且逐份不增"));break;}
            Previous=Chance;
        }
        float Sum=0;
        for(auto& T:P.TierWeights){
            if(T.Value<=0)continue;
            Sum+=T.Value;
            if(!P.Choices.ContainsByPredicate([&](const FLootChoice& C){return C.Tier==T.Key && !C.Item.IsNone() && C.Weight>0;}))
                Errors.Add(P.ID.ToString()+TEXT("：有权重的稀有度缺少候选物品"));
        }
        if(Sum<=0)Errors.Add(P.ID.ToString()+TEXT("：需要至少一个稀有度权重"));
    }
    PoolReport=Errors.IsEmpty()?TEXT("配置有效"):FString::Join(Errors,TEXT("；"));
    Super::PostEditChangeProperty(Change);
}
```

</details>

### 排查与测试

再次搜索出现新物品时，在 Open 的 bOpened 分支和 SyncLoot 的 PointID 上放断点。 [查看项目测试](Source/wangyi/Private/Tests/RaidLootTests.cpp)

### 实机核对

先在箱旁按 Tab，再关闭并主动搜索。右栏应从附近地面物切换到箱内格子；拿走一摞后重新搜索，箱内显示剩余内容。

<a id="feature-10"></a>

## 9. 地面拾取与怪物掉落

### 设计思路与实现选择

“死后会掉什么”和“玩家现在拿得走多少”发生在不同时刻。怪物只负责触发生成；每个地面堆有自己的库存，玩家拾取时以背包实际接收量为准扣除来源。

~~~text
怪物类 → 材料行逐项掷概率 → 若干地面堆 → 距离/高度/视线筛选 → 附近栏 → 实收数量
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | FMonsterLootProfile.Materials 为 TArray<FMonsterMaterialDrop>，每行定义物品、概率及数量范围。地面堆由 ARaidGroundLoot 和库存组件表示，各自有 PointID。附近列表按与玩家的距离排序。 |
| 算法如何运行 | 沿怪物类及父类找首个匹配配置，对每种材料独立掷概率、抽数量，再按堆叠上限拆分。附近栏定期筛选可达且非空的地面物。直接捡取用 ReceiveLoot 的返回值更新地面；拖动到已有摞还会受该摞余量限制。 |

箱子同一份先选一个候选；怪物的碎片和核心可同时命中。捡起前地上有 6 个，背包只收 2 个，则地上保留 4 个，数量在两边守恒。 [对应源码](Source/wangyi/Private/Gameplay/RaidLoot.cpp)

~~~mermaid
sequenceDiagram
 participant E as AEnemyCharacter
 participant L as URaidLootSettings
 participant S as 本局 Records
 participant G as ARaidGroundLoot
 E->>L: Died 调 DropFor，传入死亡怪物
 L->>L: 从当前类向父类找匹配的掉落配置
 loop 每条材料独立掷概率，命中后抽数量并按堆叠上限拆分
 opt 下方有地面且成功创建掉落物
 L->>S: 按新 PointID 写入物品和数量，标记 Searched
 L->>G: FinishSpawning 让地面对象完成生成
 G->>S: BeginPlay 按 PointID 读取预置物品
 end
 end
~~~

两个材料条目各掷一次，所以身体碎片和核心可以同时掉落。这里预先写入具体物品；地图预设的随机地面点才需要按点位配置决定是否出现。玩家随后打开附近栏、拖走材料，由本章的 TransferItem 复核来源与目标。实现见 [怪物死亡入口](Source/wangyi/Private/AI/EnemyCharacter.cpp) 和 [地面掉落](Source/wangyi/Private/Gameplay/RaidLoot.cpp)。

**地面掉落**：ARaidGroundLoot 先做 AppearanceChance 判定，再用单份模式抽池。ReceiveLoot 返回实际接收数量；手动从地面拖向同类堆叠时 MoveLootStack 还可只转入能容纳的部分。普通格子拖放不能把地面对象当成任意目标仓库；丢到脚下走角色的 DropAtFeet。

### 本功能的函数实现

#### UInventoryComponent::ReceiveLoot
先补未满堆叠，再安排剩余数量，返回实际接收数。[定位到实现](Source/wangyi/Private/Inventory/GridTransfer.cpp#L71)

~~~text
请求 6 → 先合摞，例可合 2 → 余 4 尝试新格 → 新格失败则实际接收 2，调用方据此扣来源。
~~~

- 第 3 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 4 行 · `GetItemMaxStack` · 查询堆叠上限。
- 第 10 行 · `AddItemAuto` · 构造试放实例，找空位并加入网格。
- 第 13 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 UInventoryComponent::ReceiveLoot(FName ID,int32 Requested)
{
    if(!GetDefinition(ID)||Requested<=0)return 0;
    int32 Left=Requested,Limit=FMath::Max(1,GetItemMaxStack(ID));
    for(auto& Stack:GridItems)if(Stack.ItemID==ID && Stack.StackCount<Limit){
        int32 Count=FMath::Min(Left,Limit-Stack.StackCount);Stack.StackCount+=Count;Left-=Count;
    }
    while(Left>0){
        int32 Count=FMath::Min(Left,Limit);
        if(AddItemAuto(ID,Count)==INDEX_NONE)break;
        Left-=Count;
    }
    if(Left<Requested)OnInventoryChanged.Broadcast();
    return Requested-Left;
}
```

</details>

#### UInventoryComponent::StackRoom
对准落点的目标堆叠，计算该摞可再接收多少。[定位到实现](Source/wangyi/Private/Inventory/GridTransfer.cpp#L86)

~~~text
来源 UID + 目标起始格 → 匹配同类堆叠 → min(来源数量, 目标空余容量) → 可部分接收数。
~~~

- 第 3 行 · `FindGridItemAtPoint` · 按坐标定位覆盖该格的物品。
- 第 4 行 · `FindItem` · 按 UID 查找网格或槽中实例并输出副本。
- 第 4 行 · `IsValidIndex` · 先验证数组下标，避免访问已失效的条目。
- 第 7 行 · `Clamp` · 将值限制在给定上下限内。
- 第 7 行 · `GetItemMaxStack` · 查询堆叠上限。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 UInventoryComponent::StackRoom(UInventoryComponent* From,int32 UID,FIntPoint Cell)const
{
    FInventoryItem Held;int32 Index=FindGridItemAtPoint(Cell.X,Cell.Y);
    if(!From||From==this||!From->FindItem(UID,Held)||!GridItems.IsValidIndex(Index))return 0;
    const auto& Dest=GridItems[Index];
    if(Dest.ItemID!=Held.ItemID || Dest.GridX!=Cell.X || Dest.GridY!=Cell.Y)return 0;
    return FMath::Clamp(GetItemMaxStack(Held.ItemID)-Dest.StackCount,0,Held.StackCount);
}
```

</details>

#### UInventoryComponent::MoveLootStack
先试整摞普通转移；不能整摞转入时再按可用容量部分合摞。[定位到实现](Source/wangyi/Private/Inventory/GridTransfer.cpp#L94)

地面×6、包内8/10 → 整摞 Transfer 失败 → StackRoom=2 → 包内10、地面4 → 通知两边。

~~~text
                     来源地面堆        背包目标摞       合计
拖动前                   6                8 / 10          14
整摞试放                 6               14 > 10          拒绝
部分合摞 Count=2         4               10 / 10          14

Count 为 0 时在修改数量前退出；来源减到 0 时才删除来源条目。
~~~

- 第 3 行 · `Transfer` · 先复核，再从来源移动到目标位置，处理同容器和跨容器差异。
- 第 4 行 · `StackRoom` · 对准落点的目标堆叠，计算该摞可再接收多少。
- 第 6 行 · `FindGridItemIndex` · 按 UID 找网格数组下标。
- 第 8 行 · `FindGridItemAtPoint` · 按坐标定位覆盖该格的物品。
- 第 10 行 · `RemoveAt` · 移除数组元素；其后元素的下标会前移。
- 第 11 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

**代入一次执行。** 地面一摞有 6 片，鼠标对准背包中只余 2 个位置的同类摞。整摞 Transfer 失败后，StackRoom 给出 Count=2。目标先加 2，来源再减 2。来源还剩 4，保留原记录；两个组件各广播一次变化。若鼠标指向装备槽，Count 直接取 0，函数在改数量前返回。

<details><summary>展开 C++ 实现</summary>

```cpp
bool UInventoryComponent::MoveLootStack(UInventoryComponent* From,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot)
{
    if(Transfer(From,UID,Rotated,Cell,Slot))return true;
    const int32 Count=Slot==INDEX_NONE?StackRoom(From,UID,Cell):0;
    if(Count<=0)return false;
    int32 I=From->FindGridItemIndex(UID);
    if(I==INDEX_NONE)return false;
    GridItems[FindGridItemAtPoint(Cell.X,Cell.Y)].StackCount+=Count;
    From->GridItems[I].StackCount-=Count;
    if(!From->GridItems[I].StackCount)From->GridItems.RemoveAt(I);
    From->OnInventoryChanged.Broadcast();OnInventoryChanged.Broadcast();
    return true;
}
```

</details>

#### UpdateNearby
更新附近可访问的掉落物。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L48)

~~~text
清空旧列表 → 排除正在搜索箱子情形 → 筛可达且非空的地面点 → 按距离排序并限制滚动位置。
~~~

- 第 6 行 · `Reachable` · 用角色位置与遮挡判定掉落物是否可达。
- 第 6 行 · `GetGridItems` · 返回网格物品数组。
- 第 8 行 · `Clamp` · 将值限制在给定上下限内。

<details><summary>展开 C++ 实现</summary>

```cpp
void UpdateNearby()
 {
    Nearby.Reset();
    if(!Player.IsValid() || !Player->SearchedChest.IsExplicitlyNull())return;
    for(TActorIterator<ARaidGroundLoot> It(Player->GetWorld());It;++It)
        if(It->Reachable(Player.Get()) && !It->Items->GetGridItems().IsEmpty())Nearby.Add(*It);
    Nearby.Sort([this](const auto& A,const auto& B){return Player->GetSquaredDistanceTo(A.Get())<Player->GetSquaredDistanceTo(B.Get());});
    Scroll=FMath::Clamp(Scroll,0,FMath::Max(0,Nearby.Num()-VisibleRows));
 }
```

</details>

#### Tick
每帧维持附近区域显示。[定位到实现](Source/wangyi/Private/UI/RuinsStorageView.cpp#L57)

~~~text
Now 未到 NextRefresh → 本帧不查
到时且玩家有效 → 下次设为 Now+0.18 → 更新附近物品并请求重绘。
~~~

- 第 4 行 · `UpdateNearby` · 更新附近可访问的掉落物。

<details><summary>展开 C++ 实现</summary>

```cpp
virtual void Tick(const FGeometry& G,double Now,float Dt)override
 {
    SLeafWidget::Tick(G,Now,Dt);
    if(Player.IsValid() && Now>=NextRefresh){NextRefresh=Now+.18;UpdateNearby();Invalidate(EInvalidateWidgetReason::Paint);}
 }
```

</details>

#### AExtractionGold::AExtractionGold
构建金币拾取对象。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L95)

~~~text
创建金币拾取演员 → 初始化根组件 → 由 Collect 校验拾取并结算收益。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
AExtractionGold::AExtractionGold() { RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root")); }
```

</details>

#### AExtractionGold::Collect
校验玩家和距离，加钱成功后销毁拾取物。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L96)

~~~text
已拾取 / 太远 / 玩家无效 → false
AddGold 成功 → 标为已收集并销毁场景对象。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool AExtractionGold::Collect(ACombatCharacter* Player)
{
 ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if (!HasAuthority() || bCollected || !Mode || Player!=Mode->GetRunPlayer() || !IsValid(Player) || GetDistanceTo(Player)>200.f || !Mode->AddGold(Amount)) return false;
 bCollected=true; Destroy(); return true;
}
```

</details>

#### ARaidGroundLoot::ARaidGroundLoot
创建地面掉落演员和它的库存。[定位到实现](Source/wangyi/Private/Gameplay/RaidLoot.cpp#L45)

~~~text
地面物实例 → 建立外观和库存组件 → 生成后可显示、被检测和拾取。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
ARaidGroundLoot::ARaidGroundLoot()
{
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PickupMesh"));RootComponent=Visual;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if(Mesh.Succeeded())Visual->SetStaticMesh(Mesh.Object);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);Visual->SetCanEverAffectNavigation(false);
    Items=CreateDefaultSubobject<UInventoryComponent>(TEXT("GroundStack"));Items->Slots.Reset();
}
```

</details>

#### ARaidGroundLoot::BeginPlay
按 PointID 还原已有记录或按出现概率首次生成。[定位到实现](Source/wangyi/Private/Gameplay/RaidLoot.cpp#L53)

~~~text
PointID 有已生成记录 → LoadContents
首次 → 判 AppearanceChance 并单份 Roll → 写回记录，Sync。
~~~

- 第 11 行 · `Roll` · 逐份判断是否续刷，按稀有度与候选权重抽物品，再尝试入格。
- 第 12 行 · `GetGridItems` · 返回网格物品数组。
- 第 13 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。
- 第 14 行 · `Sync` · 回写剩余物品，已拿空则销毁地面对象。

<details><summary>展开 C++ 实现</summary>

```cpp
void ARaidGroundLoot::BeginPlay()
{
    Super::BeginPlay();
    if(auto* GI=GetGameInstance())if(auto* Q=GI->GetSubsystem<URuinsQuests>();Q && Q->Warehouse)Items->ItemTable=Q->Warehouse->ItemTable;
    if(PointID.IsEmpty())PointID=GetPathName();
    auto* State=GetWorld()->GetSubsystem<URaidLootState>();
    auto& Record=State->Records.FindOrAdd(PointID);
    if(!Record.Searched){
        auto Random=State->Stream(PointID);Record.Searched=true;
        if(Random.FRand()<AppearanceChance)
            if(auto P=GetDefault<URaidLootSettings>()->Find(Pool))P->Roll(Items,Random,true);
        Record.Items=Items->GetGridItems();
    }else Items->LoadContents(Record.Items);
    Sync();
}
```

</details>

#### ARaidGroundLoot::Sync
回写剩余物品，已拿空则销毁地面对象。[定位到实现](Source/wangyi/Private/Gameplay/RaidLoot.cpp#L68)

~~~text
当前库存 → 更新本局 Records → 空则销毁地面物
有剩余则更新展示。
~~~

- 第 3 行 · `GetGridItems` · 返回网格物品数组。
- 第 7 行 · `GetDefinition` · 按 ItemID 查询数据表定义。

<details><summary>展开 C++ 实现</summary>

```cpp
void ARaidGroundLoot::Sync()
{
    const auto Contents=Items->GetGridItems();
    GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(PointID).Items=Contents;
    if(Contents.IsEmpty()){Destroy();return;}
    const FName ID=Contents[0].ItemID;
    if(auto D=Items->GetDefinition(ID);D && !D->GroundMesh.IsNull())
        if(auto Mesh=D->GroundMesh.LoadSynchronous()){Visual->SetStaticMesh(Mesh);Visual->SetWorldScale3D(FVector::OneVector);return;}
    Visual->SetWorldScale3D(ID==TEXT("SurveyBlade")?FVector(.08,.42,.09):ID==TEXT("StoneVest")?FVector(.28,.32,.15):FVector(.16,.16,.24));
}
```

</details>

#### ARaidGroundLoot::Reachable
用角色位置与遮挡判定掉落物是否可达。[定位到实现](Source/wangyi/Private/Gameplay/RaidLoot.cpp#L78)

~~~text
地面物 + 玩家 → 校验距离与遮挡 → 决定能否进附近栏、能否直接拾取。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool ARaidGroundLoot::Reachable(const AActor* Player)const
{
    if(!IsValid(Player)||IsActorBeingDestroyed())return false;
    const auto* Settings=GetDefault<URaidLootSettings>();
    if(GetDistanceTo(Player)>Settings->SearchRadius || FMath::Abs(GetActorLocation().Z-Player->GetActorLocation().Z)>Settings->SearchHeight)return false;
    FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(GroundLootReach),false,Player);
    return !GetWorld()->LineTraceSingleByChannel(Hit,Player->GetActorLocation(),GetActorLocation(),ECC_Visibility,Params) || Hit.GetActor()==this;
}
```

</details>

#### URaidLootSettings::DropFor
按死亡怪物类找专属配置，逐条抽材料，找到地面后生成可拾取堆叠。[定位到实现](Source/wangyi/Private/Gameplay/RaidLoot.cpp#L114)

怪物实际类 → 找最近匹配的类配置 → 每行材料独立掷概率和数量 → 按堆叠上限拆分 → 找地面并生成。

~~~text
一次死亡 → 同一个怪物配置 → 逐行判定
                           ├─ 身体碎片：随机数 < 本行 Chance？ → 抽本行数量
                           └─ 怪物核心：随机数 < 本行 Chance？ → 抽本行数量

碎片  核心    本次命中结果（仍需地面检测与生成成功）
 ✓     ✗      只出碎片
 ✗     ✓      只出核心
 ✓     ✓      两种都出
 ✗     ✗      两种都未命中
~~~

- 第 6 行 · `FindByPredicate` · 用谓词逐项匹配，返回首个匹配项或空指针。
- 第 19 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 20 行 · `Clamp` · 将值限制在给定上下限内。
- 第 21 行 · `RandRange` · 在配置区间内选取数量或随机值。
- 第 24 行 · `GetItemMaxStack` · 查询堆叠上限。

<details><summary>展开 C++ 实现</summary>

```cpp
void URaidLootSettings::DropFor(AActor* Enemy) const
{
    if (!IsValid(Enemy) || !Enemy->HasAuthority()) return;
    const FMonsterLootProfile* Profile=nullptr;
    for (auto* Class=Enemy->GetClass(); Class && !Profile; Class=Class->GetSuperClass())
        Profile=MonsterDrops.FindByPredicate([Class](const auto& P){return P.Monster.ToSoftObjectPath()==FSoftObjectPath(Class);});
    if (!Profile) return;
    UE_LOG(LogTemp,Verbose,TEXT("MaterialDrops %s: %d entries"),*Enemy->GetName(),Profile->Materials.Num());
    auto* World=Enemy->GetWorld();
    auto* GI=World->GetGameInstance();
    auto* Quest=GI?GI->GetSubsystem<URuinsQuests>():nullptr;
    if (!Quest || !Quest->Warehouse) return;
    auto* State=World->GetSubsystem<URaidLootState>();
    auto Random=State->Stream(FGuid::NewGuid().ToString());
    const FVector Origin=Enemy->GetActorLocation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MaterialDrop),false,Enemy);
    for (const auto& Row:Profile->Materials)
    {
        if (Row.MinCount<1 || Row.MinCount>99 || Row.MaxCount<Row.MinCount || !Quest->Warehouse->GetDefinition(Row.Item)
            || Random.FRand()>=FMath::Clamp(Row.Chance,0.f,1.f)) continue;
        int32 Left=Random.RandRange(Row.MinCount,FMath::Min(Row.MaxCount,99));
        while (Left>0)
        {
            const int32 Count=FMath::Min(Left,FMath::Max(1,Quest->Warehouse->GetItemMaxStack(Row.Item)));
            Left-=Count;
            FVector At=Origin;
            FHitResult Floor;
            const FVector Side=Origin+FVector(Random.FRandRange(-42,42),Random.FRandRange(-42,42),0);
            const bool Free=!World->LineTraceTestByChannel(Origin,Side,ECC_Visibility,Query);
            if (!World->LineTraceSingleByChannel(Floor,Free?Side:Origin,(Free?Side:Origin)-FVector(0,0,1000),ECC_Visibility,Query))
                continue;
            At=Floor.ImpactPoint+FVector(0,0,3);
            FTransform T(At);
            auto* Ground=World->SpawnActorDeferred<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T);
            if(!Ground)continue;
            Ground->PointID=FGuid::NewGuid().ToString();
            auto& Record=State->Records.FindOrAdd(Ground->PointID);
            FInventoryItem Item; Item.UID=1; Item.ItemID=Row.Item; Item.StackCount=Count;
            Record.Items={Item};Record.Searched=true;
            Ground->FinishSpawning(T);
        }
    }
}
```

</details>

#### ARuinsMapCharacter::RefreshInteraction
更新当前准星或附近可交互对象的提示。[定位到实现](Source/wangyi/Private/Characters/RuinsMapCharacter.cpp#L235)

~~~text
扫描可交互目标 → 更新本帧的候选与提示 → 让操作键指向当前能使用的对象。
~~~

- 第 28 行 · `Reachable` · 用角色位置与遮挡判定掉落物是否可达。
- 第 50 行 · `NearSite` · 先确认调查待完成，再比较玩家与目标点的距离。

<details><summary>展开 C++ 实现</summary>

```cpp
void ARuinsMapCharacter::RefreshInteraction()
{
    InteractionTarget.Reset();
    InteractionPrompt.Empty();
    if (bInventoryOpen) return;
    float BestScore = TNumericLimits<float>::Max();
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Candidate = *It;
        float Distance = GetDistanceTo(Candidate);
        float Radius = 200.f;
        FVector TargetLocation = Candidate->GetActorLocation() + FVector(0.f, 0.f, 35.f);
        FString Prompt;
        if (const ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Candidate))
        {
            Distance = Door->InteractionDistance(this);
            Radius = Door->InteractionRadius;
            TargetLocation = Door->GetInteractionLocation();
            Prompt = Door->bLocked ? (HasKey(Door->KeyId) ? TEXT("E  Unlock and open") : TEXT("Locked - find key: ") + Door->KeyId.ToString())
                                  : (Door->bOpen ? TEXT("E  Close door") : TEXT("E  Open door"));
        }
        else if (const AExtractionChest* Chest = Cast<AExtractionChest>(Candidate))
        {

            Prompt = Chest->bLocked ? TEXT("Chest locked - open its linked chest") : TEXT("E  Search chest");
        }
        else if(auto* Ground=Cast<ARaidGroundLoot>(Candidate)){
            if(!Ground->Reachable(this))continue;
            Radius=GetDefault<URaidLootSettings>()->SearchRadius;TargetLocation=Ground->GetActorLocation();Prompt=TEXT("E  拾取");
        }
        else if (Candidate->IsA<AExtractionGold>()) Prompt = TEXT("E  Collect gold");
        else continue;
        if (Distance > Radius || Distance >= BestScore) continue;

        // Do not interact through a wall. The imported visible chest may be a separate actor.
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinsInteraction), false, this);
        if (GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0.f, 0.f, 35.f), TargetLocation, ECC_Visibility, Query))
        {
            const ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Candidate);
            const bool bDoorLeaf = Door && (Hit.GetActor() == Door->LeftLeaf || Hit.GetActor() == Door->RightLeaf);
            const bool bLootVisual = Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RuinsLootVisual"))
                && FVector::Dist(Hit.ImpactPoint, TargetLocation) <= 100.f;
            if (Hit.GetActor() != Candidate && !bDoorLeaf && !bLootVisual) continue;
        }
        BestScore = Distance;
        InteractionTarget = Candidate;
        InteractionPrompt = Prompt;
    }
    if (GetGameInstance()->GetSubsystem<URuinsQuests>()->NearSite(GetActorLocation())) InteractionPrompt=TEXT("E  调查遗迹");
}
```

</details>

#### ARuinsMapCharacter::MapInteract
按角色的交互优先顺序处理调查、箱子等场景目标。[定位到实现](Source/wangyi/Private/Characters/RuinsMapCharacter.cpp#L287)

~~~text
玩家交互事件 → 按函数内顺序尝试目标 → 成功处理的分支提前返回 → 同一按键不会依次打开所有东西。
~~~

- 第 4 行 · `RefreshInteraction` · 更新当前准星或附近可交互对象的提示。
- 第 5 行 · `Survey` · 在有效范围内设置本局调查标志，留到撤离结算。
- 第 7 行 · `Interact` · 取焦点站点，按类型分派到面板或出发门。
- 第 21 行 · `PickupGround` · 尝试把地面物品接收到角色容器，同步地面剩余内容。
- 第 25 行 · `Collect` · 校验玩家和距离，加钱成功后销毁拾取物。

<details><summary>展开 C++ 实现</summary>

```cpp
void ARuinsMapCharacter::MapInteract()
{
    if (!CanControl() || bInventoryOpen) return;
    RefreshInteraction();
    if (GetGameInstance()->GetSubsystem<URuinsQuests>()->Survey(GetActorLocation())) {ShowNotice(TEXT("调查已记录 · 请在本局安全撤离"));return;}
    AActor* Target = InteractionTarget.Get();
    if (ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Target)) Door->Interact(this);
    else if (AExtractionChest* Chest = Cast<AExtractionChest>(Target))
    {
        const bool First=!Chest->bOpened;
        if (Chest->Open(this))
        {

            if(First)ShowNotice(FString::Printf(TEXT("已搜索 · +%d 金币"),Chest->GoldReward));
            if (First && !Chest->ChainGroup.IsNone())
                for (TActorIterator<ARuinsMapDoor> It(GetWorld()); It; ++It)
                    if (It->KeyId == Chest->ChainGroup) { GrantKey(Chest->ChainGroup); break; }
        }
        else ShowNotice(Chest->bLocked ? TEXT("Find the linked chest first") : TEXT("Cannot collect: inventory full or loot unavailable"));
    }
    else if(auto* Ground=Cast<ARaidGroundLoot>(Target)) PickupGround(Ground);
    else if (AExtractionGold* Gold = Cast<AExtractionGold>(Target))
    {
        const int32 Amount = Gold->Amount;
        if (Gold->Collect(this)) ShowNotice(FString::Printf(TEXT("+%d gold"), Amount));
    }
    RefreshInteraction();
}
```

</details>

#### ARuinsMapCharacter::CanUseLoot
验证来源容器属于当前可用的箱子或可触及的地面掉落。[定位到实现](Source/wangyi/Private/Characters/RuinsMapCharacter.cpp#L327)

~~~text
有 SearchedChest → 只核对同一箱子及 CanSearch
否则 → 须为地面物自己的容器且 Reachable。
~~~

- 第 4 行 · `CanSearch` · 检查锁定、距离和射线遮挡。
- 第 6 行 · `Reachable` · 用角色位置与遮挡判定掉落物是否可达。

<details><summary>展开 C++ 实现</summary>

```cpp
bool ARuinsMapCharacter::CanUseLoot(UInventoryComponent* Container)const
{
    if(!Container || !bInventoryOpen)return false;
    if(auto* Chest=SearchedChest.Get())return Chest->Loot==Container && Chest->CanSearch(this);
    auto* Ground=Cast<ARaidGroundLoot>(Container->GetOwner());
    return Ground && Ground->Items==Container && Ground->Reachable(this);
}
```

</details>

#### ARuinsMapCharacter::PickupGround
尝试把地面物品接收到角色容器，同步地面剩余内容。[定位到实现](Source/wangyi/Private/Characters/RuinsMapCharacter.cpp#L334)

~~~text
地上一摞 6 → ReceiveLoot 实收 2 → 地面减到 4 再 Sync
实收 0 → 提示整理，保留整摞。
~~~

- 第 3 行 · `Reachable` · 用角色位置与遮挡判定掉落物是否可达。
- 第 4 行 · `GetGridItems` · 返回网格物品数组。
- 第 7 行 · `ReceiveLoot` · 先补未满堆叠，再安排剩余数量，返回实际接收数。
- 第 10 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。
- 第 10 行 · `Sync` · 回写剩余物品，已拿空则销毁地面对象。

<details><summary>展开 C++ 实现</summary>

```cpp
void ARuinsMapCharacter::PickupGround(ARaidGroundLoot* Ground)
{
    if(!Ground || !Ground->Reachable(this))return;
    auto Contents=Ground->Items->GetGridItems();
    if(Contents.IsEmpty())return;
    auto& Stack=Contents[0];
    int32 Count=InventoryComponent->ReceiveLoot(Stack.ItemID,Stack.StackCount);
    if(!Count){ShowNotice(TEXT("背包空间不足 · Tab 整理"));return;}
    Stack.StackCount-=Count;if(!Stack.StackCount)Contents.Reset();
    Ground->Items->LoadContents(Contents);Ground->Sync();
    ShowNotice(FString::Printf(TEXT("已拾取 ×%d"),Count));
}
```

</details>

#### ARuinsMapCharacter::DropAtFeet
检查来源和角色位置，将指定实例转为脚下的地面掉落。[定位到实现](Source/wangyi/Private/Characters/RuinsMapCharacter.cpp#L346)

~~~text
从允许的来源找 UID → 向下找落点 → 创建地面记录 → 移除来源
保险箱保存失败 → 恢复来源并清空地面物。
~~~

- 第 5 行 · `FindItem` · 按 UID 查找网格或槽中实例并输出副本。
- 第 19 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 19 行 · `DropItem` · 按 UID 移出物品并返回掉出的实例。
- 第 20 行 · `SaveStorage` · 取保险箱快照，在营地还取背包和仓库，然后统一提交。
- 第 21 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。
- 第 21 行 · `Sync` · 回写剩余物品，已拿空则销毁地面对象。

**代入一次执行。** 按执行顺序看三份状态：① 射线向下 230 找地板，失败时来源物品仍在。② 给新地面对象写 PointID、物品记录和 Searched，再完成生成，避免地面对象自行随机刷物。③ 备份来源后移除 UID。若来源是保险箱且保存失败，恢复来源、清空地面容器并 Sync，以免留下复制品。

<details><summary>展开 C++ 实现</summary>

```cpp
bool ARuinsMapCharacter::DropAtFeet(UInventoryComponent* From,int32 UID)
{
    auto* Q=GetGameInstance()->GetSubsystem<URuinsQuests>();
    FInventoryItem I;
    if(!bInventoryOpen || (From!=InventoryComponent && From!=Q->Safe) || !From->FindItem(UID,I))return false;
    FHitResult Floor;
    if(!GetWorld()->LineTraceSingleByChannel(Floor,GetActorLocation(),GetActorLocation()-FVector(0,0,230),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(DropFloor),false,this)))return false;
    FTransform T(Floor.ImpactPoint+FVector(0,0,14));
    auto* Ground=GetWorld()->SpawnActorDeferred<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T);
    if(!Ground)return false;
    Ground->PointID=FGuid::NewGuid().ToString();
    Ground->Items->ItemTable=InventoryComponent->ItemTable;
    Ground->Items->GridWidth=Ground->Items->GridHeight=FMath::Max(InventoryComponent->GridWidth,InventoryComponent->GridHeight);
    Ground->AppearanceChance=0;
    auto& Record=GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(Ground->PointID);
    I.GridX=I.GridY=0;I.Container=EContainerType::Grid;I.SlotIndex=INDEX_NONE;
    Record.Items={I};Record.Searched=true;
    Ground->FinishSpawning(T);
    const auto Before=From->Contents();From->DropItem(UID);
    if(From==Q->Safe && !Q->SaveStorage()){
        From->LoadContents(Before);Ground->Items->LoadContents({});Ground->Sync();return false;
    }
    return true;
}
```

</details>

#### AEnemyCharacter::Died
权威端只处理一次死亡，生成材料掉落，停止当前行为并进入死亡表现。[定位到实现](Source/wangyi/Private/AI/EnemyCharacter.cpp#L86)

~~~text
仅权威端、尚未进入死亡 → 设置死亡开始时刻 → DropFor 结算材料 → 后续走死亡表现。
~~~

- 第 6 行 · `DropFor` · 按死亡怪物类找专属配置，逐条抽材料，找到地面后生成可拾取堆叠。

<details><summary>展开 C++ 实现</summary>

```cpp
void AEnemyCharacter::Died()
{
	if (!HasAuthority() || DeathStart >= 0.0) return;
    const AGameStateBase* State = GetWorld()->GetGameState();
    DeathStart = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    GetDefault<URaidLootSettings>()->DropFor(this);
    AAIController* AI = Cast<AAIController>(GetController());
    if (AI)
    {
        if (auto* Brain = AI->GetBrainComponent()) Brain->StopLogic(TEXT("Died"));
        AI->StopMovement();
        AI->ClearFocus(EAIFocusPriority::Gameplay);
    }
    if (IsValid(CurrentWeapon)) CurrentWeapon->StopFire();
    AIPerceptionComponent->SetComponentTickEnabled(false);
    OnRep_DeathStart();
    ForceNetUpdate();
    Super::Died();
    if (IsValid(AI)) AI->Destroy();
}
```

</details>

### 本功能调用的共用实现

下面保留本操作实际调用的共用函数，便于在本章连续跟读。

#### URuinsQuests::TransferItem
复核两边访问权，拍快照，转移后按需存档；失败还原，成功同步点位。[定位到实现](Source/wangyi/Private/Quests/QuestStorage.cpp#L81)

来源/目标权限 → 保存两边快照 → 移动 → 若涉及营地或保险箱则保存 → 写失败用快照复原，否则同步点位。

~~~text
允许访问 From 和 To？
 ├─ 否 → 不移动
 └─ 是 → 保存 Before 和 Other，拒绝将地面容器作为目标
           ├─ 地面来源 → MoveLootStack
           └─ 普通来源 → Transfer
                │移动成功
                ▼
        在营地，或任一端为保险箱？
           ├─ 否 → 同步有关的箱子 / 地面点位
           └─ 是 → SaveStorage
                      ├─ ✓ → 同步有关点位
                      └─ ✗ → 分别恢复来源与目标快照
~~~

- 第 6 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 6 行 · `CanUseLoot` · 验证来源容器属于当前可用的箱子或可触及的地面掉落。
- 第 9 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 12 行 · `MoveLootStack` · 先试整摞普通转移；不能整摞转入时再按可用容量部分合摞。
- 第 12 行 · `Transfer` · 先复核，再从来源移动到目标位置，处理同容器和跨容器差异。
- 第 13 行 · `SaveStorage` · 取保险箱快照，在营地还取背包和仓库，然后统一提交。
- 第 14 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。
- 第 17 行 · `SyncLoot` · 将剩余箱物和已搜标记写回本局记录。
- 第 18 行 · `Sync` · 回写剩余物品，已拿空则销毁地面对象。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::TransferItem(UInventoryComponent* From,int32 UID,UInventoryComponent* To,bool Rotated,FIntPoint Cell,int32 Slot)
{
    auto* Player=RunBag.IsValid()?Cast<ARuinsMapCharacter>(RunBag->GetOwner()):nullptr;
    auto Allowed=[this,Player](UInventoryComponent* C)
    {
        return C && (Hub() ? C==Safe || C==Warehouse || C==CampPack : bRun && (C==RunBag.Get() || C==Safe || (Player && Player->CanUseLoot(C))));
    };
    if(!Allowed(From) || !Allowed(To))return false;
    const auto Before=From->Contents(),Other=To->Contents();
    if(Cast<ARaidGroundLoot>(To->GetOwner()))return false;
    bool GroundSource=From->GetOwner() && From->GetOwner()->IsA<ARaidGroundLoot>();
    if(!(GroundSource?To->MoveLootStack(From,UID,Rotated,Cell,Slot):To->Transfer(From,UID,Rotated,Cell,Slot)))return false;
    if((Hub() || From==Safe || To==Safe) && !SaveStorage()){
        From->LoadContents(Before);if(From!=To)To->LoadContents(Other);return false;
    }
    for(auto* Bag:{From,To}){
        if(auto* Chest=Cast<AExtractionChest>(Bag->GetOwner()))Chest->SyncLoot();
        if(auto* Ground=Cast<ARaidGroundLoot>(Bag->GetOwner()))Ground->Sync();
    }
    return true;
}
```

</details>

### 实机核对

让怪物材料落地，打开附近栏并拖向容量不足的同类摞；检查目标增加的数量与地面减少的数量一致。

<a id="feature-11"></a>

## 10. 撤离区域与毒雾判定

### 设计思路与实现选择

撤离区可以旋转，毒雾区也可能与安全区重叠。实现把“人在盒子中吗”“当前时间危险吗”“是否享有撤离区保护”拆成三个独立判断，最后才决定是否造成伤害。

~~~text
世界坐标 → 盒子本地坐标 → 是否在 ±Extent 内      激活 ∧ 位于雾区 ∧ 无撤离保护 → 伤害
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | 盒组件保存变换与范围，FBox 用于本地点包含测试。Elapsed、ActivateAt 和 WarningSeconds 决定时间阶段，bActive 与 bWarning 保存上一次状态供比较。 |
| 算法如何运行 | ContainsPlayer 对玩家位置做逆变换，用 IsInsideOrOn 判断内部及边界。毒雾在权威端检查对局时间，遍历普通撤离区得到保护标记；满足伤害条件时按每秒伤害乘 DeltaSeconds。状态改变才发 OnFogChanged。 |

把地图里的盒子旋转 45°，同一段本地范围判断仍然有效。玩家同时处于雾区与普通撤离区时，安全区保护优先。 [对应源码](Source/wangyi/Private/Gameplay/ExtractionActors.cpp)

玩家进入撤离区域后，游戏用区域的局部坐标判断是否处于边界内；毒雾激活后还会检查撤离区的保护条件。下面按区域构造、位置判断和毒雾更新的顺序读实现。

### 本功能的函数实现

#### AExtractionZone::AExtractionZone
创建撤离区域组件。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L12)

~~~text
创建撤离区 → 设定盒体组件 → ContainsPlayer 用该组件的变换与范围判断。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
AExtractionZone::AExtractionZone()
{
 Bounds=CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds")); RootComponent=Bounds;
 Bounds->SetBoxExtent(FVector(200.f,200.f,150.f)); Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
```

</details>

#### AExtractionZone::ContainsPlayer
检查玩家是否位于撤离区域。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L17)

玩家世界点 → 逆变换到盒子本地 → 与 ±Extent 比较 → 在内部或边界即 true。

~~~text
假设撤离盒本地 X 半宽 = 100，Y、Z 均位于盒内

   盒外        ┌────────── 盒内 ──────────┐    盒外
───────────── -100 ──────── 0 ───────── +100 ─── +101 ──► 本地 X
                ✓                         ✓        ✗

盒子可以旋转。先将玩家世界坐标逆变换到盒子自身坐标系，才能用这一条边界判断。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
bool AExtractionZone::ContainsPlayer(const AActor* Player) const
{
 if (!IsValid(Player)) return false;
 const FVector Local=Bounds->GetComponentTransform().InverseTransformPosition(Player->GetActorLocation());
 return FBox(-Bounds->GetUnscaledBoxExtent(),Bounds->GetUnscaledBoxExtent()).IsInsideOrOn(Local);
}
```

</details>

#### AExtractionFogZone::AExtractionFogZone
初始化雾区并开启更新。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L102)

~~~text
创建雾区体积并开启 Tick → 每帧具备检查预警、激活和伤害的入口。
~~~


<details><summary>展开 C++ 实现</summary>

```cpp
AExtractionFogZone::AExtractionFogZone() { PrimaryActorTick.bCanEverTick=true; }
```

</details>

#### AExtractionFogZone::Tick
在帧更新中处理雾区玩法。[定位到实现](Source/wangyi/Private/Gameplay/ExtractionActors.cpp#L103)

~~~text
权威端且对局运行 → 比时钟与激活时刻 → 更新预警/激活状态 → 再查玩家位置、撤离保护与伤害条件。
~~~

- 第 13 行 · `ContainsPlayer` · 检查玩家是否位于撤离区域。

<details><summary>展开 C++ 实现</summary>

```cpp
void AExtractionFogZone::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 ASurvivalGameMode* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
 if (!HasAuthority() || !Mode || !Mode->IsRunning()) return;
 const bool Active=Mode->Elapsed>=ActivateAt;
 const bool Warning=!Active && Mode->Elapsed>=ActivateAt-FMath::Max(0.f,WarningSeconds);
 if (Active!=bActive || Warning!=bWarning) { bActive=Active; bWarning=Warning; OnFogChanged(); }
 ACombatCharacter* Player=Mode->GetRunPlayer();
 // Keep extraction areas safe even if a fog volume overlaps them.
 bool bSafe=false;
 for (TActorIterator<AExtractionZone> It(GetWorld()); It; ++It)
  if (!It->IsA<AExtractionFogZone>() && It->ContainsPlayer(Player)) { bSafe=true; break; }
 if (bActive && !bSafe && ContainsPlayer(Player)) UGameplayStatics::ApplyDamage(Player,FMath::Max(0.f,DamagePerSecond)*DeltaSeconds,nullptr,this,nullptr);
 if (bActive && !bTreasureSpawned && TreasureClass && Mode->Elapsed>=TreasureAt)
 {
  if(auto* Treasure=GetWorld()->SpawnActor<AExtractionChest>(TreasureClass,GetActorTransform())){
      Treasure->RelicID="MistPearl";bTreasureSpawned=true;
  }
 }
}
```

</details>

### 实机核对

分别在撤离盒内外查看 ContainsPlayer 的结果。毒雾覆盖撤离盒时，跟踪 Tick 中保护条件的分支。

<a id="feature-8"></a>

## 11. 出战、撤离结算与存档

### 设计思路与实现选择

营地档案要跨地图和重启保留，局内拾取、调查标志和角色引用各有不同寿命。因此每次状态变化都要先决定“这次应保存哪些内容”，再由统一入口负责写盘。

~~~text
出战：档案包 → 局内包     成功撤离：局内包 → 档案包     调查：本局标记 → 成功撤离才计入进度
~~~

| 要读懂的问题 | 本项目的做法 |
|---|---|
| 数据如何表示 | URuinsQuests 是游戏实例子系统，持有档案 State；URuinsQuestSave 用物品数组保存 WarehouseItems、SafeItems 和 PackItems。RunBag 为弱引用，bRun 与 bSurveyed 标记当前对局。 |
| 算法如何运行 | BeginRun 在发放装备前先提交已清空出战包的档案，避免中途退出后重复领取。Commit 写入副本成功才替换 State；成功撤离时 Finish 将局内结果并入副本。保险操作单独触发保存，失败可恢复容器快照。 |

同一次失败撤离中，未带出的普通战利品会丢失，已经提交的击杀进度仍可保留，刚调查但尚未成功撤离的进度不会记入档案。三者差异来自各自的提交时机。 [对应源码](Source/wangyi/Private/Quests/QuestStorage.cpp)

~~~mermaid
flowchart TD
 Start["StartRun<br/>请求开始遗迹对局"] --> Begin["BeginRun<br/>暂存出战包，准备清空档案内的营地包"]
 Begin --> Commit["Commit<br/>检查可写性并尝试提交档案副本"]
 Commit --> Save["SaveGameToSlot<br/>将副本写入存档槽"]
 Save -.写入成功.-> State["State 指向新档案"]
 End["FinishRun<br/>把对局结果转为成功或失败"] --> Finish["Finish<br/>决定哪些本局状态可带回"]
 Finish --> Commit
 Survey["Survey<br/>记录本局已调查"] -.bSurveyed 由成功撤离读取.-> Finish
 Transfer["SaveStorage<br/>收集保险箱及适用的营地容器内容"] --> Commit
~~~

| 时机 | 调用与结果 |
|---|---|
| 开始一局 | BeginRun 保存营地出战包快照，先在档案副本清空 PackItems 并提交，再将原装备交给局内背包。这样中途退出不会同时保留营地和局内两套装备。 |
| 营地整理、局内移动保险物品 | TransferItem 先拍下两个容器的 Contents；移动成功后，营地操作或涉及 Safe 时调用 SaveStorage。写盘失败则 LoadContents 恢复来源和目标。局内普通背包与箱子之间移动不因此写入营地仓库。 |
| 成功撤离 | Finish(true, Inv) 将随身物品写入 PackItems，写入 SafeItems，并在已调查时记录进度。提交成功后结束本局。此处并未自动将背包物品全放进 WarehouseItems。 |
| 失败结束 | Finish(false, …) 跳过成功分支，不把当前随身战利品带回。保险物品此前通过保险相关操作保存；已提交的击杀进度与仅标记、未成功撤离的调查进度有不同结果。 |
| 存档无法读取或写入 | Initialize 发现已有档案但读不出时会禁止覆盖；Commit 先检查可写性，再 SaveGameToSlot，成功才替换 State。报价完成、按钮点击、存档成功是三个不同的节点。 |

### 源码拆解 · 存档提交：哪一行才算把结果交给玩家

**本段变量：** Next 是调用者传入的候选档案；ProfileSlot 是存档槽名；参数 0 是本地用户索引；bWritable 表示当前允许写档；Error 保存失败原因；State 是子系统随后供其他功能读取的当前档案。

源码：[Quests/RuinsQuests.cpp，第 81 行](Source/wangyi/Private/Quests/RuinsQuests.cpp#L81)。

~~~cpp
bool URuinsQuests::Commit(URuinsQuestSave* Next)
{
 if (!bWritable || !UGameplayStatics::SaveGameToSlot(Next,ProfileSlot,0)) {Error=TEXT("存档失败，请检查存储空间后重试");return false;}
 State=Next;Error.Reset();return true;
}
~~~

调用者负责构造 Next，这个函数只做最终提交。bWritable 为假时短路跳过磁盘写入；写盘返回 false 时设置 Error 并立即退出。只有成功才替换 State 指针、清空旧错误。因此调试重复领奖、材料未扣、重启丢失时，要分别检查候选 Next 是否正确、Commit 是否真的成功、成功后界面是否重新读取了真实容器。这是三个不同的故障点。

### 本功能的函数实现

#### URuinsQuests::Initialize
加载任务列表和档案；旧档读坏会禁止覆盖，最后初始化容器。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L69)

~~~text
载入任务资产 → 尝试读玩家档案 → 旧档读坏则禁写 → 缺 State 时建内存档案 → InitStorage。
~~~

- 第 7 行 · `LoadGameFromSlot` · 读取已有档案，再由调用方检查类型和结果。
- 第 11 行 · `InitStorage` · 创建仓库、营地包和保险容器，从档案恢复目录及内容。

<details><summary>展开 C++ 实现</summary>

```cpp
void URuinsQuests::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);
 List=LoadObject<URuinsQuestList>(nullptr,TEXT("/Game/任务/DA_遗迹任务列表.DA_遗迹任务列表"));
 if (UGameplayStatics::DoesSaveGameExist(ProfileSlot,0))
 {
  State=Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromSlot(ProfileSlot,0));
  if (!State) {bWritable=false;Error=TEXT("委托存档读取失败");}
 }
 if (!State) State=NewObject<URuinsQuestSave>(this);
 InitStorage();
}
```

</details>

#### URuinsQuests::Commit
先写 Next 到存档槽，成功才替换 State 并清除错误。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L81)

bWritable=false → 立即失败；可写 → SaveGameToSlot → 成功才 State=Next 并清 Error。

~~~text
原 State = A         候选 Next = B        调用结果
     A ────── bWritable=false ──────────────► false，State 仍指 A
     A ────── 写盘失败 ─────────────────────► false，State 仍指 A
     A ────── SaveGameToSlot(B) 成功 ───────► true， State 改指 B

调用方应在 true 后应用新库存。错误提示由 Commit 写入 Error。
~~~

- 第 3 行 · `SaveGameToSlot` · 执行写盘，返回值决定是否发布新状态。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::Commit(URuinsQuestSave* Next)
{
 if (!bWritable || !UGameplayStatics::SaveGameToSlot(Next,ProfileSlot,0)) {Error=TEXT("存档失败，请检查存储空间后重试");return false;}
 State=Next;Error.Reset();return true;
}
```

</details>

#### URuinsQuests::Finish
成功分支保存随身物与调查结果，之后收尾并释放本局引用。[定位到实现](Source/wangyi/Private/Quests/RuinsQuests.cpp#L140)

~~~text
成功撤离 → 拷贝本局包、保险及调查结果并提交
死亡跳过该步 → 从档案重建营地包并清本局标记。
~~~

- 第 6 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 7 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 10 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。
- 第 12 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。

**代入一次执行。** Success=false 会跳过整个存档分支，直接从已有 State 恢复营地包并结束本局。Success=true 且 Commit 失败则在清理 RunBag 之前返回 false；调用它的 FinishRun 也随即返回。因此写盘失败与正常死亡会走到不同的出口。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::Finish(bool Success,const UInventoryComponent* Inv)
{
 if (!bRun) return true;
 if (Success)
 {
  auto* N=DuplicateObject(State.Get(),this);
  if (Inv) N->PackItems=Inv->Contents();
  N->SafeItems=Safe->Contents();
  if (bSurveyed) N->Progress=1;
  if (!Commit(N)) return false;
 }
 CampPack->LoadContents(State->PackItems);RunBag.Reset();bRun=false;bSurveyed=false;return true;
}
```

</details>

#### URuinsQuests::InitStorage
创建仓库、营地包和保险容器，从档案恢复目录及内容。[定位到实现](Source/wangyi/Private/Quests/QuestStorage.cpp#L7)

~~~text
创建三个容器 → 配置物品目录和尺寸 → 分别 LoadContents → 恢复仓库、保险和营地出战包。
~~~

- 第 20 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 23 行 · `GetDefinition` · 按 ItemID 查询数据表定义。
- 第 31 行 · `GetItemMaxStack` · 查询堆叠上限。
- 第 32 行 · `AddItemAuto` · 构造试放实例，找空位并加入网格。
- 第 38 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 40 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。
- 第 42 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。

<details><summary>展开 C++ 实现</summary>

```cpp
void URuinsQuests::InitStorage()
{
    Warehouse=NewObject<UInventoryComponent>(this);
    Safe=NewObject<UInventoryComponent>(this);
    CampPack=NewObject<UInventoryComponent>(this);
    Warehouse->Slots.Reset();Safe->Slots.Reset();
    Warehouse->GridWidth=8;Warehouse->GridHeight=State->WarehouseRows;
    Safe->GridWidth=3;Safe->GridHeight=3;
    auto* Table=NewObject<UDataTable>(this);
    Table->RowStruct=FItemDefinition::StaticStruct();
    Warehouse->ItemTable=Safe->ItemTable=CampPack->ItemTable=Table;
    for(const auto& D:State->ItemCatalog) Table->AddRow(D.ItemID,D);
    if(auto* Definitions=GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();Definitions && Definitions->GetRowStruct()==FItemDefinition::StaticStruct()){
        for(const auto& Row:Definitions->GetRowMap()){
            const auto* D=reinterpret_cast<const FItemDefinition*>(Row.Value);Table->AddRow(D->ItemID,*D);
        }
    }
    if(State->GridVersion==0)
    {
        auto* N=DuplicateObject(State.Get(),this);
        for(const auto& Pair:State->Stash)
        {
            if(!Warehouse->GetDefinition(Pair.Key))
            {
                FItemDefinition D;D.ItemID=Pair.Key;D.DisplayName=FText::FromName(Pair.Key);
                Table->AddRow(D.ItemID,D);N->ItemCatalog.Add(D);
            }
            int Remaining=Pair.Value;
            while(Remaining>0)
            {
                const int Stack=FMath::Min(Remaining,FMath::Max(1,Warehouse->GetItemMaxStack(Pair.Key)));
                if(Warehouse->AddItemAuto(Pair.Key,Stack)==INDEX_NONE){Warehouse->GridHeight++;continue;}
                Remaining-=Stack;
            }
        }
        Safe->AddItemAuto(TEXT("SurveyBlade"));
        Warehouse->AddItemAuto(TEXT("StoneVest"));
        N->WarehouseRows=Warehouse->GridHeight;N->WarehouseItems=Warehouse->Contents();N->SafeItems=Safe->Contents();
        N->Stash.Reset();N->GridVersion=1;
        if(!Commit(N)) {Error=TEXT("旧仓库尚未迁移，请检查存档写入权限");bWritable=false;}
    }
    Warehouse->LoadContents(State->WarehouseItems);
    Safe->LoadContents(State->SafeItems);
    CampPack->LoadContents(State->PackItems);
}
```

</details>

#### URuinsQuests::BeginRun
先保存移出出战包后的档案，再把原装载交给局内角色。[定位到实现](Source/wangyi/Private/Quests/QuestStorage.cpp#L52)

~~~text
保留出战包快照 → 先提交已清空营地包的档案 → 再装入局内包 → bRun=true。
~~~

- 第 4 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 17 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。
- 第 19 行 · `LoadContents` · 重建网格与槽位，并维护后续分配 UID 所需状态。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::BeginRun(UInventoryComponent* Bag)
{
    if(!Bag) return false;
    auto* N=DuplicateObject(State.Get(),this);
    // Move ownership out of the durable camp pack before the raid; quitting cannot duplicate a loadout.
    N->PackItems.Reset();
    if(Bag->ItemTable && Bag->ItemTable!=Warehouse->ItemTable)
        for(auto& Pair:Bag->ItemTable->GetRowMap())
        {
            auto* D=reinterpret_cast<const FItemDefinition*>(Pair.Value);
            if(!D || D->ItemID.IsNone())continue;
            Warehouse->ItemTable->AddRow(D->ItemID,*D);
            N->ItemCatalog.RemoveAll([D](const FItemDefinition& Old){return Old.ItemID==D->ItemID;});
            N->ItemCatalog.Add(*D);
        }
    const auto Loadout=State->PackItems;
    if(!Commit(N))return false;
    Bag->ItemTable=Warehouse->ItemTable;
    if(!Loadout.IsEmpty()) Bag->LoadContents(Loadout);
    CampPack->LoadContents({});RunBag=Bag;bRun=true;bSurveyed=false;
    return true;
}
```

</details>

#### URuinsQuests::SaveStorage
取保险箱快照，在营地还取背包和仓库，然后统一提交。[定位到实现](Source/wangyi/Private/Quests/QuestStorage.cpp#L74)

~~~text
始终取保险箱快照
若在营地再取 CampPack、Warehouse → 合成档案副本 → Commit。
~~~

- 第 3 行 · `DuplicateObject` · 复制当前档案；接下来的修改先落在副本。
- 第 4 行 · `Contents` · 收集网格和已占装备槽作为容器快照。
- 第 5 行 · `Hub` · 用当前世界的 GameMode 判断是否在营地。
- 第 6 行 · `Commit` · 先写 Next 到存档槽，成功才替换 State 并清除错误。

<details><summary>展开 C++ 实现</summary>

```cpp
bool URuinsQuests::SaveStorage()
{
    auto* N=DuplicateObject(State.Get(),this);
    N->SafeItems=Safe->Contents();
    if(Hub()){N->PackItems=CampPack->Contents();N->WarehouseItems=Warehouse->Contents();}
    return Commit(N);
}
```

</details>

#### UInventoryComponent::GetRelicValue
取遗物定义中的撤离价值乘数量并累计。[定位到实现](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L612)

~~~text
每件遗物：非负撤离单价×非负数量 → 累加 → 限制返回值上界
其他物品不计。
~~~

- 第 6 行 · `GetDefinition` · 按 ItemID 查询数据表定义。

<details><summary>展开 C++ 实现</summary>

```cpp
int32 UInventoryComponent::GetRelicValue() const
{
 int64 Value=0;
 auto Accumulate=[&](const FInventoryItem& Item)
 {
  const FItemDefinition* Definition=GetDefinition(Item.ItemID);
  if (Definition && Definition->Type==EItemType::Relic) Value+=static_cast<int64>(FMath::Max(0,Definition->ExtractionValue))*FMath::Max(0,Item.StackCount);
 };
 for (const FInventoryItem& Item: GridItems) Accumulate(Item);
 for (const FInventorySlot& Entry: Slots) Accumulate(Entry.Item);
 return static_cast<int32>(FMath::Min<int64>(Value,MAX_int32));
}
```

</details>

#### ASurvivalGameMode::StartRun
验证角色和开局条件，BeginRun 成功后进入局内状态。[定位到实现](Source/wangyi/Private/Game/SurvivalGameMode.cpp#L22)

~~~text
验证开局和玩家 → 子系统 BeginRun → 成功才进入运行状态，失败提前返回。
~~~

- 第 4 行 · `BeginRun` · 先保存移出出战包后的档案，再把原装载交给局内角色。
- 第 8 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
bool ASurvivalGameMode::StartRun(ACombatCharacter* Player)
{
 if (!HasAuthority() || Result!=EExtractionResult::Waiting || !IsValid(Player) || Player->Health<=0.f) return false;
 if (auto* GI=GetGameInstance()) if (!GI->GetSubsystem<URuinsQuests>()->BeginRun(Player->FindComponentByClass<UInventoryComponent>())) return false;
 RunPlayer=Player; Result=EExtractionResult::Playing;
 Remaining=FMath::Max(1.f,RoundDuration); Elapsed=0.f; Gold=Kills=ExtractedValue=Score=0;
 ExitProgress=0.f; bExitOpen=false; TideStage=0; SpawnCountdown=0.f;
 OnUpdated.Broadcast(); return true;
}
```

</details>

#### ASurvivalGameMode::FinishRun
根据撤离结果请求子系统结算，存档失败时提前返回。[定位到实现](Source/wangyi/Private/Game/SurvivalGameMode.cpp#L99)

~~~text
Outcome → 换成是否成功撤离 → Quest.Finish → 写盘失败提前返回
成功继续执行对局结算。
~~~

- 第 8 行 · `Finish` · 成功分支保存随身物与调查结果，之后收尾并释放本局引用。
- 第 15 行 · `GetRelicValue` · 取遗物定义中的撤离价值乘数量并累计。
- 第 16 行 · `ClearInventory` · 清空网格与槽位中的物品。
- 第 18 行 · `CloseStorage` · 移除视口面板，清空搜索对象，恢复游戏输入并隐藏鼠标。
- 第 29 行 · `Broadcast` · 通知监听者重新读取已变化的状态。

<details><summary>展开 C++ 实现</summary>

```cpp
void ASurvivalGameMode::FinishRun(EExtractionResult Outcome)
{
 if (!IsRunning() || (Outcome!=EExtractionResult::Extracted && Outcome!=EExtractionResult::Dead && Outcome!=EExtractionResult::TimedOut)) return;
 if (auto* GI=GetGameInstance())
 {
  auto* Quest=GI->GetSubsystem<URuinsQuests>();
  auto* Inventory=RunPlayer.IsValid()?RunPlayer->FindComponentByClass<UInventoryComponent>():nullptr;
  if (!Quest->Finish(Outcome==EExtractionResult::Extracted,Inventory)) return;
 }
 Result=Outcome; CarriedValue=0;
 if (ACombatCharacter* Player=RunPlayer.Get())
 {
  if (UInventoryComponent* Inventory=Player->FindComponentByClass<UInventoryComponent>())
  {
   CarriedValue=Inventory->GetRelicValue();
   if (Outcome!=EExtractionResult::Extracted) Inventory->ClearInventory();
  }
  if(auto* Explorer=Cast<ARuinsMapCharacter>(Player)) Explorer->CloseStorage();
  Player->GetCharacterMovement()->StopMovementImmediately();
  if (IsValid(Player->CurrentWeapon)) Player->CurrentWeapon->StopFire();
  Player->GetCharacterMovement()->DisableMovement();
  if (APlayerController* PC=Cast<APlayerController>(Player->GetController())) Player->DisableInput(PC);
 }
 const bool bSuccess=Outcome==EExtractionResult::Extracted;
 ExtractedValue=bSuccess ? CarriedValue : 0;
 Score=bSuccess ? FMath::RoundToInt(Elapsed)+Gold+Kills*10+ExtractedValue : 0;
 if (!bSuccess) Gold=0;
 for (TActorIterator<AAIController> It(GetWorld()); It; ++It) { It->StopMovement(); if (It->GetBrainComponent()) It->GetBrainComponent()->StopLogic(TEXT("Run ended")); }
 OnUpdated.Broadcast();
}
```

</details>

### 实机核对

带一件搜来的物品撤离，再次进入营地查看随身包；另开一局死亡，核对背包、保险箱和调查进度分别保留了什么。
