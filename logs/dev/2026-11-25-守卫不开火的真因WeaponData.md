# 2026-11-25 巡逻怪"看到玩家却不攻击"的真正原因（第二轮）

## 需求方原话

> 为什么巡逻的怪看到玩家后没有主动攻击

> 不行，这是严令禁止的

## 先说清楚：上一轮我修的那一层**不够**

上一轮（提交 `ca59b66`）我让守卫"感知到玩家就把巡逻树换成 `BT_MJEnemy` 战斗树"，
并且用运行时日志证明了 `[Patrol] … 发现玩家 → 切战斗树` 会发生。
**但"切了战斗树"不等于"会开火"** —— 我把验收停在了"切树"这一步，没有再往下验一层。

## 这一轮查到的真因：守卫的枪**没有 WeaponData**，弹药恒为 0

`BTTaskNode_Fire::TickTask` 的检查顺序（`Private/AI/BTTaskNode_Fire.cpp`）：

| 检查 | 守卫的情况 |
|---|---|
| `Cast<AEnemyCharacter>` | ✓ 守卫就是 `AEnemyCharacter` 直系（不是 `AMJEnemyBase` 也没问题） |
| `CurrentEnemy` 有效 | ✓ 感知链已经维护 |
| `AICharacterAsset` 非空 | ✓ 上轮补的 `DA_AI_Basic` 兜底 |
| `CurrentWeapon` 非空 | ✓ 上轮补的 `WeaponClass` 兜底 |
| `Weapon->UsesAmmo() && GetCurrentAmmo() <= 0` → `Reload()` + return | **✗ 死在这里** |

为什么会死在这里：

```
AWeapon_Shooting::BeginPlay() 第一句就是   if (!WeaponData) return;
                                          → CurrentAmmo 永远停在 0
BTTaskNode_Fire: 每帧走「没子弹 → Reload()」
AWeapon_Shooting::Reload()  第一句也是     if (!WeaponData) return;
                                          → 换弹也不会有结果
⇒ 永远轮不到 Fire()
```

而 `WeaponData` 为什么是空：**5 种怪有 `AMJEnemyBase::ApplyEnemyData` 从 `DA_Enemy_*` 灌 `WeaponData`，
守卫是 `AEnemyCharacter` 直系、没有这条路**，BP 里也没配。
所以表现就是"发现了、也切树了、就是不开枪"。

## 修法（两处）

1. `ARuinsPatrolGuard::BeginPlay`：给守卫的枪补 `WeaponData` + 补弹药
   - 先试 `LoadObject<UWeapon_DataAsset>("/Game/Quests/DA_ExplorerSidearm")`（main 带进来的真实武器数据）；
   - 拿不到就 `NewObject<UWeapon_DataAsset>` 用类默认值兜底——**宁可数值朴素，也不能没数据**；
   - 因为 `BeginPlay` 早就跑过了（那时还没数据），所以手工补 `CurrentAmmo = MagazineSize`。
   - 自证日志扩成五个前置 + 弹药：`武器数据=? 弹药=N`。
2. `BTTaskNode_Fire`：在 `Weapon->Fire(...)` 之后加一行 `[Fire] <谁> 开火 → <打谁>`。
   这一行**只有真的调用到 `Fire()` 才会打**，正是这次缺的那层观测。

## 验证（这次验到"真的开火"）

真机跑遗迹地图 90 秒：

```
[Patrol] BP_MossGuard_C_0 战斗前置: 巡逻树=有 战斗树=有 武器=Weapon_Shooting_0 武器数据=有 弹药=30 AI参数=有
[Patrol] BP_MossGuard_C_0 发现玩家 → 切战斗树
[Fire] BP_MossGuard_C_0 开火 → RuinsMapCharacter_0      ← 90 秒 6 次；这行以前从未出现过
```

| 验证项 | 结果 |
|---|---|
| 编译 | `Result: Succeeded` |
| 真机 90 秒 | `武器数据=有 弹药=30` ✓ 且 **`[Fire]` 开火 6 次** ✓ |
| 全量自动化测试 | **23 通过 / 0 失败** |
| `tools/gate_check.ps1` | **FAIL 0 / WARN 3 / exit 0** |

## 雷区记录

### 雷区 30：验收要验到"用户能感知的那一步"，不能停在中间态

**现象**：上一轮我验到"发现玩家 → 切战斗树"就收工并宣称修好；实际玩家看到的仍是"站着不动不开枪"。
**原因**：这条链有四段——**感知 → 切树 → 追击占位 → 开火**。我验了前两段，
而断点在最后一段（`WeaponData` 空 → 弹药 0 → 永远在换弹）。
**正确做法**：为"用户可见的结果"各设一个**独有的可观测点**，验到那个点为止：
- "切了树"→ 验 `[Patrol] … 切战斗树`；
- "真的开枪"→ 验 `[Fire] … 开火`（**且必须在 Fire() 之后打，不能打在函数入口**，
  否则"进到函数但被 early-return"也会被记成开火——那就又变成假的通过）。
同类还有：出生成功 ≠ 有控制器 ≠ 有武器 ≠ 有弹药 ≠ 会开火。**每一环都要有自己的日志**。

### 雷区 31：`WeaponData` 这类"数据槽为空就静默失效"的依赖，必须有兜底或断言

`AWeapon_Shooting::BeginPlay` / `Reload` 都是 `if (!WeaponData) return;` ——
**空数据不会报错、不会崩，只会"什么都不发生"**，这正是最难查的一类。
新增任何"由代码动态生成武器"的路径（守卫、召唤物、掉落枪），都要顺手填 `WeaponData`
并在自证日志里打出 `武器数据=? 弹药=N`。

## 遗留

- `DA_ExplorerSidearm` 是 main 的探索者手枪数据；守卫目前**共用这一套手感**。
  要按类型区分（弓/弩/巨剑/重甲巨槌），在各自守卫 BP 里配 `WeaponClass` + 对应 `WeaponData` 即可
  （C++ 兜底只在为空时生效，BP 配了就以 BP 为准）。
- 近距离/追击参数来自 `DA_AI_Basic`，48 只守卫共用；要分层得给 `BP_*` 配不同 `AICharacterAsset`。
- `[Fire]` 日志目前是 Display 级：真机一场战斗会打若干行（本次 90 秒 6 行）。
  若嫌刷屏，可降到 Verbose，但**别删**——它是这条链唯一的"真的开火"观测点。
- **护甲改造仍未做**（需求方口径：去护甲分级 → 纯生命值＋部位受伤倍率；武器区分维度换成噪音半径＋伤害）。
