# 答辩速查与现场演示说明

> 用途：准备课程设计答辩时的自述提纲、常见提问参考答案、现场小修改练习。对应源码版本见 Git 提交记录。

## 1. 三分钟项目自述提纲

1. **选题与目标**：题库第 2 题“室内环境监测与智能调节”。多房间（客厅/主卧/书房/厨房）温湿度、光照、CO₂ 监测；阈值配置；风扇/灯光/加湿器控制与反馈；告警、自动策略、历史与日志。
2. **技术选型**：Qt 6.11.2 Widgets + Qt Network（QTcpServer/QTcpSocket）+ Qt SQL（SQLite/WAL）+ Qt Charts + QThread 工作线程 + QTimer；无第三方库。
3. **演示主线**：先启动 `EnvGuard.exe`，再启动 `EnvSim.exe` → 4 个节点上线 → 客厅/书房温度 ≥28℃ 自动开风扇 2 档 → 温度 ≤27.2℃（上限−0.8℃）自动关风扇（告警在 27.5℃ 以下先行恢复） → 主卧自动补光 80%、加湿器在 40%~45% 回差带启停 → 厨房约 35~40 秒后 CO₂ 升高触发告警。
4. **亮点**：
   - 通信链路完整：hello 注册、字段/范围校验、seq 去重、ack 匹配、3 秒超时、断线/心跳超时离线、断线重连；
   - 规则可单测：`RuleEngine` 纯逻辑，26 项单元测试覆盖回差、升级、冷却与策略；
   - 线程边界清晰：Engine 独占 SQLite 并在工作线程跑规则与导出；
   - 界面与证据：自绘仪表、Qt Charts 曲线、Model/View 表格、通信日志原文，12 张真实截图 + 39 项 E2E 断言。

## 2. 高频提问与参考答案

| 问题 | 回答要点（对应代码） |
|------|----------------------|
| 为什么用工作线程？哪些操作会阻塞 UI？ | SQLite 写入/查询、CSV 导出随数据量增长会变慢。`Engine` 通过 `moveToThread` 运行在 `envguard-engine` 线程，所有写库/查询/导出都在该线程；界面线程只做微秒级 JSON 解析、状态拷贝与绘制。见 `MainWindow::buildConnections()`、`Engine`。 |
| 线程间怎么通信？为什么不用锁？ | 全部用 `Qt::QueuedConnection` 信号槽传值；自定义结构体 `TelemetrySample/CommandResult/ThresholdRow/QVector<T>` 在 `main.cpp` 用 `qRegisterMetaType` 注册。SQLite 连接只在工作线程创建和使用，没有共享连接。 |
| 怎么防止重复报文/非法报文？ | `DeviceManager::handleLine → handleTelemetry`：先校验 `data` 四个字段类型与合理范围，再校验 `seq` 为正整数，最后 `seq <= m_lastSeq` 判重；非法回复 `error(BAD_MESSAGE)` 并记日志，累计 5 条异常断开连接；`hello` 时 `m_lastSeq.remove(deviceId)`，重连后序号从 1 开始不会被误判。 |
| 命令超时怎么实现？断线时正在等待 ack 的命令怎么办？ | `sendCommand` 为每条命令创建单次 `QTimer(3000ms)` 存入 `m_pending[seq]`；`ack` 到达时 `finishPending` 停止定时器、按 `ref_seq` 完成并计算 `now - sentMs`；超时槽 `onPendingTimeout` 记 `timeout`；`onDisconnected` 调 `failPendingForDevice` 把该设备所有待应答命令置 `failed`。 |
| 告警回差怎么算？为什么需要？ | `RuleEngine::evaluateAlarms`：上升越限才触发；已触发后需回到“阈值内侧”才恢复（温度 0.5℃、湿度 5%、光照 30 lux、CO₂ 50 ppm）；例如高温 28℃ 触发，降到 27.5℃ 以下才恢复，避免数值在阈值附近抖动导致反复告警。严重等级：如温度 ≥ 上限+3℃、CO₂ ≥ 上限+300 ppm 升为 critical，回落后可降级。 |
| 自动调节策略的输入输出？ | `RuleEngine::evaluateAuto(sample, th, masterOn, nowMs)` 返回 `QVector<CommandProposal>`。温度：≥上限+2℃→3 档、≥上限→2 档、≤上限−0.8℃→0 档，回差带保持；光照 < 下限且未开灯/亮度<80 → `set_light{on:true,brightness:80}`（不自动关灯）；湿度 ≤ 下限开加湿、≥ 下限+5% 关加湿。冷却 2 秒：`m_lastAutoMs[deviceId]`，只在产生建议后更新。 |
| 为什么光照不自动关灯？ | 灯光本身抬高照度，若按“照度恢复就关灯”会形成开→关→开振荡。策略改为只自动补光，切回手动或关闭自动后由用户/手动控制关灯。单测 `autoPolicyLight` 固定了该行为。 |
| 自动调节和手动控制如何互斥？ | 有效自动 = 全局总开关 `auto_master` && 该房间 `thresholds.auto_enabled`。有效自动时 `RoomPage` 禁用风扇/灯光/加湿控件并显示橙色锁定横幅，`trigger*` 内也会再次检查 `effectiveAuto()`；关闭总开关或房间自动后控件恢复可用。 |
| 阈值修改怎么保证合法并生效？ | `ThresholdModel::setData` 校验数字并用 `Protocol::validateThresholds` 检查取值范围与 `low < high`（如温度下限至少比上限低 1℃），非法时 `emit editRejected` 并返回 false，不改模型也不写库；合法则发 `thresholdEdited` → 主线程 `onThresholdEdited` → 队列调用 `Engine::updateThreshold` 写库、更新缓存、重置自动冷却并广播 `thresholdsLoaded`。 |
| 界面里哪些地方用了 Model/View？ | `ThresholdModel`（可编辑 + Delegate SpinBox）、`AlarmModel`、`TelemetryModel`、`CommandsModel`、`CommLogModel` + `CommFilterProxy`（方向/类型筛选）；徽章用 `BadgeDelegate` 自绘。 |
| 数据怎么持久化？重启后遗留状态怎么处理？ | `Engine::initialize` 建六张表（devices/telemetry/thresholds/alarms/commands/settings），WAL 模式。启动时把上次未恢复告警归档为 `resolved`（消息追加“启动时归档”）、`pending` 指令置 `timeout`（服务重启），阈值与总开关保留；集成测试 `restartRecovery` 验证。 |
| 怎么证明不是界面里直接写随机数？ | 所有数值来自 EnvSim 经 TCP 上报；通信日志页显示原始 JSON，截图 `08_comm_log_command.png` 可见 command seq=119 → ack ref_seq=119，文件日志 `docs/test-logs/e2e_app_runtime.log` 记录异常/告警/命令收发；数据库 telemetry/commands 表可核对；E2E 用独立假设备脚本驱动真实客户端。 |
| 告警恢复与自动关风扇的回差为什么数值不一样？ | 两者目的不同：告警恢复（如温度上限 28℃ 降到 27.5℃ 以下恢复）为了消除告警抖动；风扇关断设在 ≤27.2℃（上限−0.8℃）为了让执行器多工作一会儿把温度压稳，避免刚恢复告警又立即触发下一轮降温。 |
| GitHub 仓库地址？ | https://github.com/TOR1SE/EnvGuard （公开仓库，含完整提交历史；源码 zip 同时保留 `.git` 目录） |
| 如果老师现场要求“加一个设备字段/加一种命令”怎么做？ | 见第 3 节现场修改练习。 |

## 3. 现场小修改练习（答辩常考）

1. **增加一个执行器/命令**（例如蜂鸣器 `set_buzzer{on}`）：
   - `src/core/types.h`：`ActuatorState` 加 `bool buzzerOn = false;`；
   - `src/core/protocol.cpp`：`actuatorsToJson/actuatorsFromJson` 增加 `buzzer`；`applyCommand` 增加 `set_buzzer` 分支校验 `on` 为布尔并给出 message；`actuatorSummary` 可加文字；
   - `simulator/simdevice.cpp`：`handleCommand` 已走统一的 `Protocol::applyCommand`，无需大改；
   - `src/core/ruleengine.cpp`：`evaluateAuto` 可按条件生成 `set_buzzer` 建议；`tests/tst_core.cpp` 补用例。
2. **修改阈值默认值**：`src/core/types.h` 的 `ThresholdRow` 默认值（如 `tempHigh=28.0`）与 `Engine::initialize` 种子逻辑；已存在的库需删除 `data/envmon.db` 或直接界面修改阈值。
3. **调整命令超时/离线判定/上报周期**：`src/core/protocol.h` 的 `kCommandTimeoutMs`、`kOfflineTimeoutMs`、`kHeartbeatMs`；模拟器 `--period`。
4. **修改冷却时间或回差**：`src/core/ruleengine.h` 的 `kAutoCooldownMs`、`kFanOffBand`、`kHumOnBand`，以及 `ruleengine.cpp` 中各告警回差常量与 `tests/tst_core.cpp` 对应断言。
5. **改变补光亮度**：`ruleengine.cpp` 中 `brightness` 80 的两处（条件 `< 80` 与参数 80），同步修改界面/单测断言。
6. **加一个页面或图表指标**：可复制 `MetricChart` 的用法，在 `RoomPage::setChartMetric` 支持新的 metric key；页面加入 `MainWindow` 的 `m_stack` 与 `kNavNames/kPageTitles` 数组即可。

## 4. 演示前检查清单

- [ ] 关闭旧的 `EnvGuard.exe` / `EnvSim.exe` 进程（或换端口：`--port 9530`）。
- [ ] 双击 `可执行程序/EnvGuard.exe`，确认侧栏显示“0.0.0.0 : 9527”“SQLite 已就绪”。
- [ ] 双击 `可执行程序/EnvSim.exe`，等待 2 秒后顶部显示“设备在线 4 / 4”，总览出现数据与告警。
- [ ] 等待约 35~50 秒可看到厨房 CO₂ 告警和风扇自动启停过程，便于展示闭环。
- [ ] 演示手动控制：房间监控 → 客厅 → 关闭“本房间自动调节” → 点“3 档”→ 绿色反馈含耗时 → 再打开自动。
- [ ] 演示阈值：阈值与策略页双击“温度上限”改为 29.0（保存提示），再改回 28.0。
- [ ] 演示异常：直接关闭 EnvSim 窗口，几秒内设备离线、按钮禁用；重启 EnvSim 自动重连上线。
- [ ] 如老师要求，展示 `logs/envmon.log`、`data/envmon.db` 与 `docs/test-logs/` 中的测试输出。
