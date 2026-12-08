# 营地 RPC 与交互系统重构说明

本文记录 2026-12-08 对营地联机通信与场景交互的改造：已建立游戏连接后的营地业务全部改走 UE RPC，场景交互统一由 `IInteractable` + `UInteractionComponent` 分发。HTTP 只保留建立游戏连接之前的账号注册。

## 1. 结论与范围

| 项目 | 改造前 | 改造后 |
|---|---|---|
| 打开仓库/商店/合成台/委托板 | 客户端 Server RPC → 服务端授权 → Client RPC → HTTP `view` → 应用 JSON → 打开界面（2 次往返） | 客户端 Server RPC → 服务端复验并执行接口 → Client RPC 带回初始快照 → 应用 → 打开界面（1 次往返） |
| 仓库移动、全部入库、交易、升级 | HTTP `camp|...` 文本命令 | `UCampNetworkComponent::ServerCampCommand(FCampCommandRequest)` |
| 委托接取/放弃/交付 | HTTP 文本命令 | 同上，`AcceptQuest/AbandonQuest/DeliverQuest` |
| 对局结算领取 | HTTP `claim|...` 轮询 | `ClaimRaidResult` 命令 + `ClientCampCommandResult` |
| 设施交互分发 | `Cast<ACampStation>` + 枚举 + `switch` | `IInteractable::Execute_Interact`，玩家角色不再认识具体设施 |
| 宝箱/地面物品/门/祭坛 | 角色内 `Cast` + `else if` 链 | 同上，各 Actor 实现 `IInteractable` |
| 账号注册 | HTTP `register` | 保持 HTTP `register`（连接前没有 Pawn，无法发 RPC） |

不在本次范围：遗迹子服启动、Ready 文件、配装 JSON 交接、匹配排队算法、底层存档/交易/背包算法。它们全部保留原实现。

## 2. 新旧调用链对比

### 2.1 打开仓库并整理物品

改造前：

```text
客户端 Interact
  → ServerInteractWithCamp（服务器重新用相机视角射线找设施）
  → ClientOpenCampStation
  → 客户端 RequestRemoteCamp("view")
  → HTTP POST camp|凭据|view
  → 大厅 RunCampCommand(view) → JSON
  → 客户端应用 JSON → 打开 UI
  → 每次拖拽再发一次 HTTP move
```

改造后：

```text
客户端 Interact
  → UInteractionComponent::TryInteract（相机射线得到候选设施）
  → ServerInteract(候选 Actor, RequestId)
  → 服务器复验距离/视线/资格
  → IInteractable::Execute_Interact(设施, 角色)
  → ACampStation::Interact_Implementation
  → AQuestHubMode::OpenCampFacility（校验设施授权并读取快照）
  → ClientCampCommandResult(OpenStation + 快照)
  → URuinsQuests::HandleCampNetworkResponse 应用快照
  → ACampResident::OpenLocalStation → HUD 打开界面
  → 拖拽：URuinsQuests::TransferItem → ServerCampCommand(MoveItem)
  → RunCampCommand(move) → ClientCampCommandResult(增量快照) → UI 自动刷新
```

### 2.2 出发入口（匹配）

```text
客户端 E → ServerInteract(出发门)
→ ACampStation::Interact_Implementation → OpenCampFacility（只记录设施授权，不读仓库）
→ ClientCampCommandResult(OpenStation, Station=Departure, 无快照)
→ 客户端 OpenLocalStation(Departure) → ToggleRaidMatch → ServerChangeCampMatch
→ 服务器 RequestCampMatch 复验 Station==Departure 且 IsNearStation()
```

匹配算法、排队、开房、票据和子服启动没有改动。

### 2.3 对局结算领取

```text
客户端 Tick 到点 → PollRaidClaim
→ ServerCampCommand(ClaimRaidResult, Claim="RaidId|Seat|Ticket")
→ AQuestHubMode::HandleRaidClaim
   · 从连接解析账号，校验结算凭据
   · RecoverPack 处理配装锁
   · 读取 URaidExtractionReceipt，ApplyResult 幂等入账
→ ClientCampCommandResult(bSettled + 物品列表)
→ 客户端 ImportRaidClaim（远端模式只清待领取记录）→ 请求一次 view 刷新仓库
```

客户端不会把结算物品再加一遍；服务器仍然是唯一入账方。重复领取依赖 `URaidAccountSave::ApplyResult` 的 `AppliedResults` 幂等键。

## 3. 新增类与职责

| 类 / 文件 | 职责 |
|---|---|
| `IInteractable`（`Public/Gameplay/Interactable.h`） | 场景主动交互契约：`CanInteract` / `GetInteractionText` / `Interact` / `GetInteractionRadius` / `GetInteractionLocation`。不承担网络传输。 |
| `UInteractionComponent`（`Public/Gameplay/InteractionComponent.h`） | 客户端目标检测、提示、输入提交；服务器复验目标、距离、视线和资格后调用 `Execute_Interact`。RPC 挂在玩家拥有的 Character 上。 |
| `FCampCommandRequest` / `FCampCommandResponse` / `FCampNetworkSnapshot`（`Public/Quests/CampNetworkTypes.h`） | 营地 RPC 的请求、响应和网络快照结构。`TSet` 转为 `TArray`，快照支持分页。 |
| `UCampNetworkComponent`（`Public/Quests/CampNetworkComponent.h`） | 请求号分配、超时、分页组装、`ServerCampCommand` / `ClientCampCommandResult`、`ServerCloseCampStation`。 |
| `AQuestHubMode::HandleCampCommand` / `OpenCampFacility` / `HandleRaidClaim` | 服务器权威网关：身份、去重、距离、设施类型、版本、参数、配装锁、业务结果与快照。 |
| `ACampStation` | 实现 `IInteractable`，把交互转交 `AQuestHubMode`，不直接操作存档/背包。 |
| `AExtractionChest` / `ARaidGroundLoot` / `ARuinsMapDoor` / `ARuinsCoreAltar` / `AExtractionGold` | 实现 `IInteractable`，内部继续调用原有业务函数（`Open`、`PickupGround`、`ToggleOpenForPlayer`、`Offer`、`Collect`）。 |
| `URuinsQuests` | 保留 `RequestRemoteCamp` / `OnRemoteCampChanged` 上层入口；内部改为 RPC，负责快照应用、请求生命周期、UI 刷新通知。 |

## 4. 关键函数与设计原因

### 4.1 `UInteractionComponent::TryInteract`

- 仅在本机控制的角色上执行；先刷新目标，再提交候选 Actor 和请求号。
- 单机/监听服主机 `HasAuthority()` 为真，直接走 `HandleAuthorityInteract`，不产生网络往返。
- 客户端只发送候选目标，不发送距离、坐标、设施类型或权限结论；服务器不会信任这些信息。

### 4.2 `UInteractionComponent::ValidateAuthorityTarget`

服务器按以下顺序复验：

1. 目标有效且实现 `IInteractable`；
2. 目标自己的 `CanInteract`（上锁、是否已开启、玩家是否存活等）；
3. 服务器角色到目标交互位置的距离 ≤ 目标交互半径 + `ServerRangePadding`；
4. 从角色眼睛做一次可见性检查（客户端相机视角不能作为服务器依据）；容器外观、门扇碰撞体等属于目标自身的代理模型不算遮挡；
5. 两次交互之间的最小间隔，避免同一帧刷请求。

客户端与服务端使用同一套距离公式；这样瞄准射线可以比目标交互半径更长，但不会提示出服务器会拒绝的目标。

### 4.3 `AQuestHubMode::HandleCampCommand`

服务器处理顺序（与迁移前 HTTP 授权一致）：

1. `HostsNetworkCamp()`、Controller、`ConnectedCampPlayers` 三重检查；账号身份只来自连接记录，客户端不能指定；
2. `RememberCampRequest` 拒绝重复请求号（保留最近 64 个），防止重复扣材料/发奖；
3. `CloseStation` / `ClaimRaidResult` 单独处理；
4. 读账号并 `RecoverAccount`（处理崩溃/断线遗留的配装锁）；
5. 非 `View` 操作必须仍在设施附近（`FConnectedCampPlayer::IsNearStation`，设施包围盒 240 cm）；
6. `IsCampOperationAllowed` 按设施类型限定操作：仓库→移动/入库；仓库/合成台/商店→对应升级；合成台→合成；商店→买/卖；委托板→接取/放弃/交付；
7. `CampCommandToLegacyArgs` 转成 `RunCampCommand` 需要的参数（迁移期适配器，底层算法不改）；
8. 返回 `bSuccess`（业务是否成功）、`Error`（业务提示）和快照。业务失败也返回最新快照，便于 UI 立即刷新到正确版本。

### 4.4 `CampCommandToLegacyArgs` / `CampCommandFromLegacy`

- 客户端 UI 仍调用 `RequestRemoteCamp("move|rev|...")` 等旧字符串；`CampCommandFromLegacy` 把它解析成强类型请求，避免 UI 大改。
- 服务端 `CampCommandToLegacyArgs` 把强类型请求还原成 `RunCampCommand` 的参数，继续复用现有存档、交易、任务、背包算法。
- 两侧都做参数范围检查；服务端仍依赖 `RunCampCommand` 内的 UID/格子/槽位/版本校验，形成双层防护。
- 第二阶段可以逐步把 UI 调用改为强类型 API，然后删除字符串适配层。

### 4.5 `URuinsQuests::RequestRemoteCamp`

- 保留原签名和调用方；远端模式下解析命令、分配请求号、登记完成回调、提交 RPC。
- 同一时间只允许一个营地业务命令（与迁移前一致），避免同一批 UI 操作并发提交。
- 失败/超时/断线都会清空等待状态并广播 `OnRemoteCampChanged`，UI 不会永久停在“正在等待”。
- `ApplyCampSnapshot` 先校验增量基线：基线不一致时丢弃增量并自动请求完整 `view`；完整快照直接覆盖本地缓存。

### 4.6 `ACampStation::Interact_Implementation`

- 单机/监听服主机：权威数据就在本进程，直接调用 `ACampResident::OpenLocalStation` 打开本地界面。
- 专用服务器：调用 `AQuestHubMode::OpenCampFacility`，由业务管理者校验并读取快照，再把结果作为本次交互的响应发回。
- 设施本身不碰存档和背包算法，避免把业务逻辑复制到场景 Actor。

## 5. 营地 RPC 协议

### 5.1 请求 `FCampCommandRequest`

| 字段 | 含义 |
|---|---|
| `RequestId` | 客户端递增序号；用于回包关联、超时和服务器去重 |
| `Operation` | `View/OpenStation/CloseStation/MoveItem/DepositAll/UpgradeFacility/CampOrder/AcceptQuest/AbandonQuest/DeliverQuest/ClaimRaidResult` |
| `ExpectedRevision` | 客户端缓存版本；`RunCampCommand` 用它决定完整/增量并拒绝过期操作 |
| `Station` | 客户端声明的设施类型，仅用于诊断；服务器以 `ConnectedCampPlayers` 为准 |
| `FromContainer/ToContainer/ItemUID/Cell/SlotIndex/bRotated` | 移动物品参数；容器序号 0=仓库、1=营地背包、2=保险箱 |
| `OrderAction/CatalogIndex/Quantity` | 合成/买卖参数 |
| `Facility` | 升级目标 0=商店、1=合成台、2=仓库 |
| `TargetId` | 委托标识 |
| `Claim` | `RaidId|Seat|Ticket` 结算凭据 |

### 5.2 响应 `FCampCommandResponse`

| 字段 | 含义 |
|---|---|
| `RequestId/Operation` | 与请求对应 |
| `bSuccess/Error` | 业务是否成功、给玩家看的提示 |
| `bHasSnapshot` | 是否携带快照；`Revision == 0` 也是合法版本，不能靠版本号判断有无数据 |
| `Station` | 打开设施时的类型 |
| `Snapshot` | `FCampNetworkSnapshot` |
| `ChunkIndex/ChunkCount` | 大快照分页 |
| `bSettled/Claim/ClaimItems/ClaimCounts` | 结算领取结果 |

### 5.3 快照与分页

`FCampNetworkSnapshot` 保留现有完整/增量机制：`Revision`、`DeltaBaseRevision`、三个容器的物品与删除 UID、任务和设施等级、`Issue`。`FRaidCampSnapshot::CompletedQuests` 的 `TSet<FName>` 在网络结构中转为 `TArray<FName>`。

单条可靠 RPC 的限制处理：

- 每个分页最多携带 `UCampNetworkComponent::MaxElementsPerChunk = 96` 个元素（物品 + 删除项）；
- 服务端 `SendServerResponse` 按仓库→删除项→营地背包→删除项→保险箱→删除项的顺序切片；
- 客户端 `ClientCampCommandResult` 按 `ChunkIndex` 组装，收齐后一次性应用；
- 分页不完整时不会应用，超时由客户端统一失败处理；
- 没有快照的响应（结算、关闭设施）不分页。

这避免了仓库被扩大到数百件时单条 Reliable RPC 无界增长，也保留了“只有所属客户端能看到自己仓库”的定向发送。没有任何 `NetMulticast` 广播私人数据。

### 5.4 客户端请求生命周期

```text
RequestRemoteCamp
  → 解析命令
  → 分配 RequestId
  → 登记 Complete 回调
  → SubmitCommand（登记超时）
  → ServerCampCommand

响应路径：
ClientCampCommandResult
  → 分页组装
  → OnResponse.Broadcast
  → ACampResident::HandleCampResponse
  → URuinsQuests::HandleCampNetworkResponse（应用快照）
  → 完成回调（打开界面等）
  → OnRemoteCampChanged（刷新已打开的 UI）

异常路径：
超时 → 合成失败响应 → 同上清理 + 提示
Pawn 销毁/切换地图 → UnbindCampNetwork 清空等待（不回调已销毁的 UI）
账号/档案切换 → ResetCampNetworkState，版本基线归零
```

## 6. 交互系统接入范围

| Actor | 交互内容 | 调用原有函数 |
|---|---|---|
| `ACampStation` | 委托板/合成台/商店/仓库/出发门 | `AQuestHubMode::OpenCampFacility` |
| `AExtractionChest` | 搜索、逐摞拾取 | `Open`、`AutoTransfer`、`SyncLoot` |
| `ARaidGroundLoot` | 拾取地面物品 | `PickupGround` |
| `ARuinsMapDoor` | 开门/关门/解锁 | `ToggleOpenForPlayer`（原 `Interact` 更名，避免与接口同名冲突） |
| `ARuinsCoreAltar` | 献上首领核心 | `Offer` |
| `AExtractionGold` | 拾取金币 | `Collect` |

- 营地与遗迹统一使用相机视线射线：营地 240 cm（第一人称相机在胶囊上），遗迹 800 cm（第三人称相机在角色后方，需覆盖相机臂长 + 目标半径）。
- 带碰撞的交互对象直接由物理射线命中；宝箱、地面物品、金币、祭坛等没有碰撞的对象，用同一条射线与它们注册的交互位置做包围球求交（容差 60 cm），不做全场景扫描。
- 碰撞沿用美术模型原本的大小和位置：宝箱外观映射到容器 Actor，模型没有可见性碰撞时在原模型上启用查询碰撞；地面掉落和祭坛的现有模型开启只阻挡 Visibility 的查询碰撞；营地设施模型缺少碰撞时同样在原模型上启用。没有新增固定大小的碰撞盒。
- 没有模型的金币仍由同一条相机射线与交互位置求交命中（60 cm 容差），不生成额外碰撞体。
- 距离由目标自己的 `GetInteractionRadius` + `ServerRangePadding` 限制；服务器再从角色眼睛复验遮挡。
- 自动触发的撤离区、毒雾区没有接入主动交互接口，保持原逻辑。
- 联机宝箱新增 `ClientOpenRaidContainer`：只把箱内快照发给搜索者用于显示，拾取仍由服务器逐摞执行；拖拽仍然只允许整理随身背包。

## 7. HTTP 保留范围与旧参数迁移

保留：

- `POST /raid/match` + `register`：建立游戏连接前创建账号，返回 `registered|<credential>`。
- `CampAuthService.py`、`Tools` 和其他只调用 `register` 的脚本无需改动。
- `-RaidMatchPort` 仍控制注册端点端口；`-RaidLobbyUrl` 仍是 UE 连接地址。

已移除：

- 营地业务 `camp|...`：现在返回 `rpc-required`，旧客户端会得到明确失败，不会静默退化。
- 结算 `claim|...`：同上。

`-ServerCamp` / `-RaidMatchUrl` 的迁移：

- 这两个参数原来是单进程客户端直接访问 HTTP 营地服务的开关。改为 RPC 后，没有真实客户端连接就没有 RPC 通道，因此 `UsesRemoteCamp()` 只对 `NM_Client` 返回 true。
- 单进程仍带这两个参数时，会打印明确警告，说明营地业务需要真实客户端连接专用服务器；不会伪装成联机，也不会静默改用本地权威。
- 本机验证请使用“专用服务器 + 若干真实客户端”的方式（见 `Docs/遗迹匹配本机验证.md`）。

## 8. 编译与测试报告

环境：Windows，UE 5.7.4（`E:\UE\UE_5.7`），VS2022 14.44。

| 项目 | 命令 | 结果 |
|---|---|---|
| Editor 目标 | `Build.bat wangyiEditor Win64 Development -Project=...` | 通过 |
| Game 目标 | `Build.bat wangyi Win64 Development -Project=...` | 通过 |
| Dedicated Server 目标 | `Build.bat wangyiServer Win64 Development -Project=...` | 未通过：当前安装版引擎返回 `Server targets are not currently supported from this engine distribution.`（环境限制，非代码错误） |
| 网络协议/快照 | `Automation RunTests Wangyi.Network` | 3/3 通过：`CampCommandAdapter`、`CampSnapshotRoundTrip`、`CampSnapshotApply` |
| 单机设施交互 | `Wangyi.Camp.InteractionInterface` | 通过：`UInteractionComponent` 视线命中委托板 → `Interact` → 打开面板 → 关闭清理；另含无碰撞设施的视线求交回退 |
| 营地交易/委托/仓库 UI | `Wangyi.Inventory.CampCommerce`、`Wangyi.Quests.DesignerBoard`、`Wangyi.Inventory.WarehouseScroll` | 全部通过 |
| 门/背包/掉落 | `Wangyi.Inventory.GridAndDrag`、`Wangyi.Inventory.RaidLoot` | 通过 |
| 账号与结算 | `Wangyi.Extraction.AccountSettlement`、`Wangyi.Extraction.PackRecovery`、`Wangyi.Inventory.CampSnapshotDelta` | 全部通过 |
| 专服注册冒烟 | 专服启动后 POST `register` | 通过（返回 `registered|<32 位 GUID>`）；旧 `camp|...` 返回 `rpc-required` |

`Wangyi.MapIntegration.DoorsAndControls` 本轮在 PIE 加载遗迹地图时约 55 秒超时，没有断言错误；当前工作区的地图有未提交修改，需要在《遗迹出生区域预加载》的地图稳定后复测。

未在本环境验证（需要人工双/三客户端）：

- 三个真实客户端连接专服后打开仓库、拖拽、旋转、堆叠、全部入库、买卖、合成、升级、任务接取/交付的完整联机流程。
- 走远后继续提交资产修改被拒绝的网络实测（代码有服务器距离复验，但未做黑盒验证）。
- 断线重连、重复结算领取的实机链路。
- 大型仓库（数百件物品）分页在多客户端下的实际带宽/时序表现。
- `Wangyi.Inventory.DesignerLayout` 在 `-nullrhi` 下失败：Slate 控件几何为 0×0，测试在“拖拽捕获”阶段就失败，与本次改动无关；需要带渲染的编辑器窗口复测。

## 9. 遗留问题与风险

1. **监听服营地**：营地联机仍要求专用服务器（`HostsNetworkCamp()` 只认 `NM_DedicatedServer`）。监听服主机可本地打开设施，远端客户端会收到“营地服务器未启用联机设施”。这与迁移前 HTTP 端点只在专服启动的行为一致，但体验上需要文档说明。
2. **设施 UI 路由**：`ACampHouseHUD::OpenStation` 仍有一个按设施类型的 `switch`。它属于表现层路由，不参与业务授权；要彻底消除枚举，可把设施拆成子类或引入表现策略，但会涉及已摆放关卡 Actor 的类替换，本次未做。
3. **结算与打开设施共用序号空间**：`UInteractionComponent::RequestIdAllocator` 绑定到 `UCampNetworkComponent`，设施打开和业务命令共用一个递增序号，避免回包串号；如果以后新增独立组件，必须继续共用或加命名空间。
4. **宝箱界面只读**：联机箱内物品通过 Client RPC 发给搜索者显示，但拖拽仍被“只能整理随身背包”限制；拾取走 E 键逐摞。彻底支持箱子拖拽需要把容器移动也改成服务器事务（本次未扩展）。
5. **钥匙提示**：服务器授予的钥匙保存在服务器角色上，客户端的“需要钥匙”提示可能不会立即变成“解锁并开门”；按键后由服务器正确开门。要修需复制钥匙集合（TSet 不支持直接复制，需转数组）。
6. **客户端不落盘服务端快照**：客户端本地存档仍只保存账号凭据、待领取记录等本机信息；仓库/余额以服务器快照为准。断线后重新打开设施会重新拉取完整快照。
7. **`bSuccess` 与业务失败**：业务失败（如材料不足、版本过期）会返回 `bSuccess=false` 但仍带最新快照；调用方必须按“先应用快照、再看提示”的顺序处理，不能把 `bSuccess` 当作唯一结果。
8. **旧字符串适配层**：`CampCommandFromLegacy` / `CampCommandToLegacyArgs` 是迁移期兼容层，后续可改为强类型 UI 调用并删除。
9. **无碰撞交互对象的视线容差**：没有碰撞的宝箱/地面物品/金币/祭坛依赖射线与交互位置 60 cm 的包围球求交；这比纯物理射线宽，但只对已注册的交互对象生效，不会拾取视野外的物体。
10. **原模型的查询碰撞**：宝箱外观通过 Owner 映射到容器；地面掉落与祭坛的模型开启了只阻挡 Visibility 的查询碰撞。以后替换模型或关闭碰撞会影响视线检测，需要同时检查 `RuinsLootVisual` 标签和 Owner 映射。
11. **Server 目标未编译**：当前安装版引擎不支持 Server 目标；打包专服前需使用支持 Server Target 的源码版引擎（见根目录《服务器权威联机改造指南.md》第 6 节）。

## 10. 源码阅读指南

建议按“类职责 → 函数职责 → 调用链 → 数据流”阅读：

### 10.1 先看协议

1. `Source/wangyi/Public/Quests/CampNetworkTypes.h`：请求/响应/快照字段，以及 `CampCommandFromLegacy`、`CampCommandToLegacyArgs` 的声明。
2. `Source/wangyi/Private/Quests/CampNetworkTypes.cpp`：快照转换、分页字段来源、命令解析与适配的边界检查。
3. `Source/wangyi/Private/Tests/CampNetworkTests.cpp`：三个协议测试，直接演示完整/增量/分页/旧命令的输入输出。

### 10.2 再看传输

1. `Source/wangyi/Public/Quests/CampNetworkComponent.h`：客户端/服务器职责边界、分页常量、公开入口。
2. `Source/wangyi/Private/Quests/CampNetworkComponent.cpp`：
   - `SubmitCommand`：客户端提交与超时登记；
   - `ServerCampCommand_Implementation`：服务器解析所属 Pawn/Controller 后转交大厅；
   - `SendServerResponse` / `SplitResponse`：分页发送；
   - `ClientCampCommandResult_Implementation` / `MergeChunks`：分页组装；
   - `TickComponent`：超时失败响应；
   - `Deliver`：先广播应用快照，再执行完成回调。

### 10.3 再看权威业务

1. `Source/wangyi/Public/Game/QuestHubMode.h`：网关方法签名与 `FConnectedCampPlayer` 的请求去重字段。
2. `Source/wangyi/Private/Tests/Quests/QuestHub.cpp`：
   - `HandleCampCommand`：身份、去重、距离、设施类型、版本、参数、配装锁；
   - `OpenCampFacility`：设施授权 + `view` 快照合并为一次响应；
   - `HandleRaidClaim`：结算凭据、账号归属、幂等入账；
   - `CloseCampFacility`：清理授权；
   - `StartCampEndpoint`：只剩 `register`。
3. `Source/wangyi/Private/Game/RaidAccountSave.cpp` 的 `RunCampCommand`：未改动的底层事务、版本、增量、配装锁逻辑。新代码只是它的适配器。

### 10.4 再看客户端缓存

1. `Source/wangyi/Public/Quests/RuinsQuests.h`：`RequestRemoteCamp`、`HandleCampNetworkResponse`、`ApplyCampSnapshot`、`OnRemoteCampChanged`。
2. `Source/wangyi/Private/Tests/Quests/QuestStorage.cpp`：
   - `UsesRemoteCamp`：真实连接才走 RPC，旧参数明确告警；
   - `BindCampNetwork` / `UnbindCampNetwork`：会话切换与清理；
   - `ApplyCampSnapshot`：完整/增量应用与基线检查；
   - `RequestRemoteCamp`：旧字符串入口 → 强类型请求；
   - `HandleCampNetworkResponse`：应用快照 → 执行完成回调 → 广播 UI 刷新。
3. `Source/wangyi/Private/Tests/Quests/CampCommerce.cpp`、`RuinsQuests.cpp`：交易/任务仍调用 `RequestRemoteCamp`，只是内部换了传输。

### 10.5 再看交互

1. `Source/wangyi/Public/Gameplay/Interactable.h`：接口契约。
2. `Source/wangyi/Public/Gameplay/InteractionComponent.h` 与 `Private/Gameplay/InteractionComponent.cpp`：
   - `Refresh` / `DetectTarget`：客户端视线射线检测、无碰撞对象的交互位置求交与遮挡解析；
   - `TryInteract`：输入入口；
   - `ServerInteract_Implementation` / `HandleAuthorityInteract` / `ValidateAuthorityTarget`：服务器复验与接口分发。
3. `Source/wangyi/Public/Quests/CampStation.h` 与 `Private/Tests/Quests/CampStation.cpp`：设施如何把交互转交大厅。
4. `Source/wangyi/Private/Tests/Quests/CampResident.cpp`：
   - `BeginPlay`：绑定交互组件和营地网络组件；
   - `HandleInteractionRequested` / `HandleCampResponse`：设施打开的请求号关联、先应用快照再打开界面；
   - `PollRaidClaim` / `HandleClaimResponse`：结算轮询与客户端提示；
   - `DrawHUD`：提示与错误显示。
5. `Source/wangyi/Private/Characters/RuinsMapCharacter.cpp`：`MapInteract`、`NotifyRaidInteraction`、`ClientOpenRaidContainer`、`Tick` 中的交互启用条件。
6. `Source/wangyi/Private/Gameplay/ExtractionActors.cpp`、`RaidLoot.cpp`、`RuinsMapDoor.cpp`、`RuinsRitual.cpp`：各 Actor 的 `Interact_Implementation` 都只调用原有业务函数。

### 10.6 数据流一句话

```text
玩家输入
  → InteractionComponent（客户端检测）
  → Server RPC（候选目标）
  → 服务器复验 + Execute_Interact
  → QuestHubMode（账号/设施/版本/参数）
  → RaidAccountSave::RunCampCommand（底层事务）
  → FCampNetworkSnapshot（完整/增量 + 分页）
  → Client RPC
  → RuinsQuests 缓存
  → 打开/刷新 UI
```
