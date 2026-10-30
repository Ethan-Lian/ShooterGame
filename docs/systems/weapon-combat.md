# 武器与战斗

当前只有一把固定 Hitscan 武器 `DA_Weapon_AK47`，没有拾取、切枪、丢弃或掉落。

## 数据与表现

- Inventory 条目保存 ItemId、WeaponDefinition 和弹匣弹药，只有服务器修改，OwnerOnly 复制。
- Equipment 用 ItemId 查询条目，负责武器 Actor 的生成、附着和销毁；Actor 只保存武器定义和表现，不存弹药。
- Pawn GameplayReady 且存活时，服务器授予并装备默认武器；重复刷新沿用已有条目和 Actor。
- 死亡删除条目并销毁武器，不生成掉落；新 Pawn 重新授予默认弹药。
- `UShooterFirstPersonPresentationComponent` 驱动本地相机、双臂/武器可见性、瞄准、摇摆、回弹和确认后的开火/换弹表现；Character 保留原 Blueprint 子对象与配置字段。
- 第三人称 `ABP_Player` 固定使用持枪状态机，不含空手或 Aim 状态；右键开镜及第一人称瞄准动画保留。
- 实际开火 Cue 经 `UShooterFirstPersonPresentationComponent::PlayConfirmedFire` 驱动本地准星放大，连射叠加到上限后平滑回收；不改变射线精度，换 Pawn 和结算时重置。
- GameMode 在死亡消息中解析攻击者及被击杀玩家昵称，通过攻击者 PlayerController 的 Client RPC 播放本地 2D 击杀音和底部红色“你已击杀了××”；自杀和无玩家攻击者不触发。音效在 `BP_ShooterHUD.KillConfirmSound` 配置。

## 开火与换弹

```text
输入 → Controller → Combat → ASC → GA_FireWeapon（ServerOnly）
  → 校验当前装备和战斗状态 → Inventory 扣一发
  → 相机射线确定瞄点 → 枪口射线判断实际命中
  → Damage GE → DamageExecutionCalculation → Health
```

开火和换弹在服务器执行，没有客户端预测。射线按 Object Type 查询 WorldStatic、WorldDynamic 和 Pawn。

Combat 从当前武器 `AmmoConfig.ReloadDurationSeconds` 取权威时长并持有 Timer；完成后 Inventory 补满弹匣，备弹无限。动画按该时长同步，不决定补弹。每发射击及换弹开始/完成都检查 [比赛动作许可](match-lifecycle.md)。
死亡后的事件链见 [Pawn 生命周期](pawn-lifecycle.md)。

## 代码入口

- [ShooterInventoryComponent.cpp](../../Source/ShooterGame/Private/Components/ShooterInventoryComponent.cpp)：条目和弹药。
- [ShooterWeaponEquipmentComponent.cpp](../../Source/ShooterGame/Private/Components/ShooterWeaponEquipmentComponent.cpp)：装备和复制后的附着。
- [ShooterCombatComponent.cpp](../../Source/ShooterGame/Private/Components/ShooterCombatComponent.cpp)：战斗请求和换弹。
- [ShooterFirstPersonPresentationComponent.cpp](../../Source/ShooterGame/Private/Components/ShooterFirstPersonPresentationComponent.cpp)：第一人称视图、后坐力及动画。
- [GA_FireWeapon.cpp](../../Source/ShooterGame/Private/AbilitySystem/Abilities/GA_FireWeapon.cpp)：连续开火、射线和伤害。

## 踩坑/变更

- 疾跑方向 RPC 仅在输入跨过前向疾跑锥边界时发送，持续同方向或锥内切换不重复同步；按下/松开仍可靠发送并携带最新方向，本地逐帧检查保留。
- 本地与服务器开火输入都会清除疾跑请求；按住开火时拒绝再次疾跑，松开后需重新按 Sprint。开火 Ability 同时取消并阻止 Sprint Ability。
- 每发确认开火增加可配置的镜头上抬与枪身回弹，开镜幅度较小；镜头累计改变瞄准方向并允许压枪，枪身平滑回位，镜头不自动拉回开火前方向。
- 击杀提示保留 3 秒、末尾 0.4 秒淡出，最多并列显示最近 3 条；换 Pawn、结算时清空。已移除头顶昵称显示，击杀提示仍保留被击杀玩家昵称；击杀音来源及双作者署名位于 `assets/Audio/Combat/KillConfirm/ATTRIBUTION.txt`。
- 场景弹着通过射手 ASC 的 Damage.Hit Cue 广播，独立配置 SurfaceImpact 特效与空间音效；角色受击沿用 Damage GE 的 Cue。服务器确认对存活目标应用伤害后通知射手播放短暂命中标记与命中音。
- 本地受伤反馈订阅当前 Pawn 的 HealthComponent，只在血量下降时播放边缘红色渐隐与受伤音；换 Pawn、结算与 HUD 销毁时解绑或重置。HUD 采用透明底、统一字体及青橙状态色，血量位于左下。
- 第一人称离地时屏蔽移动和疾跑动画状态，使用静止架枪分支，落地后恢复；角色实际疾跑状态与移动效果不变。
- 枪口火花关闭烟雾，第三人称 `User.Global Scale` 为 0.16、第一人称为 0.08；Niagara 沿 +X 发射，第三人称 Cue 以 Pitch +90° 对齐已按 +Z 校准的 Muzzle Socket，第一人称朝向和可见性设置独立保留。
- 第三人称移动按实际水平速度和角色朝向计算方向，站立/蹲走共用步态同步组；Blend Space 样本变化后必须重建插值数据并保存。
- 普通前进沿用端枪 Walk/Jog，侧移和后退保留方向动作；疾跑单独混合前倾 Sprint，播放 0.85 倍，切换 0.16 秒；角色移速不变。
- 移动动画的 `AN_Footstep` 调用 `BP_PlayerCharacter.PlayFootstep`：仅身体 Mesh 在地面移动且存活时播放，客户端本地随机选择 LightCloth 四个变体；蹲走减弱、疾跑增强，使用空间衰减，不逐步广播 RPC。
- 第三人称非疾跑持枪将双侧 clavicle 在 Component Space 抬高 5 cm，再执行左手 FABRIK；疾跑时平滑撤去抬高，武器继续跟随右手附着。
- 第三人称 Locomotion 输出后，以双侧 clavicle 为根叠加稳定持枪姿势，使用 Mesh Space Rotation Blend 保持枪口接近水平；移动、疾跑和跳跃继续驱动躯干与下肢，避免疾跑摆臂将枪带离身体。
- 第三人称武器相对附着沿武器局部 Z 下调 2.5 cm，LeftHandGrip 沿同轴上调 2.5 cm，校准握把和护木与双手的对位；第一人称资源不受影响。
- AK47 规则换弹时长沿用 3.133 秒；开始时间与时长一同复制，表现等 Pawn 与装备就绪、Mesh Tick 启用后按当前进度播放，过期时不补播。缺动画资源仍按规则完成补弹。
- 第一人称换弹 Montage 的 `ReloadAudio` Notify 轨在 0.433 秒播放退匣声、1.867 秒播放插匣声，声音随动画触发。音频位于 `Sound/Weapons/AK47/Reload`，来源及授权保存在 `assets/Audio/Weapons/AK47/Reload/ATTRIBUTION.txt`。
- 跳跃拆分起跳、空中循环和落地，以 CharacterMovement 的离地/落地状态转移；移动蹲起直接混合站立与蹲走，状态机后接 Inertialization 处理转场中断。
- 武器定义、装备指针和 Inventory 复制到达顺序不固定，依赖齐了再刷新附着。
- 客户端解绑只清本地表现，不能清掉服务器复制的装备指针和 ItemId。
- `FinishSpawning` 会执行 Gameplay 回调，调用前先记录装备归属，返回后再确认仍是本次装备。
- 开火准星沿用服务器确认后的 Cue；击杀音通知在重生请求前发送，避免零延迟重生先销毁 Pawn。
