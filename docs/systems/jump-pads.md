# 跳板

`AShooterJumpPad` 只在服务器处理激活重叠。有效触发者必须是当前 PlayerState 的 Pawn，已完成 `GameplayReady`，持有 Controller，存活且仍可移动；比赛动作许可关闭时拒绝发射。

发射速度使用跳板局部配置，经 Actor 旋转转换为世界速度；缩放不改变力度。`UShooterMovementStateComponent` 在服务器及自主客户端应用 `LaunchCharacter`，并在落地、移动模式改变或解绑时恢复跳板设置的空中控制。

再次触发间隔按 Pawn 独立记录，过期或失效引用在下一次重叠时清理。按钮下压、发光与空间音效通过不可靠 Multicast 只提供反馈，不参与发射规则。

## 代码入口

- [ShooterJumpPad.cpp](../../Source/ShooterGame/Private/Gameplay/ShooterJumpPad.cpp)：服务器校验、触发间隔和本地反馈。
- [ShooterMovementStateComponent.cpp](../../Source/ShooterGame/Private/Components/ShooterMovementStateComponent.cpp)：服务器与自主客户端的发射执行。
