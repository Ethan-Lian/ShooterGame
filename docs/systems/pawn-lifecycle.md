# Pawn 生命周期

同局重生时，PlayerState、ASC、属性集和 Inventory 继续存在。Pawn 会替换，默认武器实例随死亡清理，重生后重新创建。

| 时机 | 行为 |
| --- | --- |
| 出生 | [PawnExtension](../../Source/ShooterGame/Private/Components/ShooterPawnExtensionComponent.cpp) 等待 PlayerState 与 ASC 就绪，绑定当前 Avatar 和组件，进入 `GameplayReady`。存活的 Pawn 随后刷新默认装备。 |
| 死亡 | [GA_Death](../../Source/ShooterGame/Private/AbilitySystem/Abilities/GA_Death.cpp) 取消其他能力，施加 `State.Dead` 并发送死亡消息。死亡 Tag 回调触发角色表现和[装备清理](weapon-combat.md)。 |
| 重生 | [GameMode](../../Source/ShooterGame/Private/GameMode/ShooterGameMode.cpp) 在计时结束后复核比赛许可和当前 Pawn，移除旧 Pawn，调用 [ResetCombatStateForRespawn](../../Source/ShooterGame/Private/PlayerState/ShooterPlayerState.cpp) 重置状态，再生成并绑定新 Pawn。 |

## 解绑约束

- 就绪检查可重复触发，同一个 Pawn 不重复绑定 ASC。
- 旧 Pawn 只清理自己的组件和委托。取消共享 ASC 的能力、清输入或移除 Cue 前，必须确认旧 Pawn 仍是当前 Avatar。清除 Avatar 前再次核对。
- Controller 切换 Pawn 时解除旧的就绪监听，HUD 跟随当前 Pawn。

[所有权决策](../adr/0001-pawn-lifecycle-ownership.md) · [比赛与重生条件](match-lifecycle.md)
