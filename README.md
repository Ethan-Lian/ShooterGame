# ShooterGame

基于 Unreal Engine 5.9 开发的多人射击项目，聚焦 **服务端权威战斗、GAS 状态管理及 Pawn 生命周期一致性**。

比赛运行在 Dedicated Server 上，当前配置支持 2–4 人。玩家按独占据点的时间得分，服务器负责命中判定、重生、结算和自动换局。

### 架构总览

```mermaid
flowchart LR
    A[玩家 A] <-->|好友邀请| S[Steam Lobby]
    B[玩家 B] <-->|接受邀请| S
    A -->|IP 直连| D[Dedicated Server]
    B -->|IP 直连| D
    D --> M[GameMode · 准入与比赛规则]
    D --> P[PlayerState · ASC 与 Inventory]
    D --> G[GameState · 同步比赛进度]
```

### 核心实现

**1. 多人 Pawn 生命周期**

围绕 PlayerState、Character 和 AbilitySystemComponent 的职责边界，处理 Pawn 创建、Possession、死亡、销毁与重新生成过程中的状态初始化和清理。

PlayerState 持有 ASC、属性与 Inventory，Character 作为当前 Avatar，PawnExtension 统一协调绑定与解绑，保证重生和地图切换后的状态一致性。

**2. 服务端权威战斗**

每次按住激活一次 Fire Ability。拥有者逐发预测枪口表现和弹量显示，服务器逐发校验装备、比赛状态和射速，再扣弹、执行 Hitscan 并结算伤害。客户端按 ShotId 和权威快照纠正显示。

同一条命有两个独立的 WeaponInstance。切回原槽保留弹量和射速期限，重新授予开火、瞄准和换弹能力。实例只向拥有者复制，其他玩家可见装备外观、瞄准姿态和换弹动画。

[双端 PIE 验证记录](docs/systems/combat-validation.md)记录了 UE 5.9 单进程 Dedicated PIE 下的限速、预测纠正和换局数据。当前服务端按处理请求时的视点判定命中，未实现延迟补偿。

追踪一次开火可以从 [GA_FireWeapon.cpp](Source/ShooterGame/Private/AbilitySystem/Abilities/GA_FireWeapon.cpp) 的 `PredictShot` 开始。服务端在 `ProcessShotRequest` 处理请求，由 [WeaponInstance](Source/ShooterGame/Private/Weapon/ShooterWeaponInstance.cpp) 的 `TryCommitShot` 检查弹量和射速期限。客户端收到 `ReceiveShotSnapshot` 回执后校正预测。一次按住期间，服务器最多暂存一条提前到达的后续请求。

**3. 多人会话**

Steam Lobby 负责好友邀请。创建者与受邀者分别直连同一台预先启动的专服。服务器决定谁能加入、何时开局。跨机器联机前需配置[专服地址](docs/systems/multiplayer-session.md)。

**4. 据点争夺与比赛流程**

以据点独占时间累积个人积分，多人争夺时暂停计分，计时与积分由服务器统一裁决。支持比赛倒计时、死亡重生、积分排名与胜负结算。

比赛结束后停止战斗与移动。结算 10 秒后，服务器自动请求通过 Seamless Travel 重开当前地图。

**5. 移动与战斗表现**

支持移动、跳跃、蹲伏、疾跑、开镜瞄准与跳板发射。本地使用第一人称双臂与武器表现，其他玩家看到第三人称角色动画和武器。

包含镜头后坐力、枪身回弹、换弹动画、枪口与弹着效果，以及命中、击杀和受伤反馈。

**6. HUD 与游戏设置**

HUD 展示血量、弹药、准星、据点状态、比赛剩余时间及结算结果。对局内可通过 Esc 打开设置，实时调整并保存鼠标灵敏度，或清理会话后退出游戏。

### 项目资源

项目使用 Unreal Engine 5.9。游戏资源和地图没有放入 Git 仓库；仅有仓库中的代码与配置无法还原完整项目，需要另行准备这些资源。

### 项目文档

- [架构总览](docs/arch/architecture.md)
- [Pawn 生命周期](docs/systems/pawn-lifecycle.md)
- [武器与战斗](docs/systems/weapon-combat.md) · [双端 PIE 验证记录](docs/systems/combat-validation.md)
- [联机流程](docs/systems/multiplayer-session.md)
- [比赛生命周期](docs/systems/match-lifecycle.md) · [据点计分](docs/systems/control-point-scoring.md)
