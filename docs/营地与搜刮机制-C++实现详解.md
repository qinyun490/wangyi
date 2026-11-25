# 《秘境迷踪》营地与搜刮机制：从玩家操作读懂 C++

本文对应 main 的营地功能版本 `8edb91f`。推荐第一次阅读时沿着一把短剑走：在营地用残片合成 → 从仓库拖到背包 → 带进遗迹 → 搜箱 → 撤离 → 把收集物入库并交任务。下文的坐标、余额和堆叠数量是算例；物品 ID、默认配方和价格取自项目配置。

**想学代码怎么写，先看下面的「源码精读」；想查玩家操作与配置，再看后面的第 1～9 节。** 代码框摘自本项目，标题给出源文件和行号；正文里的数值推演是教学示例。读每段时可以先问：这行改的是局部变量、控件状态、真实容器，还是存档？

## 函数关系速查：是谁调用谁？

下面每一行是一次玩家操作。箭头表示调用；分号隔开不同事件。比如“接任务”和“打死怪物”是两次独立事件，Accept 不会主动调用 Kill。它们之所以能接上，是因为后来触发的函数读取了前一个函数留下的状态。

| 玩家操作 | 调用关系与返回结果 |
|---|---|
| 在委托板接任务 | 界面 UQuestBoardScreen::Accept → 子系统 URuinsQuests::Accept(Selected) → Unlocked 检查前置 → Commit 写入 Active。结果返回界面后 Refresh 重画列表。Selected 是玩家点亮的条目，Active 才是实际已接任务；光点选不会接取。 |
| 击杀、查看进度、领奖 | 击杀归属判定 → Kill → Commit 保存 Progress；HUD 单独调用 Track → Score 读取进度；回营地点交付 → 界面 Claim → 子系统 Claim → Score 复核 → Commit → Warehouse->LoadContents。HUD 读取进度不会增加进度。 |
| 调查并撤离 | Survey → NearSite → SitePending；通过后只设 bSurveyed。下一次撤离事件调用 Finish(true, Inv) 时才根据 bSurveyed 写入 Progress 并 Commit。两步靠本局标记衔接。 |
| 选配方、改数量、点确认 | Select 或 ChangeQuantity → UpdateQuote → QuoteCamp(Order)，返回报价给控件；随后 Confirm → ConfirmCamp(Order, Quote) → 再次 QuoteCamp。有效且一致才 Commit → LoadContents。最后界面 UpdateQuote，显示成交后还可以做几份。购买、出售使用同一入口，由 Order.Action 选择分支。 |
| 升级合成台、商店或仓库 | 商店/合成界面的 Upgrade 或仓库升级回调 → UpgradeFacility → FacilityLevel 读当前等级、UpgradeMaterials 找下一等级的材料表 → 检查并试扣 → Commit → 更新仓库。UpgradeRequirements 给提示框提供文字，并不是扣料函数。 |
| 从保险箱向背包拖动 | OnMouseButtonDown → Pick → Preview；OnMouseMove → Move，命中改变时 → Preview(true) → Fits → **目标组件** CanTransfer。普通空网格走 FitsGrid → RectOverlap；装备槽改走 DoesFitSlot；可叠放位置走堆叠检查。按 R 是另一条入口：OnKeyDown → Turn → Preview(false)。 |
| 松开鼠标 | OnMouseButtonUp → Move 更新最后落点 → 合法才 TransferItem。普通物品走目标组件 Transfer → CanTransfer 复核 → 从来源移除并放入目标；地面来源先走 MoveLootStack，整摞转不了时再尝试部分合摞。营地或涉及保险箱时 TransferItem → SaveStorage → Commit；失败用移动前快照恢复。 |
| 搜箱和再打开 | AExtractionChest::Open → CanSearch；首次搜索调用掉落池 Roll → 目标容器 ReceiveLoot，再 SyncLoot 并打开背包。再次 Open 若 bOpened 已为真，只打开现有内容；不会再次调用 Roll。拿走物品后 TransferItem 再调用 SyncLoot，记住剩余内容。 |
| 一键入库 | DepositAll → 对背包网格物品逐个调用 Warehouse->AutoTransfer → 找可合摞目标或 FindFirstFit → Transfer。循环完成后统一 SaveStorage。单件因为空间不足留下，与最后存档失败导致整次恢复，是不同分支。 |

**沿一次调用看参数怎么传。** 假设从保险箱拿的是 UID=17 的短剑，鼠标在背包第 (3,2) 格，旋转后 Grip=(1,0)。界面算出左上角 (2,2)，把“保险箱、17、背包、已旋转、(2,2)、无装备槽”交给 TransferItem。它让**背包**调用 Transfer，把**保险箱**作为 Source 传入。因此同样的名字在两层里对应的是：界面 Last.Bag → 子系统 To → 组件成员函数中的 this，三者都指目标背包。来源和目标不要读反；UID=17 是在来源容器里查的，不保证转入后仍叫 17。

## 源码精读：沿着调用链看关键判断
### ① 前置条件不是硬编码的任务顺序：Unlocked 怎样计算真假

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

### ② 接任务：为什么先复制 State，又为什么只有一个任务能生效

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

### ③ 交任务：为什么扣材料要倒序，而不是正序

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

### ④ UI 选择一摞：Index、UID 和数量为何分开传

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

### ⑤ 合成扣料循环：为什么排序的是下标，而不是仓库本身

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

### ⑥ 确认不是直接应用预览：如何拦住过期订单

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

### ⑦ 卖一摞的一部分：谓词如何锁定具体物品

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

### ⑧ 放置：用矩形分离判断，为什么相邻两件不算碰撞

**本段变量：** X1、Y1 是待比较矩形一的左上角，W1、H1 是宽高；后缀 2 表示第二个矩形。全都以格为单位，不是屏幕像素，也不是角色的世界坐标。

源码：[Inventory/InventoryComponent.cpp，第 150 行](Source/wangyi/Private/Inventory/InventoryComponent.cpp#L150)。

~~~cpp
bool UInventoryComponent::RectOverlap(int32 X1, int32 Y1, int32 W1, int32 H1, int32 X2, int32 Y2, int32 W2, int32 H2) const
{
	return !(X1 + W1 <= X2 || X2 + W2 <= X1 || Y1 + H1 <= Y2 || Y2 + H2 <= Y1);
}
~~~

括号里的四项按顺序表示：1 完全在 2 左侧、2 完全在 1 左侧、1 完全在 2 上方、2 完全在 1 上方。任一成立就分离；最外面的 ! 把“没有任何方向能分开”变成“发生重叠”。<= 必须允许等号：第一件 x=2、宽 3，第二件 x=5，前者最后占第 4 列，不能把第 5 列也判为占用。

### ⑨ FitsGrid：一次判定既要看背包边界，又要看已有物品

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

### ⑩ 自动旋转和手动 R：为什么翻转宽高还得改 Grip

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

### ⑪ 掉落概率：先抽稀有度，再抽该稀有度中的一种物品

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

### ⑫ 存档提交：哪一行才算把结果交给玩家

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

## 1. 先认清谁管什么

| 问题 | 代码入口（可点击） | 这个对象真正负责的事 |
|---|---|---|
| 这是什么物品？这是哪一摞？ | [ItemTypes.h](Source/wangyi/Public/Inventory/ItemTypes.h) | 定义与实例分开。ItemID 找物品定义；UID 找某个容器里的具体实例。两摞同种残片有相同 ItemID、不同 UID。 |
| 某格能放吗？ | [InventoryComponent.cpp](Source/wangyi/Private/Inventory/InventoryComponent.cpp)、[GridTransfer.cpp](Source/wangyi/Private/Inventory/GridTransfer.cpp) | 组件管理网格、装备槽、堆叠和移动；不决定玩家是否有资格打开某个箱子。 |
| 换地图后谁记得任务和仓库？ | [RuinsQuests.h](Source/wangyi/Public/Quests/RuinsQuests.h)、[QuestStorage.cpp](Source/wangyi/Private/Quests/QuestStorage.cpp) | 游戏实例子系统 URuinsQuests 管跨地图状态；存档 URuinsQuestSave 管下次启动仍要保留的数据。 |
| 谁决定配方、价格和成交？ | [CampCommerce.h](Source/wangyi/Public/Quests/CampCommerce.h)、[CampCommerce.cpp](Source/wangyi/Private/Quests/CampCommerce.cpp) | 设置类提供目录，子系统先模拟后确认；界面不直接改钱包。 |
| 鼠标拖的是图还是物品？ | [RuinsStorageView.cpp](Source/wangyi/Private/UI/RuinsStorageView.cpp) | 拖动期间更新图形、方向、抓取点和有效性，松手才请求移动真实物品。 |
| 箱子第二次打开为什么没重刷？ | [ExtractionActors.cpp](Source/wangyi/Private/Gameplay/ExtractionActors.cpp)、[RaidLoot.cpp](Source/wangyi/Private/Gameplay/RaidLoot.cpp) | 箱子负责搜索权限，掉落池决定抽什么，本局记录按点位 ID 保存剩余内容。 |

理解下面所有流程的关键是区分三层状态：**控件当前显示的预览**、**内存中容器的真实内容**、**已经写入磁盘的档案**。把物品拖到高亮格、看到报价、调查地点亮起，都不一定意味着结果已经存档。

## 2. 委托：从点接取到解锁下一条主线

实现见 [RuinsQuests.cpp](Source/wangyi/Private/Quests/RuinsQuests.cpp)，界面见 [QuestBoardScreen.cpp](Source/wangyi/Private/UI/QuestBoardScreen.cpp)。初始化时子系统读入 `/Game/Quests/DA_RuinsQuests`，再读取玩家档案。前者回答“游戏有哪些任务”，后者回答“这个玩家完成过什么”。两个玩家可以用同一份任务列表而拥有不同进度。

1. **判断解锁**：每条任务的 Requires 是前置条件组。Unlocked(Done) 逐组统计有几个 ID 出现在已完成集合。组内 bAny 为真表示至少一个，否则必须全有；组与组之间必须全部通过。没有前置组的任务可作为起点；添加一个组却让 ID 列表为空，会判定不通过。
2. **编辑举例**：要让主线 B 需要“完成主线 A，并且支线 C、D 二选一”，给 B 建两组：第一组只填 A，第二组填 C、D 并开启 bAny。要让 B 完成后开放支线 E，在 **E 的 Requires** 里填 B。代码按子任务的前置条件推导后继，不需要在 B 上再维护一次解锁名单。CheckRelationships 会生成关系报告；Issues 从初始可达集合反复扩展，能指出永远到不了的任务。
3. **接取**：Accept(ID) 检查当前是营地、没有活动任务、定义存在、尚未完成且已解锁。通过后复制 State，把 Active 写成该 ID、Progress 归零，再 Commit。只有一个 Active 字段，因此不能同时接第二单。
4. **进图追踪**：Track 读取同一个子系统生成提示。击败目标时，[SurvivalGameMode.cpp](Source/wangyi/Private/Game/SurvivalGameMode.cpp) 核对击杀归属后调用 Kill(Enemy)。Kill 再检查本局是否进行中、目标类型是不是 Kill、敌人是否 IsA 配置的类、计数是否已满。通过才加一并存档。打错怪不会涨；符合类的子类也可计数。
5. **交付物品**：Deliver 的 Score 不看击杀计数，而是遍历存档 WarehouseItems，把目标 ItemID 的 StackCount 相加。追踪界面同时显示随身数量让玩家计划撤离；带回营地的东西仍须进入仓库才算可交付。
6. **调查后撤离**：NearSite 要求距离小于 350 UE 单位且调查待完成。Survey 只设置本局 bSurveyed；成功撤离的 Finish 才把 Progress 写为 1。所以刚调查便死亡与调查后撤离不是同一结果。
7. **交付和奖励**：Claim 再查营地、活动任务、目标数量及是否已交过。提交类任务从仓库数组末尾往前扣，每摞最多扣剩余所需数量，扣空即删。随后同一份副本增加 Credits、记录 Completed、清空 Active 和 Progress。存档成功才刷新仓库。后续任务再次计算 Unlocked 时自然开放。Abandon 则只在营地清除活动任务与进度，不发奖励。

## 3. 合成台：5 个 RuinsShard 怎么变成一把 SurveyBlade

默认配方见 [DefaultGame.ini](Config/DefaultGame.ini)。一级合成台做一份需要 5 个残片、产量 1。这里最容易写错的是先从真实仓库扣材料，再发现产物无处可放。项目将操作分成两个函数：

**选中配方 → QuoteCamp(Order) → 展示 FCampQuote → 点击确认 → ConfirmCamp 再报价 → Commit。**

- Order 带操作类型、目录 Index、Quantity；出售还带 UID。QuoteCamp 先验证在营地、有仓库和档案、数量为 1～99，再把真实余额和网格列表复制到 Q。后面即使中途失败，也只改了这份报价。
- 假设仓库有 UID 12 的 2 个残片、UID 19 的 6 个。按 ItemID 筛选，先按数量从小到大排列，同数量先按行再按列。第一次取 min(5,2)=2，第二次取 min(3,6)=3。Q.Consumed 记下 12→2、19→3；模拟库存中前一摞被清空，后一摞剩 3。只有 4 个时直接返回缺 1 个，不会真扣。
- 清理空摞后再放产物。因此，刚腾出的格子可以利用。优先补进已有同类未满堆叠，剩余数量才交给临时 UInventoryComponent。临时组件使用真实仓库的长宽和物品表，并保留 UID 分配起点。AddItemAuto 按堆叠上限和可用位置放置；任何一份放不下，整单失败。
- **反例**：消耗材料后只剩三个互不相邻的单格。即便总面积为 3，短剑仍需要连续的 1×3 或 3×1；不会拆成三块塞进去。此时报价含 Issue，真实材料还在。
- ConfirmCamp 不信任旧预览。它用相同 Order 重算 Actual，比较余额、完整物品列表、Consumed 和 Added。比如另一操作移动了材料，导致拟成交后的格子不同，旧报价就不能用。全部一致才把结果写入档案副本，Commit 成功再同步真实仓库。

## 4. 商店：买按商品，卖按具体堆叠

买卖复用上一节的报价和确认流程，但两者的输入和校验不同：

| 操作 | 举例（一级商店） | 实际检查顺序 |
|---|---|---|
| 买短剑 | 余额 65，Buy=50，买 1 把，预览剩 15 | 从 Prices[Index] 确定商品，验证价格、物品定义，计算总价；余额不足先返回。余额足只是在 Q 上减钱，再模拟仓库放置。没空间不会扣真实余额。 |
| 卖部分残片 | 选 UID 19 的 6 个，卖 2 个，Sell=4，收入 8 | 必须同时匹配 UID **和**商品 ItemID，且选中的那摞至少有 2 个。成功只把这一摞改成 4 个，其他残片不动。卖完才清除空摞。 |
| 选中的摞数量不足 | UID 19 只有 1 个，旁边另一摞有 20 个，仍请求卖 2 个 | 直接拒绝，不去另一摞补足；这点与合成材料可跨多摞扣除不同。 |

买卖金额先用 int64 计算；出售后的余额超出 int32 上限会失败。确认前的余额和数量都是预览，真正结算仍走 ConfirmCamp。委托币对应 State->Credits；不要把局内 AddGold 当成这个钱包的交易入口。

## 5. 设施升级：材料、等级与效果分别在哪里

在 **项目设置 → Game → 营地合成与商店** 调整 Recipes、Prices、ShopCosts、CraftCosts、StorageCosts。每个设施有独立的 Level2、Level3 材料表，键是物品 ID，值是数量。Level2 表示“从 1 升到 2 所需”，不是“设施已到 2 级时扣”。

UpgradeRequirements 用于显示需求和持有数；真正点击后走 UpgradeFacility。先查营地、最高等级 3 和委托币（100 × 当前等级），再查材料配置非空、物品有效、数量为正。从仓库副本逐摞扣材料；有任一项不足就返回。全部足够才扣币、升对应设施并 Commit。材料来自仓库，背包里即使有同名物品也不抵扣。

| 设施 | 代码中的实际效果 | 示例 |
|---|---|---|
| 合成台 | IngredientCount = max(1, 基础数量 − (等级−1))，先单份减免再乘制作份数 | 3 级做两把短剑：(5−2)×2=6 个残片。 |
| 商店 | UnitSalePrice 按等级每级提高基础回收价 10%，单件向上取整，再乘数量 | 残片基础价 4，2 级单件为 5，卖 2 个得 10；不改变购买价。 |
| 仓库 | 升一级给 WarehouseRows 加 8 | 增加真实可放置行数；可视窗口无需增加高度，通过滚动访问后面的行。 |

升级材料可在编辑器改；上限、币价公式、每级行数和折扣公式是 CampCommerce.cpp 中的 C++ 规则，修改材料表不会改变这些公式。

## 6. 背包：鼠标拖、自动转向、按 R、松手分别做什么

以保险箱中的 1×3 短剑为例。格子坐标从 0 开始，(X,Y) 是占用矩形左上角，不一定是鼠标指着的格。

1. **按下左键**：Pick 记住 Source、Item、原朝向和 Grip（鼠标抓在物品内部第几格）。此时短剑仍在保险箱。移动时 Hit 把鼠标位置映射到目标容器、格子或装备槽。
2. **预览**：左上角 = 命中格 − Grip。Fits 让目标组件 CanTransfer 检查能不能放。装备槽走 DoesFitSlot 和空闲检查；普通网格检查叠放或矩形。容器内原地整理会忽略自己的 UID，跨容器不会忽略目标里恰好同号的另一件物品。
3. **自动旋转**：Preview(true) 先试当前方向。失败且没有手动锁定时 Turn 交换长宽、换算抓取点，再试另一方向。如果旋转后原抓取点仍不行，代码会尝试图形内部其他抓取偏移，让物品仍覆盖鼠标所在格。旋转也找不到位置就恢复方向，预览无效。
4. **按 R**：第一次按下立即 Turn，设置 Manual=true，走 Preview(false)。所以即使新朝向放不下，仍显示玩家指定的朝向，不会在同一格自动转回去。移动到新的命中目标后 Move 会清除 Manual，再开启自动尝试；长按 R 的重复键事件不会连续旋转。
5. **松手**：普通放置只有 Valid 才调用 TransferItem。它检查容器访问权限，记录移动前内容，再由目标组件 Transfer 重新检查可放性。成功后才从来源移除、在目标合并或放入，广播变更；跨容器新放置会分配目标 UID。Esc 取消拖动只清理预览，无须“把剑还回去”。

### FitsGrid / RectOverlap 手算一次

假设背包宽 5、高 4，尝试从 (2,2) 放剑。竖放占 x=[2,3)、y=[2,5)，下边界 5 超过背包高度 4，失败。横放占 x=[2,5)、y=[2,3)，刚好抵住右边，边界合法。接着还必须与每件现有物品比较：

~~~cpp
// 半开区间：右边界和下边界不属于这件物品。
重叠 = x1 < x2+w2 && x1+w1 > x2
    && y1 < y2+h2 && y1+h1 > y2;
~~~

若已有 1×1 道具在 (4,2)，两个方向都交叠，横放也失败。若道具在 (4,3)，它的上边恰等于剑的下边，只有边缘相接，允许放置。同理，1×3 的空条不能放 2×2，旋转正方形不改变宽高。叠放另走 CanStack，而且目标落点要对准已有堆叠的起始格。

**一键入库与滚动**：DepositAll 只枚举营地背包的网格物品，逐件 AutoTransfer，先尝试合摞，再尝试当前和另一朝向的空位。能放的先放，放不下的留在背包；不是合成那样整单失败。仓库滚轮调的是首个可见行 Scroll，上限为 GridHeight−VisibleRows（最低 0），不会移动物品本身。拖动中滚动还会重新计算鼠标命中位置。

## 7. 搜刮：按 Tab 看附近，主动搜索才看箱子

站在宝箱旁按 Tab 与搜索宝箱虽然都打开背包，但数据源不同。默认附近列表由地面掉落组成。AExtractionChest::Open 通过检查后先关闭旧界面、写 SearchedChest=this，再打开背包。因此右侧绑定的是这个箱子的容器，而非把附近所有箱子都视作可访问仓库。

- **权限**：Open 检查权威端、对局正在进行、玩家身份、存活状态和 CanSearch。CanSearch 拒绝锁住的箱子及距离超过 200 的玩家，并用可见性射线检查遮挡。实际转移时 TransferItem 还会询问角色 CanUseLoot；窗口仍显示不等于仍有权限拿。
- **首次搜索**：按 LootPool 找设置，按 PointID 取本局随机流。网格宽限制为 1～8、高为 1～9；有指定 RelicID 时先尝试放一份，再 Roll 随机内容。随机池抽空不等于移除先前放入的指定物品。
- **抽几份、每份抽什么**：先判断 EmptyChance，再试第一份；后续每一份先过 ContinueChances 对应的续刷判定，失败即停。例如续刷 60%、30%，在进入第一份后，能走到第三份抽取的概率是 0.6×0.3=18%，不是 30%。每份先按 TierWeights 抽稀有度，再在该档有效候选内按 Weight 抽物品，用 MinCount～MaxCount 取数量。实际入箱仍受格子和堆叠上限约束。
- **再次打开**：bOpened 已为真就只显示剩余内容，不重新抽奖，也不重复发开箱奖励。SyncLoot 把剩余格子写回本局点位记录。固定位置不等于固定内容；不同点位应有不同 PointID，容器种类可指向不同物品池。
- **地面掉落**：ARaidGroundLoot 先做 AppearanceChance 判定，再用单份模式抽池。ReceiveLoot 返回实际接收数量；手动从地面拖向同类堆叠时 MoveLootStack 还可只转入能容纳的部分。普通格子拖放不能把地面对象当成任意目标仓库；丢到脚下走角色的 DropAtFeet。

## 8. 什么时候真正存档？死亡、撤离和写盘失败

| 时机 | 调用与结果 |
|---|---|
| 开始一局 | BeginRun 保存营地出战包快照，先在档案副本清空 PackItems 并提交，再将原装备交给局内背包。这样中途退出不会同时保留营地和局内两套装备。 |
| 营地整理、局内移动保险物品 | TransferItem 先拍下两个容器的 Contents；移动成功后，营地操作或涉及 Safe 时调用 SaveStorage。写盘失败则 LoadContents 恢复来源和目标。局内普通背包与箱子之间移动不因此写入营地仓库。 |
| 成功撤离 | Finish(true, Inv) 将随身物品写入 PackItems，写入 SafeItems，并在已调查时记录进度。提交成功后结束本局。此处并未自动将背包物品全放进 WarehouseItems。 |
| 失败结束 | Finish(false, …) 跳过成功分支，不把当前随身战利品带回。保险物品此前通过保险相关操作保存；已提交的击杀进度与仅标记、未成功撤离的调查进度有不同结果。 |
| 存档无法读取或写入 | Initialize 发现已有档案但读不出时会禁止覆盖；Commit 先检查可写性，再 SaveGameToSlot，成功才替换 State。报价完成、按钮点击、存档成功是三个不同的节点。 |

## 9. 要改玩法或查错，第一处看哪里

- **换界面布局**：营地站点类型见 [CampStation.h](Source/wangyi/Public/Quests/CampStation.h)，营地操作入口见 [QuestHub.cpp](Source/wangyi/Private/Quests/QuestHub.cpp)。商店和合成台的 [CampCommerceScreen.h](Source/wangyi/Public/UI/CampCommerceScreen.h) 通过 BindWidget 找 CatalogList、WarehouseGrid、WalletText 等控件。可在对应 WBP 调位置和样式；改必需控件名或类型要同步 C++。改回收价应调整 Prices，不应改钱包文本。
- **出现“有材料却无法交付”**：先分辨材料在随身包、保险箱还是仓库，再检查 ItemID，而不是仅比显示名。若涉及主线解锁，看前置任务是否已 Claim，仅目标达成还没有写 Completed。
- **预览能看到剑，松手却没进去**：依次查 Valid → TransferItem 的容器权限 → CanTransfer 的最新占用 → 是否涉及 SaveStorage 失败回滚。不要只在绘制函数里找问题。
- **仓库格子足够，合成仍失败**：核对扣料后的连续形状、物品真实尺寸和一次制作份数。空格总数不代表存在合法矩形；预览库存也不等于当前画面上未扣料的库存。
- **验证改动**：可从 [委托测试](Source/wangyi/Private/Tests/QuestBoardTests.cpp)、[营地交易测试](Source/wangyi/Private/Tests/CampCommerceTests.cpp)、[格子测试](Source/wangyi/Private/Tests/GridStorageTests.cpp)、[搜刮测试](Source/wangyi/Private/Tests/RaidLootTests.cpp)、[仓库界面测试](Source/wangyi/Private/Tests/StorageDesignTests.cpp) 对照现有断言。手动联调建议用同一份测试存档走一次“搜箱拿残片 → 撤离 → 入库 → 合成 → 卖出 → 重进营地”，逐步核对来源余量、目标余量、余额和重进后的结果。


