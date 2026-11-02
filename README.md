# 《秘境迷踪》UE 游戏 Demo

基于 Unreal Engine 5.7 的遗迹探索 Demo，包含连通的地表与地下地图、门与钥匙、搜刮、背包及限时撤离流程。

## 获取与打开

仓库使用 Git LFS 保存地图、模型、材质及贴图。请先安装 Git LFS，再执行：

```powershell
git lfs install
git clone https://github.com/qinyun490/wangyi.git
cd wangyi
git lfs pull
```

使用 Unreal Engine 5.7 打开 `wangyi.uproject`。这是 C++ 项目，需要安装对应的 Visual Studio C++/Unreal 开发工具；首次打开按提示编译项目模块。编译产物与缓存不在仓库中。

默认总地图为 `/Game/Maps/L_Ruins_v009`。点击播放，使用默认玩家出生点。

## 主要目录

- `Source`：角色、游戏规则、交互、界面及测试代码。
- `Config`：项目配置及默认地图设置。
- `Content/Maps`：总地图与地表、地下、连接通道子关卡。
- `Content/Ruins`：地图需要的模型、材质和贴图，不要按文件夹名误删。
- `Docs`：地图结构说明。

当前三个区域仍同时加载。已完成后续独立加载的结构准备，自动切换代码尚未接入，详见 [地图分区说明](Docs/地图分区说明.md)。

## 基本操作

WASD 移动，鼠标转向，Shift 冲刺，空格跳跃，E 交互，Tab 背包。结算后 R 重新开始。

当前提供地图探索、门锁与钥匙、搜刮和撤离流程；角色使用占位模型，尚未配置完整敌人、武器及动画资源。

## 本次上传范围

上传代码、配置、UE 项目文件、运行地图资源与说明文档。美术原稿及生成过程目录 `Art`、编译输出、缓存、日志和备份保留在本地，不随本次上传。
