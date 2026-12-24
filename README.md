# EnvGuard 室内环境管家 — 室内环境监测与智能调节系统

- GitHub 仓库：https://github.com/TOR1SE/EnvGuard

2026 秋季学期《Qt 应用程序开发》课程设计（选题：室内环境监测与智能调节）

- 姓名：林苗苗　学号：2024414300214　班级：24 级软件工程（卓越计划）2 班
- 技术栈：Qt 6.11.2（Widgets / Network / Sql / Charts / Test）+ C++17 + CMake + Ninja + MinGW 13.1
- 无第三方依赖库；数据与设备均为软件模拟（`EnvSim`），可选接真实 ESP32 节点（使用同一套 JSON 协议）

---

## 1. 项目简介

EnvGuard 是一个面向家庭/宿舍多房间场景的室内环境监测与智能调节桌面客户端：

- **设备接入**：内置 TCP 服务端（默认端口 `9527`），接收模拟器或 ESP32 节点上报的 `hello / telemetry / heartbeat / ack` JSON 报文；
- **实时监测**：自绘环形仪表盘展示温度、湿度、光照、CO₂，实时趋势曲线（近 1 分钟）与多房间温度对比曲线（近 90 秒）；
- **智能调节**：按房间配置阈值，自动策略在温度/光照/湿度越限时自动下发风扇、灯光、加湿器命令，并展示“下发 → 应答 → 状态回传”的闭环反馈；
- **告警管理**：阈值越限自动产生告警（带 0.5℃/5%/30 lux/50 ppm 回差防抖与等级升级），支持确认、全部确认、筛选与 CSV 导出；
- **数据持久化**：SQLite（WAL）保存设备、遥测、阈值、告警、控制指令；历史数据页支持按房间/时间范围查询与 CSV 导出；
- **通信日志**：实时记录全部上下行报文与系统事件，可查看格式化后的原始 JSON 报文；
- **工程化**：独立工作线程处理入库/规则/导出，不阻塞界面；自带单元测试、集成测试与端到端测试脚本。

### 功能页面

| 页面 | 主要内容 |
|------|----------|
| 总览看板 | 在线设备/平均温度/平均湿度/未恢复告警 KPI；选中房间的四项仪表；多房间温度对比曲线；四张房间状态卡片（点击进入房间监控） |
| 房间监控 | 房间切换与在线状态；房间级自动调节开关；2×2 仪表；阈值说明；智能调节状态解读；风扇/灯光/加湿器手动控制与指令反馈；近 1 分钟指标趋势（温度/湿度/光照/CO₂ 切换，虚线为阈值） |
| 阈值与策略 | 自动调节总开关；三条自动策略说明；可编辑阈值表（自动开关 + 6 项阈值，非法值拒绝并提示） |
| 告警中心 | 房间/状态/级别筛选；告警表格（级别、状态徽章）；确认选中/全部确认；导出 CSV |
| 历史数据 | 环境采样 / 控制记录两个标签页；房间与时间范围筛选；自动刷新；导出 CSV |
| 通信日志 | 方向/类型筛选；实时报文表格（最多 1500 条）；暂停滚动；清空；选中行查看格式化 JSON 或事件说明 |

### 界面截图

截图位于 `docs/screenshots/`，由真实的 `EnvGuard` 窗口 + 模拟器运行生成（1440×900 @1.5x）：

| 文件 | 内容 |
|------|------|
| `01_overview.png` | 运行初期总览：4 设备在线，客厅/主卧/厨房告警，客厅风扇 2 档自动降温中 |
| `02_room_manual.png` | 客厅切到手动模式，手动 3 档风扇执行成功反馈 |
| `03_room_auto.png` | 主卧自动模式：补光 80%、加湿器启停阈值曲线与执行反馈 |
| `04_strategy.png` | 阈值与策略配置页 |
| `05_alarms.png` | 告警中心（已确认/未确认/已恢复） |
| `06_history_telemetry.png` | 历史数据：环境采样 |
| `07_history_commands.png` | 历史数据：控制记录（手动/自动、耗时、触发原因） |
| `08_comm_log_command.png` | 通信日志：选中的 `command` 报文及格式化 JSON |
| `09_comm_log_telemetry.png` | 通信日志：选中的 `telemetry` 报文及格式化 JSON |
| `10_overview_settled.png` | 稳定运行后的总览：多房间温度曲线、厨房 CO₂ 1400 ppm 告警 |
| `11_overview_kitchen.png` | 总览仪表切换到厨房：湿度 84.8%、CO₂ 1400 ppm 超限变红 |
| `12_alarms_co2.png` | 告警中心：厨房 CO₂ 1399 ppm 严重告警 |

---

## 2. Qt 技术模块应用

| 类别 | 使用的 Qt 技术 | 应用位置 |
|------|----------------|----------|
| 界面与数据展示 | Qt Widgets、布局管理器、QSS、自绘控件、Model/View | `src/ui/`：六个页面、`GaugeWidget/SwitchButton/RoomCard/BadgeDelegate`、`ThresholdModel/AlarmModel/TelemetryModel/CommandsModel/CommLogModel` + `QSortFilterProxyModel` |
| 网络通信 | `QTcpServer` / `QTcpSocket` | `src/net/devicemanager.*`：TCP 服务端、按行拆包、JSON 解析与校验、命令下发/应答匹配/超时、心跳看门狗 |
| 数据持久化 | Qt SQL（SQLite，WAL 模式） | `src/data/engine.*`：devices/telemetry/thresholds/alarms/commands/settings 六张表，历史查询与 CSV 导出 |
| 异步与并发 | `QThread` + 工作对象 + 队列信号槽 | `Engine` 整体运行在 `envguard-engine` 工作线程；界面通过 `QMetaObject::invokeMethod` 排队调用 |
| 数据可视化 | Qt Charts + 自绘图形 | `src/ui/charts.*`（`QChart/QAreaSeries/QLineSeries/QDateTimeAxis/QValueAxis`）、`GaugeWidget` 手绘 270° 圆弧仪表 |
| 定时与异步 | `QTimer` / `QDateTime` | 看门狗 1 秒、命令超时 3 秒、历史页 4 秒自动刷新、时钟、模拟器周期上报/重连 |
| 文件与数据交换 | JSON（`QJsonDocument`）、CSV（UTF-8 BOM） | 协议编解码、通信日志原文查看、三张业务表 CSV 导出 |

---

## 3. 目录结构

```
EnvGuard/
├── CMakeLists.txt              # 构建脚本（EnvGuard / EnvSim / tst_core / tst_integration，可选截图驱动）
├── README.md
├── src/
│   ├── main.cpp                # 程序入口：参数解析、文件日志、元类型注册、主题
│   ├── core/                   # 无界面依赖的核心库 enviro_core
│   │   ├── types.h             # 跨线程传递的数据结构
│   │   ├── protocol.h/.cpp     # JSON 协议编解码、命令参数校验、阈值校验
│   │   └── ruleengine.h/.cpp   # 告警规则（回差/升级）与自动调节策略（纯逻辑，可单测）
│   ├── data/
│   │   └── engine.h/.cpp       # 工作线程引擎：SQLite 持久化、规则执行、查询、CSV 导出
│   ├── net/
│   │   └── devicemanager.h/.cpp# QTcpServer：设备注册、报文校验/去重、命令下发/超时、看门狗
│   └── ui/
│       ├── theme.h/.cpp        # 配色、图标、QSS 加载
│       ├── datacache.h         # 界面侧遥测环形缓存（曲线数据）
│       ├── widgets.h/.cpp      # 仪表盘、拨动开关、房间卡片、KPI 卡、徽章代理
│       ├── charts.h/.cpp       # 单指标面积图、多房间折线图
│       ├── overviewpage.*      # 总览看板
│       ├── roompage.*          # 房间监控
│       ├── strategypage.*      # 阈值与策略（含 ThresholdModel/Delegate）
│       ├── alarmpage.*         # 告警中心
│       ├── historypage.*       # 历史数据
│       ├── commpage.*          # 通信日志
│       └── mainwindow.*        # 主窗口与协调逻辑
├── simulator/                  # 独立控制台模拟器 EnvSim
│   ├── main.cpp                # 命令行参数、四个房间的初始条件
│   └── simdevice.h/.cpp        # 单节点：连接/重连/物理模型/命令执行/ack
├── tests/
│   ├── tst_core.cpp            # Qt Test 单元测试（协议、阈值校验、告警回差、自动策略，26 项）
│   └── tst_integration.cpp     # Qt Test 集成测试（真实 MainWindow + 工作线程 + 假设备）
├── tools/
│   ├── e2e_test.py             # 端到端测试脚本（Python 标准库，39 项断言）
│   ├── capture_main.cpp        # 截图/演示录制驱动（可选目标 EnvGuardCapture，不参与默认构建）
│   ├── capture_shots.py        # 一键截图脚本（启动驱动 + 模拟器）
│   ├── record_demo.py          # 演示录制：按 4.6 分钟时间表操作界面并抓取帧序列
│   ├── make_video.py           # 字幕叠加 + 中文语音合成 + ffmpeg 合成演示视频
│   ├── package_release.py      # 一键 windeployqt 部署并压缩提交材料
│   └── report/                 # 报告图表素材与 Word 报告生成脚本
├── resources/
│   ├── resources.qrc
│   ├── style/app.qss           # 浅色主题样式表
│   └── icons/                  # 下拉箭头、复选框图标
└── docs/
    ├── protocol.md             # 通信协议与模拟器物理模型说明
    ├── test_plan.md            # 测试用例与证据索引
    ├── ai_record.md            # AI 使用记录、问题分析与关键代码理解
    ├── screenshots/            # 12 张真实运行截图
    └── test-logs/              # 单元/集成/E2E 测试结果与运行日志
```

---

## 4. 架构与数据流（简要）

```
 EnvSim / ESP32 节点            Qt 客户端（主线程）                    工作线程 envguard-engine
┌────────────────┐  TCP/JSON  ┌───────────────────────────┐  排队信号  ┌──────────────────────────┐
│ SimDevice × 4  │──────────▶ │ DeviceManager (QTcpServer)│──────────▶ │ Engine                   │
│ 物理模型/执行器 │  telemetry │  拆包/校验/去重/注册       │ ingest    │  SQLite(WAL) 持久化      │
│ 命令执行 + ack │◀────────── │  命令下发/超时/看门狗      │           │  RuleEngine 告警 + 自动策略│
└────────────────┘  command   └────────────┬──────────────┘           └───────────┬──────────────┘
                                           │ 直接信号（同线程）                    │ 排队信号（回主线程）
                                           ▼                                      ▼
                                  OverviewPage / RoomPage / CommPage      StrategyPage / AlarmPage / HistoryPage
                                  （DataCache 曲线缓存、仪表、卡片、日志）   （阈值表、告警列表、历史查询、CSV 结果）
```

- **主线程**：Qt Widgets 界面、`QTcpServer/QTcpSocket` 异步 I/O（不阻塞）、报文解析、命令超时定时器、1 秒看门狗；
- **工作线程**：`Engine` 持有 SQLite 连接，独占所有写库操作（遥测、告警增改、指令记录、阈值更新、告警确认）以及历史查询与 CSV 导出；
- **线程通信**：`telemetryReceived → Engine::ingestTelemetry`、`Engine::commandRequested → DeviceManager::sendCommand` 等全部使用 `Qt::QueuedConnection`，自定义类型在 `main.cpp` 中 `qRegisterMetaType` 注册；
- **自动闭环**：遥测入库 → `RuleEngine::evaluateAuto` 给出建议命令 → `commandRequested` → `DeviceManager` 下发并计时 → 设备 `ack` → `commandFinished` → 入库 + 更新执行器状态 + 界面反馈。

详细协议、字段、异常处理与模拟器物理模型见 [`docs/protocol.md`](docs/protocol.md)。

---

## 5. 构建与运行

### 5.1 环境要求

- Qt 6.11.2（MinGW 64-bit，含 Qt Charts / Qt SQL / Qt Network / Qt Test 模块）
- MinGW 13.1、CMake ≥ 3.21、Ninja
- 本机路径：Qt 安装于 `D:/Qt`（工具链 `D:/Qt/Tools/CMake_64`、`D:/Qt/Tools/Ninja`、`D:/Qt/Tools/mingw1310_64`）
- 可选 Python 辅助脚本依赖（仅测试/截图/报告/视频脚本使用，C++ 程序编译运行不需要）：`matplotlib`、`Pillow`、`numpy`、`pywin32`、`imageio-ffmpeg`、`python-docx`

### 5.2 Qt Creator（推荐）

0. 克隆仓库：`git clone https://github.com/TOR1SE/EnvGuard.git`（仓库包含完整 `src/` 源码与资源文件；若本地构建目录含中文，见下方说明）；
1. 打开 `EnvGuard/CMakeLists.txt`，选择 Kit：**Qt 6.11.2 MinGW 64-bit**；
2. 构建目标 `EnvGuard`（桌面客户端）与 `EnvSim`（模拟器）；
3. 运行 `EnvGuard` 后，在 Qt Creator 的“运行”里切换到 `EnvSim` 再运行一次即可看到数据接入。

> 说明：工程路径含中文时，`CMakeLists.txt` 末尾的 `fix_autogen_dir()` 会把 AUTOMOC 输出重定向到 ASCII 临时目录，避免 moc 在中文构建目录下创建文件失败（Qt Creator 默认生成 `build-...` 目录）。

### 5.3 命令行（Git Bash，Windows）

```bash
export PATH="/d/Qt/Tools/CMake_64/bin:/d/Qt/Tools/Ninja:/d/Qt/Tools/mingw1310_64/bin:/d/Qt/6.11.2/mingw_64/bin:$PATH"
export QTFRAMEWORK_BYPASS_LICENSE_CHECK=1

# 配置（构建目录使用纯 ASCII 路径）
cmake -S "C:/Users/86177/Desktop/QT大项目/EnvGuard" -B "C:/envguard-build" -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH="D:/Qt/6.11.2/mingw_64" \
      -DCMAKE_CXX_COMPILER="D:/Qt/Tools/mingw1310_64/bin/g++.exe"

# 构建客户端与模拟器
cmake --build "C:/envguard-build" --target EnvGuard EnvSim
```

### 5.4 运行

```bash
# 1) 先启动客户端（默认 TCP 9527，数据库 <程序目录>/data/envmon.db，日志 <程序目录>/logs/envmon.log）
C:/envguard-build/EnvGuard.exe

# 2) 再启动模拟器（四个房间节点，周期 1.2 秒，带厨房 CO₂ 烹饪场景）
C:/envguard-build/EnvSim.exe

# 可选参数
EnvGuard.exe --port 9530 --db D:/tmp/envmon.db --log D:/tmp/envmon.log
EnvSim.exe   --port 9530 --period 1200 --heartbeat 3000 --devices living,bedroom --no-scenario
```

客户端命令行参数：`--port`（默认 9527）、`--db`、`--log`、`--help`、`--version`。
模拟器参数：`--host`、`--port`、`--period`、`--heartbeat`、`--devices`（`living,bedroom,study,kitchen`）、`--no-scenario`。

### 5.5 发布版打包

```bash
# 前置：在 C:/envguard-release-build 完成 Release 构建（含 EnvGuard.exe 与 EnvSim.exe）
python tools/package_release.py
```

脚本自动执行 windeployqt、生成运行说明并压缩到 `交付材料/`（运行数据库 `data/` 与日志 `logs/` 由程序首次启动时自动生成，不随发行包预置）。发行包中的 `可执行程序/` 已包含运行所需 DLL，可在未安装 Qt 的 Windows 10/11 上直接双击运行：先开 `EnvGuard.exe`，再开 `EnvSim.exe`。

---

## 6. 数据库结构

数据库默认位置：`<程序目录>/data/envmon.db`（SQLite，WAL 模式，`PRAGMA busy_timeout=3000`）。

| 表 | 主要字段 | 说明 |
|----|----------|------|
| `devices` | `device_id` PK, `room`, `model`, `firmware`, `first_seen`, `last_seen` | 设备注册信息 |
| `telemetry` | `id` PK, `device_id`, `room`, `ts`, `temperature`, `humidity`, `light`, `co2`, `seq` | 环境采样历史，(room, ts) 建索引 |
| `thresholds` | `room` PK, `temp_high`, `temp_low`, `hum_high`, `hum_low`, `light_low`, `co2_high`, `auto_enabled` | 每房间阈值与自动调节开关 |
| `alarms` | `id` PK, `ts`, `room`, `device_id`, `metric`, `kind`, `level`, `value`, `threshold`, `message`, `status`, `acked_at`, `resolved_at` | 告警记录；状态：active → acked → resolved |
| `commands` | `id` PK, `ts`, `acked_ts`, `room`, `device_id`, `cmd`, `params`, `source`, `reason`, `status`, `message`, `latency_ms` | 控制指令记录；状态：ok / failed / timeout |
| `settings` | `key` PK, `value` | 自动调节总开关（`auto_master`） |

- 新房间首次遥测时自动创建默认阈值（温度 28/16℃，湿度 80/40%，光照 200 lux，CO₂ 1000 ppm，自动调节开启）；首次启动预置 客厅/主卧/书房/厨房 四个房间。
- 程序启动时会把上次运行遗留的未恢复告警归档为 `resolved`、挂起指令标记为 `timeout`，避免陈旧状态干扰。
- 默认阈值与自动策略：温度 ≥ 上限 → 风扇 2 档（≥ 上限 +2℃ → 3 档），≤ 上限 −0.8℃ → 关闭；光照 < 下限 → 开灯 80%（只自动开不自动关）；湿度 ≤ 下限 → 开加湿，≥ 下限 +5% → 关闭；自动命令冷却 2 秒。

---

## 7. 测试

| 测试 | 位置 | 运行方式 | 最近结果 |
|------|------|----------|----------|
| 单元测试（26 项） | `tests/tst_core.cpp` | `tst_core.exe` | 26 passed / 0 failed（`docs/test-logs/tst_core_result.txt`） |
| 集成测试（GUI + 线程 + 假设备 + CSV + 重启恢复 + 查询筛选） | `tests/tst_integration.cpp` | `tst_integration.exe` | 6 passed / 0 failed（`docs/test-logs/tst_integration_result.txt`） |
| 端到端测试（39 项断言） | `tools/e2e_test.py` | `python tools/e2e_test.py --build C:/envguard-build --port 9574` | 39 / 39 通过（`docs/test-logs/e2e_test_output.txt`） |

测试用例与预期/实际结果对照见 [`docs/test_plan.md`](docs/test_plan.md)。测试运行方法：

```bash
cd C:/envguard-build
./tst_core.exe -o result_core.txt,txt
./tst_integration.exe -o result_integration.txt,txt
python "C:/Users/86177/Desktop/QT大项目/EnvGuard/tools/e2e_test.py" --build C:/envguard-build --port 9574
```

---

## 8. 已知边界与后续计划

- 当前为软件模拟路线，未连接真实 ESP32；真实设备只需按 `docs/protocol.md` 实现同名 JSON 报文即可接入（服务端不区分模拟器与真实设备）。
- 自动调节仅控制风扇、灯光（补光）、加湿器；湿度过高只告警不自动除湿（无除湿执行器），光照只自动补光不自动关灯（避免自然光叠加导致频繁开关）。
- 每个房间当前对应一台节点（`device_id → room` 一对一）；多节点同房间与能耗统计为后续扩展方向。
- 课程设计报告、演示视频、可执行程序与最终压缩包位于工程外的 `交付材料/` 目录（由 `tools/package_release.py` 打包；报告由 `tools/report/build_report.py` 按学校模板生成，演示视频由 `tools/record_demo.py` + `tools/make_video.py` 生成）。
