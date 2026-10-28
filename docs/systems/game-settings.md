# 游戏设置

对局内按 Esc 打开设置，再按 Esc 返回，不显示关闭按钮。首次进入本局显示 8 秒入口提示。

## 灵敏度

- 单一倍率滑条范围 0.10×–3.00×，默认 1.00× 沿用当前 Character 的横纵基础比例。
- 拖动即时生效；拖动结束、关闭菜单、HUD 销毁及退出前保存。
- `UShooterLocalSettings` 在 `GameUserSettings.ini` 的独立类 section 保存本机偏好，不复制，不改已有画质配置。
- `Character.Look` 只对玩家视角输入乘倍率；LookSway 保留原始输入，开火后坐力不乘此倍率。
- 设置不属于 Pawn，死亡重生、同地图重开和重启游戏后保留。

## 菜单与输入

- ShooterHUD 持有原生 UMG 设置面板，统一切换输入模式、鼠标和自己添加的移动/转向屏蔽。
- 打开菜单走普通释放路径停止开火、瞄准和疾跑，清移动与跳跃/蹲伏输入并 FlushPressedKeys；不暂停联机比赛，也不取消已经开始的换弹。
- Controller 对菜单期间的 Gameplay 输入不转发；重生换 Pawn 不改变菜单状态。
- 结算首次到来优先关闭设置、保存并撤销菜单自己的屏蔽，再由结算持有输入；结算界面仍可按 Esc 重开设置以退出，关闭时恢复结算焦点，不恢复战斗。LeavingMap 不再打开设置。
- 旧 HUD 销毁只清自己的状态，不设置下一 World 的输入模式。

## 退出到桌面

- 面板发送 `MultiplayerSessionFlowSubsystem.QuitToDesktop`，Widget 不处理 OSS 回调。
- Flow 先记录退出意图，再沿用关闭加入和 DestroySession 清理；回调完成后退出进程，不先旅行回主菜单。清理失败仍执行退出。
- 清理期间阻止重复退出和关闭菜单；房主面板注明退出会结束其他人的当前对局。
- 房间操作繁忙时拒绝请求，面板提示稍后重试。

## 踩坑/变更

- 菜单释放开火必须走 StopFireInput 的服务器请求，不能复用仅面向结算的 ClearMatchInput。
- Esc 打开走 UE 5.8 的 Controller.InputKey(FInputKeyEventArgs)，关闭由 Widget 的 PreviewKeyDown 消费，避免子控件取得焦点后失效。
