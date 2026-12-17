# 据点计分

**独占累计满 1 秒得 1 分。** 争夺期间暂停，未满 1 秒的余量归原玩家，下次独占时累加。局末不进位，新局清零。

| 区域内有效玩家数 | 据点状态 | 计分 |
| --- | --- | --- |
| 0 | 空闲 | 无 |
| 1 | 独占 | 计入该玩家 |
| ≥ 2 | 争夺 | 暂停 |

[ControlPoint](../../Source/ShooterGame/Private/Gameplay/ShooterControlPoint.cpp) 只跟踪角色 Capsule 的重叠。玩家须持有当前 Pawn，具备 Controller，已进入 `GameplayReady` 且存活。按 PlayerState 去重。

[GameMode](../../Source/ShooterGame/Private/GameMode/ShooterGameMode.cpp) 在占领者变化、死亡、离开或比赛结束时，先结算上一段独占时间，再更新计分对象。结算时刻取服务器当前时间和比赛截止时间的较小值。

[PlayerState](../../Source/ShooterGame/Private/PlayerState/ShooterPlayerState.cpp) 保存个人积分和余量。例如同一玩家先后独占 0.7 秒和 0.6 秒，中间经过争夺，最终得 1 分并保留 0.3 秒。
