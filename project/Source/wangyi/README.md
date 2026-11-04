# 代码分类

`Public` 放头文件（`.h`），`Private` 放实现（`.cpp`），两边按相同的功能目录分类。

| 目录 | 内容 |
|---|---|
| Characters | 角色基类、玩家角色、观战角色 |
| Player | 玩家控制器、玩家状态 |
| AI | AI 角色、控制器、配置数据、行为树任务与条件 |
| Weapons | 武器基类、射击、霰弹枪、近战、投掷物及武器数据 |
| Game | 游戏模式、游戏状态、大厅模式 |
| UI | HUD、AI 血条、房间页面和房间条目 |
| Gameplay | 靶子等场景交互对象 |
| Tests | 自动化测试（仅 Private） |

例如：

```text
Public/Characters/CombatCharacter.h
Private/Characters/CombatCharacter.cpp
Public/UI/RoomMenuWidget.h
Private/UI/RoomMenuWidget.cpp
```

项目内部引用从 Public 根目录开始写：

```cpp
#include "Characters/CombatCharacter.h"
#include "UI/RoomMenuWidget.h"
```

`*.generated.h` 仍使用原来的文件名，不添加分类路径。
全部代码已合并到 wangyi 模块；模块入口为 wangyi.cpp、wangyi.h，构建配置为 wangyi.Build.cs。
原 Cs 前缀已按功能重命名，导出宏统一为 WANGYI_API；保留原有游戏逻辑。
