# 负重与 GAS 耐力机制

## 0. 基线说明

当前 `main` 工作区原本没有 `CarriedWeight`、负重 GE、`MoveSpeedMultiplier` / `StaminaDrainMultiplier` 属性，也没有自定义 CMC 或负重组件。本功能按确认的方案从零接入：

- **CMC 使用项目现有的标准 `UCharacterMovementComponent`**，不新增 CMC 子类；`MaxWalkSpeed` 由 GAS 的 `MoveSpeedMultiplier` 和当前行走/冲刺状态计算，CMC 继续负责移动模拟、预测和纠正。
- 服务器权威计算属性与效果；客户端读取复制属性。
- 没有修改背包放置算法、地图流送、战斗、交互、匹配和撤离结算。

## 1. 三种负重状态

| 状态 | 条件 | 效果 |
|---|---|---|
| 正常 | `CarriedWeight <= 30kg` | 无负重惩罚；保留普通冲刺消耗与自然恢复 |
| 负重 | `30kg < CarriedWeight < 60kg` | `GE_Encumbrance`：连续降低移速、连续提高冲刺体力消耗倍率；**不额外周期扣体力** |
| 严重负重 | `CarriedWeight >= 60kg` | `GE_Encumbrance` 达到最大惩罚；额外 `GE_HeavyEncumbranceDrain` 周期扣体力 |

边界规则（与验收一致）：

- `29.9kg`：无任何负重效果。
- `30.0kg`：仍无普通负重效果（严格大于才应用）。
- `30.1kg`：应用普通负重，尚未严重负重。
- `59.9kg`：普通负重，无严重负重效果。
- `60.0kg`：普通负重满惩罚 + 严重负重周期扣除。
- `60.1kg`：与 60kg 相同；**不会重建严重负重效果**。

## 2. 数值公式

```text
Alpha = Clamp((CarriedWeight - WeightThreshold) / (HeavyWeightThreshold - WeightThreshold), 0, 1)
MoveSpeedMultiplier      = 1 - MaxSlowPercent * Alpha          // 默认 1 - 0.4 * Alpha
StaminaDrainMultiplier   = 1 + Alpha
冲刺每秒消耗             = SprintDrainRate * StaminaDrainMultiplier
严重负重每秒额外消耗     = HeavyWeightDrainRate
```

默认值：

| 参数 | 默认值 | 位置 |
|---|---|---|
| `WeightThreshold` | 30 kg | `URuinsEncumbranceComponent` |
| `HeavyWeightThreshold` | 60 kg | 同上 |
| `MaxSlowPercent` | 0.4 | 同上 |
| `SprintDrainRate` | 14 /秒 | 同上（保留原有冲刺消耗） |
| `HeavyWeightDrainRate` | 5 /秒 | 同上 |
| `StaminaPeriod` | 0.1 秒 | 同上，同时写入周期 GE 的 Spec |
| `MinMovingSpeed` | 10 cm/s | 同上 |
| `bHeavyDrainWhileStationary` | true | 同上 |
| `bAllowRegenWhileHeavy` | false | 同上 |
| `bAllowRegenWhileSprinting` | false | 同上 |
| `bAllowSprintDrain` | true | 同上 |

这些字段都是 `EditAnywhere`，可在蓝图/实例上调整。

### 独立玩法规则（明确默认，不埋藏在代码里）

1. **严重负重静止时继续扣除**：`bHeavyDrainWhileStationary=true`；改为 false 后只在移动时扣。
2. **严重负重压制自然恢复**：`bAllowRegenWhileHeavy=false`；严重负重周期扣除期间恢复执行返回 0。
3. **冲刺压制自然恢复**：`bAllowRegenWhileSprinting=false`。
4. **冲刺消耗保留**：`SprintDrainRate=14`，并乘以 `StaminaDrainMultiplier`。

恢复与严重负重扣除同时允许时，两者都通过 GAS 执行，按净值变化；默认不启用这种组合。

## 3. 物品重量

- `FItemDefinition` 新增 `Weight`（单件 kg，默认 1）。
- `UInventoryComponent::GetCarriedWeight()` = 网格物品 + 专用槽位物品的 `Weight × StackCount` 之和。
- 物品表未单独配置时按 1kg/件；可在 DataTable 中按物品调整（弹药等堆叠物建议调低单件重量）。
- 重量变化通过 `OnInventoryChanged` 驱动，不改变背包放置/交换算法。

## 4. 属性

`URuinsAttributes` 新增并复制：

- `CarriedWeight`：当前负重，服务器通过 `SetNumericAttributeBase` 写入，客户端读取。
- `MoveSpeedMultiplier`：基础 1，由普通负重 GE 的 Additive 修正改变。
- `StaminaDrainMultiplier`：基础 1，由普通负重 GE 的 Additive 修正改变。
- `Stamina`：沿用原有 0–100 限制和复制。

`CarriedWeight`、`MoveSpeedMultiplier`、`StaminaDrainMultiplier` 都有 `OnRep` 和 `DOREPLIFETIME_CONDITION_NOTIFY`。

## 5. GameplayEffect

### `GE_Encumbrance`（`URuinsEncumbranceEffect`）

- `Infinite`，非周期。
- 两个 Additive 修正，使用 SetByCaller：
  - `Data.Encumbrance.SpeedDelta = -MaxSlowPercent * Alpha`
  - `Data.Encumbrance.DrainDelta = Alpha`
- 重量变化时移除旧句柄并按新 Alpha 重建；非周期，不存在周期重置问题。
- 重量 `<=30` 时移除，属性回到基础 1。

### `GE_HeavyEncumbranceDrain`（`URuinsHeavyDrainEffect`）

- `Infinite`，`Period=0.1`，首次应用立即结算一次。
- 执行计算 `URuinsHeavyDrainExecution` 每次周期读取最新 `CarriedWeight`：
  - 只有 `IsHeavy()`（`>=60`）才扣；
  - 默认静止也扣；`bHeavyDrainWhileStationary=false` 时只在移动时扣；
  - 扣 `HeavyWeightDrainRate * Period`。
- 只在跨过 60kg 时创建；仍处于严重负重时**不重建**，反复拾取/丢弃不会重置周期。
- 降到 `<60` 立即移除（组件在 `ApplyCarriedWeight` 中处理）。

### `GE_SprintDrain`（`URuinsSprintDrainEffect`）

- `Infinite`，`Period=0.1`。
- 执行计算 `URuinsSprintDrainExecution` 每次周期读取最新 `StaminaDrainMultiplier`、冲刺状态、移动状态和耐力。
- 只有冲刺、移动、耐力 >0 时扣 `SprintDrainRate * StaminaDrainMultiplier * Period`。
- 常驻一个句柄；不因物品变化重建。

### `GE_StaminaRegen`（`URuinsStaminaRegenEffect`）

- `Infinite`，`Period=0.1`。
- 执行计算 `URuinsStaminaRegenExecution`：
  - 耐力 `<100`；
  - 冲刺时按 `bAllowRegenWhileSprinting` 决定；
  - 严重负重时按 `bAllowRegenWhileHeavy` 决定；
  - 恢复 `StaminaRegen * Period`，并受 0–100 属性钳制。
- 常驻一个句柄；恢复量每次周期读取最新 `StaminaRegen`（护甲等既有修正仍然生效）。

## 6. 效果管理

- 四个独立 `FActiveGameplayEffectHandle`：
  - `EncumbranceHandle`（普通负重）
  - `HeavyDrainHandle`（严重负重周期）
  - `SprintDrainHandle`（冲刺周期）
  - `StaminaRegenHandle`（恢复周期）
- 同类效果不叠加：普通负重重建前先移除旧句柄；周期效果只在句柄无效时应用。
- 服务器 `BeginPlay` 绑定背包 `OnInventoryChanged`，立即 `RefreshCarriedWeight` 并应用常驻周期效果。
- 客户端 `BeginPlay` 不应用效果；只读取复制属性。
- 所有耐力扣除/恢复都由 GAS 周期执行完成；`ARuinsMapCharacter::Tick` 不再直接调用 `ApplyModToAttribute` 扣耐力。

## 7. CMC 与网络

- `ARuinsMapCharacter::Tick` 在开头（服务器与客户端）用 GAS 属性设置 `MaxWalkSpeed`：
  ```cpp
  bSprint = IsSprinting() && Stamina > 0 && !bInventoryOpen
  MaxWalkSpeed = (bSprint ? SprintSpeed : WalkSpeed) * MoveSpeedMultiplier
  ```
- 标准 `UCharacterMovementComponent` 读取 `MaxWalkSpeed`，继续负责移动模拟、客户端预测和服务器纠正。
- 冲刺意图：
  - `AMyCharacter::bWantsToSprint` 是 `ReplicatedUsing`；
  - 本地 `SetSprinting` 立即生效，非服务器时发 `ServerSetSprinting`；
  - 服务器与客户端用同一冲刺状态计算速度。
- 所有 GE 只在服务器应用；客户端通过属性复制获得 `Stamina`、`MoveSpeedMultiplier`、`CarriedWeight` 等。
- 没有在 Character Tick 中直接扣耐力；Tick 只设置速度和冲刺意图。

## 8. 修改文件

新增：

- `Source/wangyi/Public/Abilities/RuinsEncumbrance.h`
- `Source/wangyi/Private/Abilities/RuinsEncumbrance.cpp`
- `Source/wangyi/Private/Tests/EncumbranceTests.cpp`
- `Docs/负重与GAS耐力.md`

修改：

- `Source/wangyi/Public/Abilities/RuinsAttributes.h`
- `Source/wangyi/Private/Abilities/RuinsAttributes.cpp`
- `Source/wangyi/Public/Inventory/ItemTypes.h`
- `Source/wangyi/Public/Inventory/InventoryComponent.h`
- `Source/wangyi/Private/Inventory/InventoryComponent.cpp`
- `Source/wangyi/Public/Characters/RuinsMapCharacter.h`
- `Source/wangyi/Private/Characters/RuinsMapCharacter.cpp`

## 9. 编译与测试

| 项目 | 结果 |
|---|---|
| `wangyiEditor Win64 Development` | 通过 |
| `wangyi Win64 Development` | 通过 |
| `Wangyi.Abilities.EncumbranceBoundary` | 通过：29.9/30/30.1/59.9/60/60.1 边界、GE 应用/移除、60→60.1 不重建、耐力扣到 0、冲刺周期消耗、正常恢复 |
| `Wangyi.Items.GAS` | 通过：既有护甲/体力恢复 GE 未被破坏 |
| `Wangyi.Camp.InteractionInterface` | 通过 |
| `Wangyi.Extraction.MatchedRaid` | 通过 |
| `Wangyi.Inventory.RaidLoot` | 通过 |
| `Wangyi.MapIntegration.InitialPlayerSpawn` | 通过 |
| `Wangyi.Network`（3 项）、`Wangyi.Inventory.CampCommerce`、`Wangyi.Inventory.WarehouseScroll`、`Wangyi.Quests.DesignerBoard` | 通过 |

测试重点：

- `29.9kg` / `30.0kg` 无普通负重；`30.1kg` 有。
- `59.9kg` 只有普通负重；`60.0kg` / `60.1kg` 有严重负重。
- `60→60.1kg` 严重负重句柄保持不变（不重置周期）。
- 严重负重把 0.5 点剩余耐力扣到 0，随后 `59.9kg` 立即移除严重负重。
- 普通负重下冲刺按周期扣耐力；正常状态下自然恢复。
- 降到 30kg 时移速/消耗倍率回到 1。

未执行：

- 三个真实客户端连接专服后的负重同步、冲刺预测/纠正、UI 显示和延迟测试。
- 真实 DataTable 的重量平衡与大量物品转移的性能测试。
- `wangyiServer` 目标仍受安装版引擎限制未编译。
- 负重 HUD 数字显示（当前只有属性复制和移动效果；任务未要求新增 UI 美术）。

## 10. 风险与注意

1. **标准 CMC，不是自定义 CMC 子类**：当前仓库没有之前的自定义 CMC；本次按确认方案用标准 CMC 读取 `MaxWalkSpeed`。若后续恢复自定义 CMC，应把 `MoveSpeedMultiplier`/`Stamina` 的读取迁移到 CMC 的 `GetMaxSpeed`，并保留冲刺 RPC。
2. **周期 GE 的执行计算在服务器运行**；客户端没有本地周期扣除，只做属性复制和移动预测。
3. **严重负重周期效果不重建**：重量在 60kg 上下反复跨线时会按设计移除/重新应用；不要在同一严重负重区间内重复应用，否则会重置周期。
4. **普通负重重建**：重量变化时普通 GE 会移除/重建，它是非周期效果，不会绕过耐力扣除。
5. **物品重量默认 1kg/件**：现有 DataTable 没有重量列时按默认值生效；需要按物品调整（尤其弹药堆叠）以免整体过重。
6. **恢复与严重扣除的优先级**由 `bAllowRegenWhileHeavy` 控制；默认严重负重压制恢复。
7. **静止严重负重**由 `bHeavyDrainWhileStationary` 控制；默认继续扣除。
8. **未做背包算法/地图流送/战斗/交互/匹配/撤离改动**；物品重量只是数据字段和只读查询。
