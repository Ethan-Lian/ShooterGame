# 联机流程

## 分工

| 类 | 职责 |
| --- | --- |
| MultiplayerSessionsSubsystem | Create / Join / Destroy / Update、OSS Delegate、连接地址 |
| MultiplayerSessionFlowSubsystem | 流程阶段、旅行、加入许可、失败恢复 |
| MultiplayerGameSession | 服务器登录检查，保留父类容量校验 |
| MultiplayerSessionUIManagerSubsystem | Widget 生命周期、输入模式和鼠标 |

子系统由 GameInstance 持有，跨地图存在。Widget 只发命令、显示状态，不持有在线请求。
当前只处理一个本地玩家，使用 OnlineSubsystemSteam。配置见 [DefaultGame.ini](../../Config/DefaultGame.ini)：MultiplayerSessionSettings 管地图与 UI，GameSession.MaxPlayers 管项目人数上限（默认 4）；HostGame 容量为 0 时使用上限，显式容量须为 1–上限。所选容量写入 OSS，服务器 InitOptions 读取它设置实际 MaxPlayers，比赛检查沿用服务器容量；无 Session 的直接 PIE 沿用引擎配置。

## 建房与加入

```text
HostGame → CreateSession → ServerTravel 到 Lobby
接受邀请 → JoinSession → 解析地址 → ClientTravel → 确认真实本地 Controller 就绪
```

只有主菜单空闲且无现有 Session 或连接时接受邀请；已在房间、忙碌或清理失败时提示先完成当前操作，不缓存、不排队、不自动切房。对局内提示自动消失，不切换输入焦点。
邀请按钮只调用 Flow.InviteFriends，由 Flow 检查大厅房主、加入许可和空位，再交 Sessions 打开 Steam 面板；Sessions 不查询 Flow。大厅席位来自 GameState.PlayerArray，容量经 Flow 查询 OSS；邀请发送不表示加入，满员只禁止邀请，仍可开始。

## 开始与关闭加入

```text
StartHostedGame → 关闭服务器登录许可 → StartingGame
  → UpdateSession 关闭加入和邀请 → 成功后 Seamless ServerTravel 到 Gameplay
```

- LobbyGameMode 和 ShooterGameMode 共用 MultiplayerGameSession；PreLogin 与最终 Login 都经 ApproveLogin 检查许可。
- 原成员指已完成服务器登录的玩家，通过 HandleSeamlessTravelPlayer 旅行；旧邀请和仅进入 Steam Lobby 不算。
- 许可跨地图保留，比赛、结算、重开都不开放新登录；退出后重新连接也按新登录拒绝。
- 只有新 HostGame 创建 Session 成功才重新开放；Update 或 Travel 失败进入清理，迟到回调不能继续旅行。

## 请求与恢复

- bool 返回值只表示受理，完成可能在返回前同步发生；结果看完成回调或 OnStateChanged。
- 底层拒绝的请求不广播完成，受理后只完成一次。先记录 operation id 与 Interface / Handle，完成广播前释放自己的绑定。
- 忙碌时拒绝新操作，不排队；失败统一进入 Recovering，延迟到已有 OSS 操作结束再清理，不额外加自定义超时。
- Leave 和失败恢复都先关闭加入，Destroy 本地 Session，再回 Menu 断开连接；成功后 Idle。
- Destroy 失败仍回菜单，保持 CleanupFailed，阻止建房/加入；再次 Leave 重试，回菜单失败不循环旅行。
- 客户端掉线不关闭房主房间。Network / Travel failure 按 GameInstance 和相关 NetDriver 过滤，延迟到引擎默认处理后恢复。
- Deinitialize 解绑自己持有的 OSS、引擎、LocalPlayer 和 Ticker 回调，不再推进流程。

## 代码入口

- [MultiplayerSessionFlowSubsystem.cpp](../../Plugins/MultiplayerSession/Source/MultiplayerSession/Private/MultiplayerSessionFlowSubsystem.cpp)：流程和旅行。
- [MultiplayerSessionsSubsystem.cpp](../../Plugins/MultiplayerSession/Source/MultiplayerSession/Private/MultiplayerSessionsSubsystem.cpp)：在线操作。
- [MultiplayerGameSession.cpp](../../Plugins/MultiplayerSession/Source/MultiplayerSession/Private/MultiplayerGameSession.cpp)：服务器准入。

## 踩坑/变更

- 删除自定义好友缓存、好友行与切房确认链；大厅保留横向成员席位、邀请、开始和离开，按实际玩家列表刷新。主菜单使用靶场背景与居中白色文字操作，空闲时仅显示创建房间和退出，忙碌、错误与清理重试按状态显示；大厅使用夜景背景、独立装饰头像和实时 UMG，不显示顶部标题、人数和常驻 Steam 提示。
- 设置菜单退出到桌面由 Flow 先保存退出意图、沿用 DestroySession，再退出进程；不借用返回菜单旅行，详见 [游戏设置](game-settings.md)。
- 地图加载或 Join 回调不代表连接完成；首次客户端 Controller 可能是临时对象，要与 ServerConnection 的 Controller 一致。
- PIE 直接启动的房主世界走复制而非 LoadMap，用 WorldInitializedActors 补齐大厅初始化；客户端隐藏整个邀请操作组，避免残留装饰边框。
- Steam 可同步完成再返回 false，补报失败前检查 operation id；关闭加入还须检查最终登录，Standalone 菜单本地登录单独放行。
- 邀请命令统一经过 Flow，容量统一取所选 Session；Flow 用 Recovering 表示恢复，PendingTravel 与 LeaveContext 分别持有旅行目标和退出结果，SetState 集中维护其有效范围；状态广播后检查 revision，失效调用不再提交 OSS 请求或旅行。
