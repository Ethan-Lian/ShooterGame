# 比赛生命周期

[GameMode](../../Source/ShooterGame/Private/GameMode/ShooterGameMode.cpp) 执行规则，[GameState](../../Source/ShooterGame/Private/GameState/ShooterGameState.cpp) 同步比赛状态。服务器默认加载 `GameLevel`。

| 阶段 | 服务器行为 |
| --- | --- |
| 等待 | 仅 Dedicated Server 可开局。至少 2 人，不超过 [MaxPlayers](../../Config/DefaultGame.ini)（当前 4）。所有玩家完成旅行，有效玩家数与登录人数一致，正式出生点充足。 |
| 开局 | 随机分配互不重复的出生点，重置积分和结果，发布结束时间。同局重生复用分配的出生点。 |
| 进行 | `IsMatchGameplayAllowed()` 要求比赛进行中、已设置截止时间且剩余时间大于零。开火、换弹、冲刺和重生都受此限制。 |
| 结算 | 结清[据点积分](control-point-scoring.md)，生成排名，停止战斗、移动和重生，再发布最终结果。 |
| 换局 | 结算后 10 秒，若仍处于 `WaitingPostMatch` 且结果已确认，服务器自动请求通过 Seamless Travel 重开当前地图。下一局重新检查开局条件。 |

[GameMode 默认值](../../Source/ShooterGame/Public/GameMode/ShooterGameMode.h)为每局 180 秒、[重生](pawn-lifecycle.md)延迟 3 秒。蓝图可覆盖这两个值。

## 单进程 PIE 换局

在 UE 5.9 中开启 `net.AllowPIESeamlessTravel 1` 后，客户端可能先于专服载入目标地图。引擎的 `UNetConnection::UpdateLevelVisibility` 在旅行中缓存可见性消息，同时执行当前世界的校验。过渡地图可能还没有目标子关卡，带 `UEDPIE_0_` 前缀的临时包也没有同名磁盘文件，因而可能触发 `MissingLevelPackage`。

[PlayerController](../../Source/ShooterGame/Private/Controller/ShooterPlayerController.cpp) 在 `NotifyLoadedWorld` 的中途通知中检查同进程的 PIE 专服。若专服仍在换图，客户端通过 `SetSeamlessTravelMidpointPause` 停在过渡地图，等专服完成旅行后继续。等待随过渡世界失效而结束。该逻辑仅编入编辑器，保留引擎包校验。分进程和打包环境没有这项同步。

## 客户端显示

- 倒计时取服务器截止时间减服务器当前时间，最低为零。比赛结束由服务器决定。
- 结算状态可能先于排名到达。HUD 等待 `bIsFinalized` 后展示快照。
- 积分降序，同分按 PlayerId 升序排列。最高分并列者均获胜，包括全员零分。结算后玩家离开不改变快照。
