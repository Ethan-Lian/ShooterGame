# ShooterGame

基于 Unreal Engine 5.9 开发的多人第三人称射击项目，聚焦 **服务端权威战斗、GAS 状态管理及 Pawn 生命周期一致性**。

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

实现服务器裁决的 Hitscan 射击链路，由服务器处理开火、弹药消耗、换弹、命中伤害与死亡。客户端通过复制状态及 GameplayCue 获取相应表现。

基于 GAS 组织射击、疾跑与死亡能力，通过 GameplayEffect、AttributeSet 和 GameplayTag 管理伤害、属性及角色状态。WeaponInstance 保存弹量并仅向拥有者复制，武器外观对其他相关客户端可见。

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
- [武器与战斗](docs/systems/weapon-combat.md)
- [联机流程](docs/systems/multiplayer-session.md)
- [比赛生命周期](docs/systems/match-lifecycle.md) · [据点计分](docs/systems/control-point-scoring.md)
