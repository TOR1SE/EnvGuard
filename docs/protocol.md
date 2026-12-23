# EnvGuard 通信协议说明（V1.0）

EnvGuard 客户端与设备节点（ESP32 固件或 `EnvSim` 模拟器）之间采用 **TCP + NDJSON（一行一条 JSON 报文）** 通信，UTF-8 编码，以换行符 `\n` 分隔。

- 默认端口：`9527`（客户端 `--port` 可改，模拟器 `--port` 对应）
- 单条报文上限：65536 字节（超长连接会被服务端断开）
- 客户端对同一设备要求：**先 `hello` 注册，再发送其它报文**
- 时间戳统一为毫秒级 Unix 时间戳（`int`），设备上报中的 `ts` 仅作记录，数据库排序以 Qt 端接收时间为准

---

## 1. 报文总览

| 方向 | type | 作用 | 关键字段 |
|------|------|------|----------|
| 设备 → Qt | `hello` | 设备注册，绑定 `device_id` 与连接、声明房间 | `device_id`, `room`, `model`, `fw`, `sensors`, `actuators` |
| 设备 → Qt | `telemetry` | 周期上报环境数据与执行器状态 | `seq`, `ts`, `data{temperature,humidity,light,co2}`, `actuators` |
| 设备 → Qt | `heartbeat` | 心跳，维持在线状态 | `seq`, `ts` |
| 设备 → Qt | `ack` | 应答控制命令的执行结果 | `seq`, `ref_seq`, `cmd`, `status`, `code`, `message`, `state` |
| Qt → 设备 | `command` | 下发控制命令 | `seq`, `cmd`, `params`, `ts` |
| Qt → 设备 | `error` | 服务端拒绝报文时返回的错误说明 | `code`, `message` |
| 设备 → Qt | `error` | 设备主动上报错误（可选） | `code`, `message` |

设备侧报文序号 `seq`：同一设备的所有上行报文（telemetry / heartbeat / ack）共用同一个单调递增计数器；`hello` 不占序号。Qt 端对 `telemetry` 与 `heartbeat` 做去重：`seq <= 已接收最大序号` 视为重复报文直接忽略并记录日志；设备重新 `hello`（含断线重连）后去重状态清零。

Qt 侧命令序号 `seq`：从 101 开始单调递增，与设备序号相互独立；`ack.ref_seq` 必须回填对应命令的 `seq`。

---

## 2. 字段定义

### 2.1 hello（设备 → Qt）

```json
{"type":"hello","device_id":"env-living-01","room":"客厅","model":"ESP32-C3-Sim","fw":"1.0.0-sim","sensors":["temperature","humidity","light","co2"],"actuators":["fan","light","humidifier"],"ts":1797994075000}
```

| 字段 | 类型 | 必填 | 说明 |
|------|------|------|------|
| device_id | string | 是 | 设备唯一标识，同一 `device_id` 重复注册时旧连接让位 |
| room | string | 是 | 房间名；新房间首次上报时自动初始化默认阈值（28℃ / 16℃ / 80% / 40% / 200 lux / 1000 ppm，自动调节开启） |
| model | string | 否 | 设备型号，缺省为“未知型号” |
| fw | string | 否 | 固件版本 |
| sensors / actuators | array | 否 | 声明能力，当前仅记录显示 |

### 2.2 telemetry（设备 → Qt）

```json
{"type":"telemetry","device_id":"env-living-01","seq":68,"ts":1797994243481,"data":{"temperature":27.3,"humidity":60.8,"light":522,"co2":624},"actuators":{"fan":{"on":true,"level":2},"light":{"on":true,"brightness":80},"humidifier":{"on":false}}}
```

| 字段 | 类型 | 范围/说明 |
|------|------|----------|
| seq | int | 正整数，单调递增（去重依据） |
| ts | int | 设备时间戳（ms） |
| data.temperature | number | -30 ~ 90，℃ |
| data.humidity | number | 0 ~ 100，% |
| data.light | number | 0 ~ 200000，lux |
| data.co2 | number | 0 ~ 10000，ppm |
| actuators.fan | object | `on`: bool，`level`: 0~3（0 为关闭） |
| actuators.light | object | `on`: bool，`brightness`: 0~100 |
| actuators.humidifier | object | `on`: bool |

字段缺失、非数字或超出范围时整条报文被拒绝（返回 `error`），不写入数据库、不参与告警与自动策略。

### 2.3 heartbeat（设备 → Qt）

```json
{"type":"heartbeat","device_id":"env-living-01","seq":69,"ts":1797994244481}
```

### 2.4 command（Qt → 设备）

```json
{"type":"command","device_id":"env-study-01","seq":119,"cmd":"set_fan","params":{"level":2},"ts":1797994243491}
```

| cmd | params | 参数校验规则（设备侧） | 成功应答 message |
|-----|--------|------------------------|------------------|
| `set_fan` | `{"level": 0..3}` | 必须为 0~3 的整数，否则 `INVALID_PARAM` | “风扇已关闭” / “风扇已设为 N 档” |
| `set_light` | `{"on": true, "brightness": 1..100}` 或 `{"on": false}` | `on` 必须为布尔；开灯时 `brightness` 必填且为 1~100 整数 | “灯光已开启，亮度 N%” / “灯光已关闭” |
| `set_humidifier` | `{"on": true/false}` | `on` 必须为布尔 | “加湿器已开启/已关闭” |
| `ping` | 无 | — | “pong” |
| 其它 | — | 返回 `UNKNOWN_COMMAND` | — |

命令参数非法时**不得修改执行器状态**。

### 2.5 ack（设备 → Qt）

```json
{"type":"ack","device_id":"env-study-01","seq":70,"ref_seq":119,"cmd":"set_fan","status":"ok","code":"","message":"风扇已设为 2 档","ts":1797994243602,"state":{"fan":{"on":true,"level":2},"light":{"on":false,"brightness":0},"humidifier":{"on":false}}}
```

| 字段 | 类型 | 说明 |
|------|------|------|
| ref_seq | int | 对应 `command.seq`；找不到待应答命令时记日志并忽略 |
| status | string | `ok` 或 `error` |
| code | string | 失败错误码：`INVALID_PARAM` / `UNKNOWN_COMMAND`，成功为空 |
| message | string | 人类可读说明，写入 `commands.message` |
| state | object | 执行后的完整执行器状态快照；成功后同步到客户端设备状态 |

### 2.6 error（Qt → 设备）

```json
{"type":"error","device_id":"env-t01","code":"BAD_MESSAGE","message":"遥测字段 humidity=150.0 超出合理范围 [0, 100]"}
```

---

## 3. 时序与状态机

```
设备                                 Qt 客户端（DeviceManager / Engine 工作线程）
 │  ── TCP connect ─────────────────▶  │  接入（10 秒内必须 hello，否则服务端断开）
 │  ── hello ───────────────────────▶  │  绑定 device_id，online=true，设备上线
 │  ── telemetry(seq=1) ────────────▶  │  校验 → 入库 → 告警评估 → 自动策略评估
 │  ◀──────────── command(seq=101) ──  │  策略/手动触发下发，记录待应答命令，启动 3s 超时定时器
 │  ── ack(ref_seq=101, ok) ────────▶  │  匹配待应答命令，计算往返耗时，记录执行器状态
 │  ── heartbeat ───────────────────▶  │  刷新 lastSeen（心跳周期建议 3s）
 │  ✕ 连接断开 / 超 6.5s 无报文 ────▶  │  判定离线，未完成命令标记失败，界面提示
```

**时间参数**：遥测周期 1200 ms；心跳 3000 ms；命令应答超时 3000 ms；离线判定 6500 ms（超过该时间未收到该设备任何报文）；自动命令冷却 2000 ms。

**离线判定两条路径**：
1. TCP 断开：立即判定离线，原因“连接断开”，该设备未完成命令标记为 `failed`；
2. 连接仍在但超时无报文：看门狗每秒扫描，超过 6500 ms 判定离线，原因“心跳超时”；设备恢复上报后自动回到在线。

**重连语义**：同一 `device_id` 新建连接并发送 `hello` 时，旧连接被关闭，新连接接管设备；去重序号从头开始。设备重新上线后，其未超时的告警继续有效（由后续遥测驱动恢复）。

---

## 4. 异常处理清单

| 场景 | 处理方式 | 结果 |
|------|----------|------|
| 非 JSON / 非对象 / 缺少 `type` 或 `device_id` | 回复 `error(BAD_MESSAGE)`，通信日志标红 | 不入库；同一连接累计 5 条异常报文断开连接 |
| 未 `hello` 就发遥测 / `device_id` 与连接不一致 | 回复 `error(BAD_MESSAGE)` | 不入库 |
| 遥测字段缺失、非数字、越界、`seq` 非法 | 回复 `error(BAD_MESSAGE)` 并说明具体字段 | 不入库 |
| 重复 `seq`（telemetry/heartbeat） | 忽略并写日志/通信日志 | 不入库、不触发告警 |
| 单行超过 64 KB | 断开该连接 | 防止内存耗尽 |
| 未知报文类型 | 回复 `error(BAD_MESSAGE)` | 忽略 |
| 命令参数非法 | 设备返回 `ack(error, INVALID_PARAM/UNKNOWN_COMMAND)`，状态不变 | 指令记 `failed`，界面红色提示 |
| 3 秒内未收到 ack | 超时定时器触发 | 指令记 `timeout`，界面提示“应答超时” |
| 设备离线时下发命令 | `DeviceManager` 拒绝发送 | 指令记 `failed`（设备离线，指令未发送） |
| 未匹配的 `ack`（重复应答或已超时） | 记日志并忽略 | 不影响后续通信 |
| 连接后 10 秒未 `hello` | 看门狗主动断开 | 日志记录 |

---

## 5. 模拟器（EnvSim）的物理模型与场景

`EnvSim` 作为独立进程运行，每个房间节点一个 `QTcpSocket`，断线 1.5 秒后自动重连，遥测/心跳参数可用命令行调整。每 1.2 秒按以下规则演化：

- **温度**：向环境温度 `T_amb` 趋近，同时受风扇档位降温
  `ΔT = 0.10 × (T_amb + 波动 − T) − 0.22 × fanLevel + 噪声(±0.05)`
- **湿度**：向环境湿度趋近，加湿器开启时上升
  `ΔH = 0.08 × (H_amb − H) + (humidifierOn ? 0.90 : 0) + 噪声(±0.12)`
- **光照**：环境光缓慢波动 + 灯光补光（亮度 × 4.5 lux） + 噪声
- **CO₂**：向环境本底趋近；厨房内置“烹饪”场景，在第 35~75 秒把目标值抬高 680 ppm，随后回落
- 执行器状态在收到命令并“执行”（延迟 70~110 ms）后更新，并通过 `ack.state` 与后续遥测回传

四个房间的初始条件与演示用途：

| 房间 | 设备 ID | 初始状态 | 自动调节演示 |
|------|---------|----------|--------------|
| 客厅 | env-living-01 | 29.4℃，湿度 59%，505 lux | 温度超过 28℃ → 自动开风扇 2 档（≥30℃ 升 3 档）→ 回落到 27.2℃ 以下自动关闭，循环往复 |
| 主卧 | env-bedroom-01 | 26.1℃，湿度 36.5%，88 lux | 光照低于 200 lux → 自动开补光 80%；湿度低于 40% → 开加湿器，≥45% 关闭 |
| 书房 | env-study-01 | 29.1℃，湿度 51%，365 lux | 温度超限 → 自动开风扇 2 档，回落后关闭 |
| 厨房 | env-kitchen-01 | 25.0℃，湿度 83.5%，700 ppm | 湿度超上限持续告警（通风除湿类执行器不在本课题范围）；35s 后 CO₂ 升至约 1400 ppm 触发严重告警 |

`--no-scenario` 可关闭厨房 CO₂ 场景；`--devices living,bedroom` 只启动指定节点；`--period 1200`、`--heartbeat 3000` 调整上报节奏。

---

## 6. 典型实测报文（来自 2026-12-23 运行记录）

```json
{"type":"command","device_id":"env-study-01","seq":119,"cmd":"set_fan","params":{"level":2},"ts":1797994243491}
{"type":"ack","device_id":"env-study-01","seq":70,"ref_seq":119,"cmd":"set_fan","status":"ok","code":"","message":"风扇已设为 2 档","ts":1797994243602,"state":{"fan":{"on":true,"level":2},"light":{"on":false,"brightness":0},"humidifier":{"on":false}}}
{"type":"telemetry","device_id":"env-kitchen-01","seq":64,"ts":1797994243473,"data":{"temperature":25.6,"humidity":84.6,"light":284,"co2":1316},"actuators":{"fan":{"on":false,"level":0},"light":{"on":false,"brightness":0},"humidifier":{"on":false}}}
{"type":"error","device_id":"env-t01","code":"BAD_MESSAGE","message":"遥测字段 humidity=150.0 超出合理范围 [0, 100]"}
```
