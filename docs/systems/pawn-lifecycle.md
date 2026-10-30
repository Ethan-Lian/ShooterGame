# Pawn 生命周期

所有权划分见 [ADR-0001](../adr/0001-pawn-lifecycle-ownership.md)。

## 初始化

`BeginPlay`、`OnRep_PlayerState`、Controller 变更都进入 PawnExtension 的同一套检查。

```text
Spawned → PlayerStateReady → ASCReady → ComponentBindingsReady → GameplayReady
```

1. 等 PlayerState 和 ASC 可用；绑定对象变了，先解绑旧关系。
2. 解绑旧 Avatar，再用当前 Pawn 初始化 ActorInfo。Startup Ability / Effect 只由服务器授予一次。
3. Health、Movement 绑定 ASC，订阅 `State.Dead`。
4. 进入 GameplayReady，按当前 Tag 恢复存活或死亡表现，再刷新装备。

重复初始化不重复绑定。Controller 变更会刷新 ActorInfo；Controller 清空则解绑。

Pawn 的组件绑定完成后才发布 `GameplayReady`。Controller 先订阅状态再检查当前值；HUD 创建 Widget 后请求同步，只观察当前 Controller 的就绪 Pawn。

## 解绑

`UnPossessed`、Controller 清空、`EndPlay` 都进入 `UninitializePawn`，允许重复调用。

- 只有 `ASC->GetAvatarActor() == Pawn` 时，才取消激活中的 Ability、清输入和 GameplayCue。
- 清理当前 Pawn 的 Combat、Equipment、Movement、Health 和 Death Tag 订阅。
- 清 Avatar 前再次确认归属：Owner 有效时 `SetAvatarActor(nullptr)`，否则 `ClearActorInfo()`。
- 清除本地绑定，回到 Spawned。当前所有激活 Ability 都按 Pawn 生命周期处理。

## 死亡与重生

```text
Health <= 0 → GameplayEvent.Death → GA_Death（ServerOnly）
  → 应用 State.Dead → 广播 Message.Player.Death
```

`State.Dead` 是死亡状态，输入、碰撞和 Montage 跟随它更新。消息之后的重生流程见 [比赛生命周期](match-lifecycle.md)，装备处理见 [武器与战斗](weapon-combat.md)。

## 代码入口

- [ShooterPawnExtensionComponent.cpp](../../Source/ShooterGame/Private/Components/ShooterPawnExtensionComponent.cpp)：初始化、绑定和解绑。
- [ShooterPlayerController.cpp](../../Source/ShooterGame/Private/Controller/ShooterPlayerController.cpp)：本地 HUD 就绪观察与旧 Pawn Delegate 清理。
- [PlayerCharacter.cpp](../../Source/ShooterGame/Private/Character/PlayerCharacter.cpp)：引擎回调和存活/死亡表现。
- [ShooterPlayerState.cpp](../../Source/ShooterGame/Private/PlayerState/ShooterPlayerState.cpp)：ASC 初始化和重生状态重置。
- [GA_Death.cpp](../../Source/ShooterGame/Private/AbilitySystem/Abilities/GA_Death.cpp)：死亡事件和消息。

## 踩坑/变更

- KillZ 由 Character 在服务器归零 Health 并触发既有 Death 事件；停止越界身体的移动并保留 Pawn，沿用死亡表现和重生流程，已死亡时不重复触发。
- 旧 Pawn 销毁时，ASC 可能已经绑定新 Pawn；清理前必须检查 Avatar 归属。
- PlayerState 和 Controller 的复制顺序不固定，不能靠某一个回调一次性完成初始化。
- HUD 与 Pawn 的创建顺序不固定；失去 `GameplayReady` 时撤销 Health 观察，旧 Pawn 回调只在仍是当前 Pawn 时生效。
- 运行中生成 HUD 时，`BeginPlay` 早于 Controller 的 HUD 指针赋值；`ClientSetHUD` 完成后补同步，开局前生成的 HUD 仍由自身创建 Widget 后通知就绪。
- 死亡播放当前骨架的 `AM_Block_Death`，经 AnimGraph 最终 DefaultSlot 覆盖持枪姿势并保持末帧；空中保留重力，落地后停用碰撞，按动画时间播放尘土和撞击声。本地隐藏准星、镜头拉远看身体，重生前淡出、新 Pawn 接管后淡入；比赛结束和 Controller 销毁时清理淡出计时。
