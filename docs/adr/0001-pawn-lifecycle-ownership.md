# ADR-0001：PlayerState 持有长期状态，PawnExtension 管绑定

已采纳 · 2026-08-10

## 背景

Pawn 死亡后会被销毁并重新生成。如果初始化分散在 Character 的多个回调里，容易重复绑定，或在清理旧 Pawn 时误清新 Pawn 的状态。

## 决策

- `AShooterPlayerState` 持有 ASC、AttributeSet 和 Inventory；当前 Pawn 作为 ASC Avatar。
- `UShooterPawnExtensionComponent` 统一编排 Pawn 的初始化和解绑，不持有这些数据，也不决定重生规则。

## 代价

长期状态和当前身体的绑定要分开清理；初始化和解绑可能被多次调用，不能因此重复绑定或误清状态。后续若要让 Ability 跨 Avatar 保留，需要另定规则。

运行流程见 [Pawn 生命周期](../systems/pawn-lifecycle.md)。
