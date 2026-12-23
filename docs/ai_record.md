# AI 辅助开发记录与代码审查

> 本文件用于报告第四章“AI Coding 工具使用记录”的素材归档。开发过程允许使用 AI 编程工具，所有代码均经过编译、运行、测试验证，关键问题均保留了定位过程与修改结果。

## 1. 使用的 AI 工具

| 工具 | 版本 / 平台 | 使用环节与用途 | 审查 / 验证方式 |
|------|-------------|----------------|-----------------|
| WorkBuddy（模型 DeepSeek-V4.1-Flash） | 桌面端 AI Coding 助手 | 需求拆解与功能清单整理；Qt 工程骨架与 CMake 配置；协议与规则引擎、模拟器、数据引擎、界面页面代码初稿；测试脚本与文档初稿 | 逐层编译（`-Wall` 无错误）；运行 `tst_core` 26 项、`tst_integration`、`tools/e2e_test.py` 39 项；真实启动客户端+模拟器观察日志、数据库与 12 张界面截图；对 AI 生成代码逐项修正后提交 Git |

AI 没有替代的部分：环境确认（Qt 6.11.2 MinGW、CMake/Ninja 路径）、真实运行与交互验证、截图取证、问题复现与回归测试。

## 2. 关键 Prompt（摘要）

| 序号 | Prompt / 任务描述 | AI 输出摘要 | 采纳与修改 |
|------|-------------------|-------------|------------|
| 1 | 根据课程设计任务书和题库第 2 题“室内环境监测与智能调节”，给出满足“至少 3 类 Qt 模块 + 可验证通信链路”的功能边界与模块划分 | 建议采用 TCP NDJSON 协议、独立模拟器、工作线程 Engine、三层架构（通信/数据/界面），列出告警回差、自动策略与 6 个页面 | 采纳整体架构；将湿度阈值从“高湿联动”收敛为“低湿加湿 + 高湿仅告警”，补光策略改为“只自动开不自动关”，避免振荡（见问题 4） |
| 2 | 设计设备与 Qt 端 JSON 报文格式，要求覆盖注册、遥测、心跳、命令、应答和异常 | 给出 `hello/telemetry/heartbeat/ack/command/error` 六类报文及字段，`seq/ref_seq` 关联命令与应答 | 采纳；补充 `seq` 去重规则、参数校验（整型/范围）与 64KB 单行上限；整理为 `docs/protocol.md` |
| 3 | 实现浅色主题的 Qt Widgets 页面：总览仪表盘 + 多房间曲线 + 房间卡片，房间页含控制与反馈，Model/View 表格等 | 生成 QSS、自绘 `GaugeWidget/SwitchButton/RoomCard`、Qt Charts 面积图与折线图、各页面与模型代码 | 采纳后按实际运行截图迭代：修复锁定提示与标题重叠、图例顺序、类型列换行、提示气泡遮挡等问题（见问题 5、6） |
| 4 | 为项目设计覆盖正常/异常/超时/断线的测试，并输出可核验证据 | 给出 `tst_core` 单元测试用例、`tst_integration` 集成测试与 Python 假设备 E2E 脚本 | 采纳并实际运行；根据失败结果修正了日志缺失、重复报文用例字段越界、测试中文字符串编码问题（见问题 7、8） |

## 3. 问题分析与修复记录（真实开发过程）

### 问题 1：QMap/QHash 迭代器用 `it->` 编译失败

- **涉及文件**：`src/net/devicemanager.cpp`、`src/data/engine.cpp`
- **现象**：编译报错 `error: invalid use of incomplete type` / `base operand of '->' has non-pointer type`。
- **原因**：AI 初稿把 `QMap::iterator` 当 STL 指针使用（写成 `it->online`、`it->room`），而 Qt 的迭代器要用 `it.value()` 访问值；`constBegin()` 得到的 const_iterator 同样不支持 `->`。
- **修复**：统一改为 `it.value().online`、`it.value().room`，并在 `QSqlQuery` 使用处补 `<QSqlRecord>`、`<QSqlError>` 头文件后重新编译通过。
- **验证**：`enviro_app` 静态库编译链接成功；后续集成测试覆盖设备状态读取。

### 问题 2：Qt Charts 启动即报 “Series not in the chart”

- **涉及文件**：`src/ui/charts.cpp`（`MetricChart` 构造函数）
- **现象**：应用启动时日志出现 4 条 `QWARN Series not in the chart. Please addSeries to chart first.`。
- **定位**：`tst`/运行日志定位到 `m_area->attachAxis(...)` 在 `m_chart->addSeries(m_area)` 之前调用；Qt Charts 要求先加入图表再绑定坐标轴。阈值虚线 `m_thresholdSeries` 同样顺序错误。
- **修复**：调整为先 `addSeries()` 再 `attachAxis()`；`setVisible(false)` 也移到加入图表之后。
- **验证**：重新启动日志无该警告（对照 `docs/test-logs/capture_runtime.log` 前后的启动日志）。

### 问题 3：截图脚本页面错位（粗粒度定时器）

- **涉及文件**：`tools/capture_main.cpp`
- **现象**：第一轮截图中 `01_overview.png` 拍到的是房间页，后续各页整体错位一档。
- **定位**：所有步骤用 `QTimer::singleShot(ms, &w, fn)` 默认 `CoarseTimer`，20 秒定时器允许 ±5%（约 ±1 秒）误差，间隔 1 秒的多个步骤乱序触发。
- **修复**：改为 `QTimer::singleShot(ms, Qt::PreciseTimer, &w, fn)`，并按“页面-等待-截图”重新排布时间表（各步骤间隔 ≥ 0.7 s）。
- **验证**：重跑后文件名与内容一一对应（`01` 总览、`02` 手动控制、`03` 主卧自动……）。

### 问题 4：自动策略的“补光”若自动关灯会振荡

- **涉及文件**：`src/core/ruleengine.cpp`、`tests/tst_core.cpp`
- **分析与修改**：设计阶段曾考虑“光照恢复后自动关灯”，但灯光本身会抬高照度，关灯后又低于阈值，形成 1~2 个周期一次的反复开关。最终策略改为**光照只自动补光（开灯 80%）不自动关灯**，并加入单元测试 `autoPolicyLight` 固化该行为（光照 600 lux 且灯开着时不产生关灯命令）。
- **验证**：`tst_core` 中 `autoPolicyLight` 通过；截图 03 中主卧补光保持 80%。

### 问题 5：房间监控页“自动调节中，手动控制已锁定”标签与标题重叠

- **涉及文件**：`src/ui/roompage.cpp`
- **现象**：第一轮截图 `02_room_manual.png` 显示控制卡片标题“设备控制”被橙色锁定标签遮挡。
- **原因**：卡片头部 `QHBoxLayout` 同时放了标题、副标题、弹簧与较长标签，卡片宽度不足时 Qt 压缩标题标签导致文字重叠。
- **修复**：把锁定提示从头部行移到头部下方，作为独立整行横幅（浅橙底、12px），仅自动模式显示；头部只保留标题与副标题。
- **验证**：第二轮截图 03 中横幅完整显示，标题不再被遮挡。

### 问题 6：表格/侧栏文字换行与提示遮挡

- **涉及文件**：`src/ui/commpage.cpp`、`src/ui/mainwindow.cpp`
- **现象**：通信日志“类型”列文字为“指令 command”在 36px 行高里折成两行被裁切；侧栏“SQLite 已就绪 · WAL”折行；截图时随机弹出的自动调节提示气泡遮住底部房间卡片。
- **修复**：类型列改为短标签（注册/遥测/心跳/应答/指令/错误）；侧栏状态精简为“SQLite 已就绪”；`showToast()` 支持环境变量 `ENVGUARD_SILENT_TOAST` 在取证时抑制浮层（仅影响提示显示，不影响日志与业务）。
- **验证**：最终 12 张截图无换行、无气泡遮挡。

### 问题 7：测试暴露的重复报文校验顺序与日志缺失

- **涉及文件**：`src/net/devicemanager.cpp`、`tools/e2e_test.py`
- **现象**：E2E 首轮 37/39：`T03.1b 日志记录重复报文` 与 `T03.2 未匹配 ack` 失败。
- **定位**：① 测试构造的“重复报文”温度写成 99℃，先被范围校验拒绝（日志显示 `temperature=99.0 超出合理范围`），根本没走到去重分支；② 去重与未匹配 ack 只写了界面通信日志 `frameLogged`，未写入文件日志，排查困难。
- **修复**：重复报文用例改为字段合法（温度 25.8℃、`seq=2`）；在去重/未匹配 ack 分支补充 `qWarning` 文件日志；未匹配 ack 的断言改为匹配实际提示文本。同时确认重连时 `hello` 会重置去重序号（`m_lastSeq.remove(deviceId)`），避免重连后前若干序号被误判重复。
- **验证**：E2E 39/39 通过（`docs/test-logs/e2e_test_output.txt`）。

### 问题 8：测试代码中 `QLatin1String("测试Z")` 导致比较恒为假

- **涉及文件**：`tests/tst_integration.cpp`
- **现象**：集成测试第 7 步一直报“策略表未包含新房间行”，但调试输出显示模型行实际为 `客厅,主卧,书房,厨房,测试Z`。
- **原因**：`QLatin1String` 按 Latin-1 解释窄字符串字节，中文 UTF-8 字节被拆成多个错误字符，与模型里的正确 `QString` 不相等。这是测试代码的问题，不是业务逻辑问题。
- **修复**：全部改为 `QStringLiteral("测试Z")`。
- **验证**：集成测试 `guiWorkflow`、`csvExportAndValidation` 全部通过（`docs/test-logs/tst_integration_result.txt`）。

### 问题 9：断言失败时工作线程仍在运行导致进程 abort

- **涉及文件**：`src/ui/mainwindow.cpp`
- **现象**：集成测试某次断言失败，`MainWindow` 析构时 QThread 仍在运行，Qt 输出 `QFATAL: QThread: Destroyed while thread 'envguard-engine' is still running`。
- **修复**：在 `MainWindow::~MainWindow()` 中兜底执行 `shutdown → quit → wait`，与 `closeEvent()` 逻辑一致；正常关闭时线程已停止不会重复执行。
- **验证**：集成测试在失败路径与通过路径均能正常退出（最新运行 4 passed）。

### 问题 10：CMake 在中文路径下的 AUTOMOC 问题

- **涉及文件**：`CMakeLists.txt`
- **现象/预防**：工程目录为 `QT大项目/EnvGuard`（含中文），Qt Creator 默认会在工程下生成 `build-...` 中文路径，`moc` 无法在该目录创建输出文件。参考课程实践经验，在 `CMakeLists.txt` 末尾通过 `fix_autogen_dir()` 检测 `CMAKE_CURRENT_BINARY_DIR` 是否含非 ASCII 字符，若含则将 `AUTOGEN_BUILD_DIR` 重定向到 `%TEMP%` 下的 ASCII 哈希目录；命令行构建则直接把构建目录放在 `C:/envguard-build`。
- **验证**：中文源码路径 + ASCII 构建目录全量构建通过。

## 4. 关键代码理解（答辩要点）

### 4.1 `RuleEngine::evaluateAuto()`（`src/core/ruleengine.cpp`）

- **输入**：一条遥测 `TelemetrySample`（温度/湿度/光照、执行器当前状态、接收时间）、该房间阈值 `ThresholdRow`、总开关 `masterOn`、当前时间 `nowMs`。
- **输出**：`QVector<CommandProposal>`，每条包含目标设备、命令名、参数 JSON 与中文原因说明。
- **核心逻辑**：
  1. 若总开关或房间自动开关关闭，直接返回空；若距上次给该设备提建议不足 `kAutoCooldownMs = 2000 ms`，也返回空（冷却，避免命令风暴）。
  2. 温度→风扇：`≥ 上限+2℃` 期望 3 档；`≥ 上限` 期望 2 档；`≤ 上限−0.8℃` 期望 0 档；处于 `[上限−0.8, 上限)` 回差带时**保持当前档位**。期望档位与当前档位不同才生成 `set_fan{level}`。
  3. 光照→补光：`light < lightLow` 且当前未开灯或亮度 < 80 时生成 `set_light{on:true, brightness:80}`；不自动关灯。
  4. 湿度→加湿：`≤ 下限` 期望开；`≥ 下限+5%` 期望关；中间保持。
  5. 本轮只要产生任意建议，就记录 `m_lastAutoMs[deviceId] = now`，随后由 `Engine` 发出 `commandRequested` → `DeviceManager::sendCommand` 真正下发。
- **边界条件**：阈值来自数据库且经 `validateThresholds` 保证 `low < high`；命令必须收到设备 `ack` 才算成功，命令状态与执行器状态以设备回传为准；冷却期内到达的遥测只更新告警不重复下发。
- **修改理解**：冷却记录放在“产生建议”之后而不是评估开始时，避免没有建议时白白刷新冷却时间；`resetAutoCooldown()` 在阈值保存、总开关变化时调用，保证新策略立即生效。

### 4.2 `DeviceManager::sendCommand()` 与 `finishPending()`（`src/net/devicemanager.cpp`）

- 发送前检查设备是否在线、连接是否可用，离线时直接构造 `CommandResult{status="failed"}` 并发出 `commandFinished`，同时写一条错误日志帧；
- 在线时分配自增 `seq`（从 101 起），`Protocol::buildCommand` 生成 JSON 通过 socket 发送，并把 `PendingCommand`（含单次 `QTimer`，3000 ms）存入 `m_pending[seq]`；
- 收到 `ack` 时用 `ref_seq` 找到待应答命令：取出、停止定时器、按 `now - sentMs` 计算往返耗时；`status=ok` 时用 ack 里的 `state` 覆盖设备执行器状态并触发界面刷新；失败时把错误码拼进 message；
- 超时由 `onPendingTimeout(seq)` 处理：记录 `timeout` 日志帧、发出 `commandFinished{status="timeout"}`；断线时 `failPendingForDevice()` 把该设备所有待应答命令置为 failed。

### 4.3 线程协作（`src/ui/mainwindow.cpp` 的 `buildConnections()`）

- `DeviceManager`、所有页面、`MainWindow` 属于主线程；`Engine` 通过 `moveToThread(m_engineThread)` 运行在 `envguard-engine` 线程，且 SQLite 连接在 `Engine::initialize()`（工作线程内）创建，保证连接线程亲和性正确。
- 跨线程信号：`telemetryReceived → Engine::ingestTelemetry`、`commandFinished → Engine::recordCommandResult`、`Engine::commandRequested → MainWindow::onEngineCommandRequested`（再调用主线程的 `DeviceManager::sendCommand`）、`thresholdsLoaded/alarmsLoaded/telemetryLoaded/... → 界面槽`，全部显式 `Qt::QueuedConnection`；自定义结构体在 `main.cpp` 中 `qRegisterMetaType` 注册，`QVector<T>` 作为整体注册。
- 界面线程调用工作线程使用 `QMetaObject::invokeMethod(m_engine, "queryAlarms", Qt::QueuedConnection, Q_ARG(...))`，返回数据通过信号回传，界面不会等待数据库 I/O。
- 退出时在 `closeEvent()` 中 `BlockingQueuedConnection` 调用 `Engine::shutdown()` 关闭数据库，再 `quit()/wait()` 结束线程；析构函数有同样的兜底。

### 4.4 报文去重与注册校验（`DeviceManager::handleLine/handleTelemetry`）

- `parseLine` 只校验 JSON 对象与 `type/device_id` 非空；随后 `handleLine` 按顺序检查：`hello` 走注册分支；否则必须先有 `conn->deviceId`，且报文的 `device_id` 必须与连接绑定的一致；
- `handleTelemetry` 先校验 `data` 四个字段类型与范围，再校验 `seq` 为合法正整数，最后才比较 `seq <= m_lastSeq[deviceId]` 判重——字段非法优先报错，不会污染去重状态；
- `seq` 更大才更新 `m_lastSeq`；`hello` 注册（含重连）时 `m_lastSeq.remove(deviceId)`，设备序号从 1 重新开始也能被接收；同一 `device_id` 新连接注册时旧连接被关闭（让位）。

## 5. 说明

- 上述问题均来自本次开发中的真实编译/运行/测试输出，修正后都经过重新编译和测试回归。
- 课程报告中的“本人审查/修改”表述应结合本文件与 Git 提交记录（`git log`）如实填写；答辩前需能对照源码解释第 4 节中的函数与线程流程。
