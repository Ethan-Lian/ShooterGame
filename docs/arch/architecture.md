# ShooterGame 架构

UE 5.9 · Dedicated Server（DS）· 当前配置 2–4 人

客户端发送输入并播放表现。服务器决定比赛阶段、战斗结果、积分和重生。Steam 负责好友邀请，所有玩家直连同一台专服。

## 状态归属

| 对象 | 职责 |
| --- | --- |
| GameMode / GameState | GameMode 在服务器执行比赛规则，GameState 向客户端同步阶段、截止时间、据点和排名。 |
| PlayerState | 持有 Ability System Component（ASC）、属性和 Inventory。同局重生时保留。 |
| Pawn / PawnExtension | 当前 Pawn 是 ASC 的 Avatar。PawnExtension 负责绑定和解绑。 |
| Inventory / Equipment | Inventory 持有武器实例，Pawn 上的 Equipment 记录当前装备并管理外观。 |
| PlayerController / HUD | 转发输入，观察当前 Pawn。本地第一人称表现由 FirstPersonPresentation 处理。 |

## 战斗状态如何跨越换枪和重生

```mermaid
flowchart LR
    PS[PlayerState] --> ASC[ASC]
    PS --> Inventory
    Inventory --> A[实例 A]
    Inventory --> B[实例 B]
    Pawn --> Ext[PawnExtension]
    Ext -->|绑定 Avatar| ASC
    Pawn --> Equipment
    Equipment -->|按当前实例授予和撤销| ASC
    Equipment -->|对相关客户端复制| View[装备外观]
    ASC -->|动作标签| Combat
    Combat -->|换弹时间线| Anim[动画]
    Inventory -->|仅拥有者| HUD[本地弹量显示]
    ASC -->|逐发预测与回执| HUD
```

切枪只替换当前装备授予。死亡时注销这条命的两个实例，重生时重新配装。跨局旅行后即使 Controller 仍在，也要重新观察新 Pawn 和 HUD。详见[逐发时序](../systems/weapon-combat.md)和[双端验证](../systems/combat-validation.md)。

## 阅读入口

| 主题 | 关键问题 |
| --- | --- |
| [联机与会话](../systems/multiplayer-session.md) | Steam 邀请如何进入专服？ |
| [比赛生命周期](../systems/match-lifecycle.md) | 何时开局、结算和自动换局？ |
| [武器与战斗](../systems/weapon-combat.md) | 弹量由谁修改，哪些数据仅拥有者可见？ |
| [Pawn 生命周期](../systems/pawn-lifecycle.md) | 重生时如何避免旧 Pawn 清掉新绑定？ |
| [据点计分](../systems/control-point-scoring.md) | 独占中断和比赛到期时如何结算？ |

[所有权决策](../adr/0001-pawn-lifecycle-ownership.md) · [C++ 工程约定](../engineering/code-quality.md)
