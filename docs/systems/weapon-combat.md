# 武器与战斗

UE 5.9 Dedicated Server。每条命有两个槽位，备弹无限。拥有者预测每次开火的本地表现和 HUD，服务器决定是否扣弹、命中及伤害。

## 状态归属

| 对象 | 数据和生命周期 |
| --- | --- |
| [WeaponDataAsset](../../Source/ShooterGame/Public/Weapon/WeaponDataAsset.h) | 同类武器共享容量、间隔、换弹时长和表现配置。 |
| [WeaponInstance](../../Source/ShooterGame/Private/Weapon/ShooterWeaponInstance.cpp) | 每个实例独立保存 ItemId、定义、弹量和弹匣版本。下一次允许开火的时间只保存在服务器，松键、换弹、切回都不会重置。 |
| [Inventory](../../Source/ShooterGame/Private/Components/ShooterInventoryComponent.cpp) | 挂在 PlayerState 上，按 Pawn 创建、注销整套配装。列表和实例按 `COND_OwnerOnly` 复制。 |
| [Equipment](../../Source/ShooterGame/Private/Components/ShooterWeaponEquipmentComponent.cpp) | 挂在 Pawn 上，管理装备、外观与能力授予。当前 ItemId 和装备能力句柄仅复制给拥有者，外观向相关客户端复制。 |
| [Combat](../../Source/ShooterGame/Private/Components/ShooterCombatComponent.cpp) | 检查比赛和死亡状态，从 ASC 标签读取开火与瞄准，复制换弹起点、时长和序号供动画追帧。 |

## 一次按住与逐发确认

1. [ASC](../../Source/ShooterGame/Private/AbilitySystem/ShooterAbilitySystemComponent.cpp) 按输入标签激活 [Fire](../../Source/ShooterGame/Private/AbilitySystem/Abilities/GA_FireWeapon.cpp)。松键或打开菜单时，`WaitInputRelease` 按 Spec 和激活 Key 结束本次按住。只有拥有者用 `WaitDelay` 安排下一发。
2. 每次预测都生成[请求](../../Source/ShooterGame/Public/AbilitySystem/ShooterShot.h)。ItemId 标识实例，SpecHandle 标识本次授予，PredictionKey 标识本次按住，ShotId 在一次授予内跨按压递增。拥有者先记录待确认请求，更新弹量显示并播放本地表现。
3. 激活、逐发请求、释放在同一 ASC 上可靠有序传输。服务器过滤重复请求，核对当前装备、激活、弹量、动作和射速。在 GAS 提交后重新检查归属，由 Inventory 请求实例一次性扣弹并推进射速期限。过早重按会结束这次激活，同次连发提前到达只拒绝该发。可靠传输简化确认，丢包重传可能推迟后续请求。
4. 只有接受后才从服务器视点做 Hitscan。枪口 Cue 通过激活 Key 跳过拥有者的回播，撞墙与伤害由服务器单独处理。命中角色通过 GE 和 [AttributeSet](../../Source/ShooterGame/Private/AbilitySystem/Attributes/CombatAttributeSet.cpp) 结算。已经播放的瞬时声光无法撤回。
5. 权威快照包含已处理到的 ShotId、结果、弹量和版本。拥有者移除已裁决请求，用快照弹量减去剩余待确认数，最低为零。松键后继续接收回执。没有待确认请求时，[HUD](../../Source/ShooterGame/Private/HUD/ShooterAmmoWidget.cpp) 使用版本更新或相同的实例值，避免旧回执覆盖换弹结果。客户端不写权威弹量。

## 换弹、瞄准与切换

[装备动作](../../Source/ShooterGame/Private/AbilitySystem/Abilities/GA_WeaponAction.cpp) 由服务器授予。Fire、Aim 和 Reload 的 SourceObject 是当前实例，Switch 按 Pawn 授予一次。

- Aim 本地预测，激活期间持有瞄准标签。可同时开火，松键、冲刺、换弹或切换会退出瞄准。
- Reload 由服务器计时，满匣不启动。启动时取消 Fire 和 Aim，松键不取消。到期复核当前授予与换弹序号后补满。
- 1、2 键选择槽位。服务器先校验目标，再失效旧绑定、取消动作并撤销旧句柄。切回同一实例会获得新句柄，需要重新按键。旧回执不能修改新授予。
- [死亡与重生](pawn-lifecycle.md) 时按旧 Pawn 清理配装，新 Pawn 获得新实例。[比赛结算](match-lifecycle.md) 取消进行中的动作并阻止新提交。
