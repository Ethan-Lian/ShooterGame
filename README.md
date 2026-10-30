# ShooterGame

UE5.8 多人第三人称射击项目，围绕 GAS、服务端权威和清晰的 Pawn 生命周期构建。

当前收敛为一张测试地图、可配置人数的 Listen Server 房间、一把固定 Hitscan 武器。玩法精简已完成，2026-10-05 开发者确认双人回归通过，覆盖双方持枪、双向伤害/击杀、连续重生后的移动/瞄准/开火/血量恢复，以及死亡不掉落、无重复武器或残留表现。下一步理解保留的核心链路，再实现射击预测与弱网性能优化。Steam 好友加入入口保留；真实 Steam 好友联机、完整 Travel、多客户端观察与弱网仍待独立验证。Git 保管代码、配置和重要文档，游戏资源与重启计划由本地单独保管。当前实现见 [架构文档](docs/arch/architecture.md)，生命周期与验证记录见 [Pawn Lifecycle](docs/systems/pawn-lifecycle.md)。

## Overview

ShooterGame 是一个个人开发的多人射击项目。当前玩法包含移动、瞄准、冲刺、固定 Hitscan 武器、伤害、死亡和重生。拾取、切换、丢弃、掉落表现和 Projectile 已移除；Inventory 仅保留固定武器条目及必要复制链路。

项目重点不是堆叠功能，而是理解并落实 UE5 多人 Gameplay 的关键边界：

- `PlayerState` 保存跨 Pawn 生命周期存在的玩家状态。
- `Character` 代表当前身体和 ASC Avatar。
- Gameplay Components 分担战斗、移动、装备、Pawn 生命周期和本地第一人称表现。
- GAS 负责能力、属性、状态 Tag、伤害和 GameplayCue。
- 服务器裁决开火、弹药、换弹、伤害、死亡和重生；客户端不预测射击。

## Features

- 第三人称移动：移动、跳跃、蹲伏、瞄准、冲刺
- 武器循环：服务器出生授予固定武器，死亡清理，重生重新授予
- 战斗路径：服务器权威 Hitscan，弹匣弹药真实扣除、按武器规则换弹，备弹无限；射击预测尚未实现
- 视角表现：本地拥有者看到第一人称双臂与武器，其他玩家看到第三人称身体和世界武器；GameplayCue 确认后播放本地开火反馈
- GAS：Ability、Effect、Attribute、GameplayTag、GameplayCue
- 生命周期：Possession、UnPossession、死亡、Pawn 销毁与重生
- 多人会话：Steam Session、Lobby、Invite、Travel 原型插件

## Architecture

```mermaid
flowchart LR
    INPUT["Enhanced Input"] --> PC["PlayerController<br/>local input routing"]
    PS["PlayerState<br/>long-lived state"] --> ASC["ASC + Attributes"]
    PS --> INV["Inventory<br/>single fixed weapon entry"]
    PC --> PAWN["PlayerCharacter<br/>current Avatar"]
    PAWN --> EXT["PawnExtension<br/>lifecycle coordination"]
    PAWN --> COMP["Combat / Movement / Equipment"]
    PAWN --> FP["FirstPersonPresentation<br/>local view feedback"]
    EXT --> READY["GameplayReady state"]
    READY --> PC
    COMP --> ASC
    COMP --> INV
    ASC --> GAS["Abilities / Effects / Cues"]
    GAS --> MSG["Death Message"]
    MSG --> GM["GameMode<br/>respawn authority"]
    SESSION["MultiplayerSession Plugin"] --> PC
```
