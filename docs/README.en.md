# Mystic Ruins (《秘境迷踪》) — UE Game Demo

A third-person single-player **extraction shooter** demo built on Unreal Engine 5.7, with connected
surface/underground levels, doors and keys, looting, a grid inventory, and a timed extraction flow.

> This file is the English counterpart of [`README.md`](README.md). The Chinese version is canonical;
> if the two ever disagree, follow `README.md` and fix this one.

## Getting started

The repository stores maps, models, materials, and textures through **Git LFS**.
Install Git LFS first, then:

```powershell
git lfs install
git clone https://github.com/qinyun490/wangyi.git
cd wangyi
git lfs pull
```

Open `project/wangyi.uproject` with Unreal Engine 5.7. This is a C++ project, so the matching
Visual Studio C++ / Unreal toolchain must be installed; on first open, build the project module
when prompted. Build outputs and caches are not committed.

The default map is `/Game/Maps/L_Ruins_v009`. Press Play and use the built-in player start.

## Key directories

> These are paths **inside the engine project**. The engine project lives in the `project/`
> subdirectory of the repository (see `AGENTS.md` §2.1), so prepend `project/` where needed.

- `project/Source` — character, game rules, interaction, UI, and test code.
- `project/Config` — project configuration and default map settings.
- `project/Content/Maps` — the master map plus the surface, underground, and transition sublevels.
- `project/Content/Ruins` — models, materials, and textures required by the map. Do not delete by folder name.
- `docs/Docs` — map structure notes.

All three areas are still loaded at once. The structure for independent loading exists, but the
automatic switching code is not wired up yet — see [map partition notes](Docs/地图分区说明.md) (Chinese).

## Controls

WASD to move, mouse to look, Left Shift to sprint, Space to jump, left mouse button to fire,
**hold the right mouse button to aim** (only while holding a ranged weapon), R to reload, E to
interact, Tab to toggle the inventory, and `1` / `2` to buy movement / health upgrades. After the
match is settled, press R to restart.

> Bindings follow the input path the default map actually runs (`ARuinsMapCharacter`'s raw key
> bindings — see `Agent/05_角色操作定义.md` §8.3, Chinese only). Right-mouse aim **is** bound on this
> path; pressing it while holding a melee weapon or a throwable does nothing, by design.

## Current scope of this upload

Code, configuration, UE project files, runtime map assets, and documentation. Artwork sources,
the generation pipeline directory `Art`, build outputs, caches, logs, and backups are kept locally
and are not part of this upload.

The playable slice currently covers map exploration, door locks and keys, looting, and the
extraction flow. The character still uses a placeholder model, and full enemy, weapon, and
animation assets are not configured yet.
