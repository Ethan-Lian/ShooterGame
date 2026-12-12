# 武器与战斗

当前支持单把默认武器、无限备弹和服务器权威 Hitscan。客户端发送输入，服务器处理弹量、命中与伤害。

## 状态归属

| 对象 | 保存什么 | 谁能看到 |
| --- | --- | --- |
| [WeaponDataAsset](../../Source/ShooterGame/Public/Weapon/WeaponDataAsset.h) | 同类武器共享的容量、间隔、换弹时长和表现配置 | 引用该资产的对象 |
| [WeaponInstance](../../Source/ShooterGame/Private/Weapon/ShooterWeaponInstance.cpp) | 单个实例的 ItemId、定义引用、当前弹量 | 服务器和拥有者 |
| [Inventory](../../Source/ShooterGame/Private/Components/ShooterInventoryComponent.cpp) | PlayerState 上的实例列表，负责创建、权限检查、子对象注册和移除 | 列表和子对象均按 `COND_OwnerOnly` 复制 |
| [Equipment](../../Source/ShooterGame/Private/Components/ShooterWeaponEquipmentComponent.cpp) | Pawn 当前装备的 ItemId 和外观 Actor | ItemId 仅复制给拥有者，外观向相关客户端复制 |

## 执行路径

1. **装备**　Pawn 就绪且存活时，服务器创建默认实例并生成外观。赛前可装备，主动动作受[比赛许可](match-lifecycle.md)限制。
2. **开火**　[Combat](../../Source/ShooterGame/Private/Components/ShooterCombatComponent.cpp) 收到启停 RPC，服务器通过 ASC 激活或取消 [GA_FireWeapon](../../Source/ShooterGame/Private/AbilitySystem/Abilities/GA_FireWeapon.cpp)。Fire 由 PlayerState 授予，当前仍要求外观 Actor 有效且定义匹配。
3. **结算**　GA 提交后复核 Pawn 与装备。Inventory 按 ItemId 请求实例扣弹，成功后从服务器视点做一次射线检测。打空也扣弹，枪口仅用于表现。角色伤害通过 GE 和 [AttributeSet](../../Source/ShooterGame/Private/AbilitySystem/Attributes/CombatAttributeSet.cpp) 结算。
4. **连发与换弹**　`WaitDelay` 安排同次激活中的下一发，尚无跨激活时间限制。换弹由 Combat 在服务器计时，到期复核当前装备后补满，动画只跟随进度。
5. **死亡**　服务器移除当前外观和实例。[重生](pawn-lifecycle.md)后重新授予默认装备。

[弹量 HUD](../../Source/ShooterGame/Private/HUD/ShooterAmmoWidget.cpp) 每帧通过 Equipment 读取当前实例。装备标识与实例可能先后到达，依赖未就绪时隐藏弹量面板。
