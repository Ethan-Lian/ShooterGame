# 据点计分

地图放一个 `AShooterControlPoint`。服务器统计独占时间，整秒加分，争夺时暂停。

## 数据

| 位置 | 保存内容 |
| --- | --- |
| ControlPoint | Capsule 重叠候选的 weak set |
| GameMode | 当前计时玩家、上次结算时间、一个计分 Timer |
| PlayerState | 原生 Score、个人不足一秒的 ControlTimeRemainder |
| GameState | Empty / Held / Contested 和独占者快照 |

`EvaluateOccupancy` 只认当前、已 Possess、GameplayReady 且存活的 Pawn，按 PlayerState 去重。零人 Empty，一人 Held，多人 Contested。

## 结算

```text
Overlap / 死亡 / Logout / Pawn EndPlay / 重生完成 / 计分 Timer
  → RefreshControlPointScoring
  → 裁剪服务器时间到比赛截止时间
  → EvaluateOccupancy → ChangeScoringPlayer
  → 先给旧玩家结账，再切换计时玩家
  → 发布快照，安排下一整秒或截止时间的 Timer
```

- Timer 只唤醒，实际加分按服务器时间差计算，不按回调次数加分。
- `AddControlTime` 把新增时长与个人余数相加，向下取整增加 Score，余数留给下次。
- 暂停、死亡、重生不清个人余数；新一局统一重置。比赛截止时不足一秒不进位。
- 旧玩家刚死亡或离开，也要结清此前的独占时间；当前状态不能抹掉已发生的占用。
- 据点 BeginPlay 补读已有重叠；RestartPlayer 完成后再刷新，避免 Spawn Overlap 早于 Possess。
- 比赛结束前结清最后一段时间并清 Timer，结束顺序见 [比赛结算](match-results.md)。
- GameState 首次发布据点快照时标记初始化；客户端将首次同步作为表现基线。状态颜色按本地 PlayerState 与 SolePlayer 关系计算，声音只响应状态或独占者变化。
- 场景底盘用颜色和亮度表现状态：空闲浅白慢呼吸、自己占领青色常亮、他人占领橙红常亮、争夺黄色脉冲。HUD 显示空闲、自己/他人占领、争夺暂停计分；首次快照到达前显示同步中。
- 据点上方的 A 与简短状态文字在各客户端朝向本地镜头，并按距离适度缩放；沿用底盘状态色，不复制表现变换，不参与计分。

## 碰撞

CaptureVolume 为 QueryOnly，只与 Pawn Overlap，且只收角色 Capsule。
使用独立 `ControlPoint` Object Channel（ECC_GameTraceChannel1），配置见 [DefaultEngine.ini](../../Config/DefaultEngine.ini)。武器查询见 [武器与战斗](weapon-combat.md)。

GameLevel 中央复用本地墙体与路障布置三处高掩体、四处低掩体，保留据点标识、绕侧入口、出生与跳板路线；掩体采用独立素材副本、WorldStatic 和 box simple collision。

## 代码入口

- [ShooterControlPoint.cpp](../../Source/ShooterGame/Private/Gameplay/ShooterControlPoint.cpp)：候选维护和占用判断。
- [ShooterGameMode.cpp](../../Source/ShooterGame/Private/GameMode/ShooterGameMode.cpp)：计时和切换结算对象。
- [ShooterPlayerState.cpp](../../Source/ShooterGame/Private/PlayerState/ShooterPlayerState.cpp)：整秒积分与余数。
