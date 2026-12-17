# 联机与会话

比赛只运行在 Dedicated Server（DS）上。Steam Lobby 用于好友邀请。所有玩家共享一台预先启动的 DS，创建 Steam 会话不会分配独立房间或预留席位。

## 连接配置

- DS 默认加载 [GameLevel](../../Config/DefaultEngine.ini)。本地可用 PIE 的 `Play As Client` 和两个客户端验证比赛。构建 [ShooterGameServer](../../Source/ShooterGameServer.Target.cs) 需要支持 Server Target 的引擎。
- 主菜单使用 [DedicatedServerAddress](../../Config/DefaultGame.ini)，默认 `127.0.0.1:7777` 仅供本机使用。跨机器联机时，所有客户端应配置同一个可达的 `IPv4:端口`。
- 游戏连接走 IpNetDriver。未使用 Steam 时，主菜单直接连接 DS，无法发送 Steam 邀请。

## 从邀请到开局

1. 主菜单连接时，[SessionsSubsystem](../../Plugins/MultiplayerSession/Source/MultiplayerSession/Private/MultiplayerSessionsSubsystem.cpp) 创建私有 Steam Lobby。创建成功后，[FlowSubsystem](../../Plugins/MultiplayerSession/Source/MultiplayerSession/Private/MultiplayerSessionFlowSubsystem.cpp) 用本地配置的地址执行 `ClientTravel`。
2. DS 等待开局时，玩家可打开 Steam 好友邀请面板。好友在主菜单接受邀请，客户端核对项目和专服地址，加入同一 Steam Lobby 后直连 DS。
3. [GameSession](../../Plugins/MultiplayerSession/Source/MultiplayerSession/Private/MultiplayerGameSession.cpp) 只在 DS 等待开局且未切图时接受多人登录。[GameMode](match-lifecycle.md) 满足开局条件后自动开始，客户端收起邀请面板。
4. 玩家离开只清理自己的连接和在线会话。清理失败进入 `CleanupFailed`，重试成功后才能再次加入。
