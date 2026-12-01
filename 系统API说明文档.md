# 系统API说明文档

更新日期：2026.12.01（对应 v3.1 固件，适配 `espressif32 9.0.0`）

## 适用内容

本文档描述 Web UI 与 ESP32 之间的通信接口。Web UI 负责发起请求并显示响应结果，ESP32 负责执行命令并返回状态。所有 API 均采用 JSON 格式。

当前设计由前端完全承担双轴步进脉冲量计算，固件负责执行相对步数定位、恒星时持续跟踪，并通过 FastAccelStepper 维护当前步数计数与轴状态（`idle` / `slewing` / `tracking`），不做天文坐标解算。

## 通用约定

| 项 | 说明 |
|---|---|
| Base URL | AP 模式默认 `http://192.168.4.1`；STA 模式为设备获取到的局域网 IP |
| Content-Type | 请求 `application/json`；响应多数为 `application/json`，个别错误分支实际返回纯文本 |
| 请求体 | **必须一次送达**，不支持分片/chunked |

## 前端API 接口一览

| 接口                                | 请求方法 | 描述                                         | 状态 / 备注                                    |
| ----------------------------------- | -------- | -------------------------------------------- | ---------------------------------------------- |
| `/api/get_status`                   | `GET`    | 获取当前设备工作状态                         | 已完成（步数、三态状态、跟踪与 OTA 标志）      |
| `/api/get_ap_config`                | `GET`    | 读取 SPIFFS 中的 AP 配置                     | 已完成                                         |
| `/api/set_ap_config`                | `POST`   | 设置 AP 配置并延迟重启热点                   | 已完成，ssid 1~32 字符、密码 8~63 或留空       |
| `/api/get_ratio_config`             | `GET`    | 获取当前设备减速箱速比                       | **已废弃**（500）                              |
| `/api/set_ratio_config`             | `POST`   | 设置当前使用RA轴与DEC轴的减速箱减速比        | **已废弃**（500）                              |
| `/api/get_TiltFusion`               | `GET`    | 获取当前相机的空间姿态                       | 已完成，SDA=21 / SCL=22                        |
| `/update`                           | `GET`    | 固件和SPIFFS文件的OTA更新                    | 专用页面                                       |
| `/get_SystemStatus`                 | `GET`    | 获取当前系统状态                             | 已完成，**路径无 `/api` 前缀**                 |
| `/get_EfuseMac`                     | `GET`    | 获取 ESP32 芯片 ID                           | 已完成，**路径无 `/api` 前缀**                 |
| `/get_ChipDiagnostics`              | `GET`    | 获取芯片与时钟信息                           | 已完成，**路径无 `/api` 前缀**                 |
| `/api/start_tracking`               | `GET`    | 定位到目标天体后启动RA轴同步地球自转跟踪天体 | 已完成，可选 `?delay_us=` 覆盖默认恒星时速率   |
| `/api/pluse_to_target`              | `POST`   | 前端计算完位移量后发送给后端进行电机驱动     | 已完成，双轴独立下发，支持 `tracking_delay_us` |
| `/api/stop_moving`                  | `GET`    | 停止全部电机的运动                           | 已完成                                         |
| `/api/set_current_motor_position`   | `POST`   | 初始化/标定电机当前步数位置                  | 已完成，仅轴处于 `idle` 时允许修改             |
| `/api/get_motor_status`             | `GET`    | 获取当前电机步数位置与运行状态               | 已完成                                         |

> ⚠️ `/get_SystemStatus`、`/get_EfuseMac`、`/get_ChipDiagnostics` 三条路径**没有 `/api` 前缀**，与其余接口不一致，调用时注意。

## 电机命令语义

固件内部只有三种动作，每根轴同一时刻只允许一个动作在执行，并维护三种状态：`idle`（空闲）、`slewing`（寻星定位中）、`tracking`（持续跟踪中）。

| 动作 | 触发方式 | 行为 |
|---|---|---|
| 定量定位 | `pluse_to_target`，`tracking=false` | 以寻星速率（`Stepper_*_StepHalfPeriodUs`）走 `steps` 步后自停 |
| 定位 + 持续跟踪 | `pluse_to_target`，`tracking=true` | 先以寻星速率走 `steps` 步，再由 RA 固定沿工作方向（`DIR_WORK`）以跟踪速率一直走 |
| 独立启动跟踪 | `GET /api/start_tracking[?delay_us=]` 或 `pluse_to_target`（`steps=0, tracking=true`） | 跳过定位段，RA 固定沿工作方向（`DIR_WORK`）持续跟踪 |
| 停止 | `GET /api/stop_moving` | 立即停止两轴 |

**并发规则**

- 轴正在运动时，再收到定位/持续命令会被**拒绝**（不排队、不覆盖），响应里该轴标记为 `"busy"`；
- **只有 STOP 能打断**正在执行的动作；
- 两轴**相互独立**：RA 忙不影响 DEC 下发，反之亦然；若某轴 `steps=0` 且无跟踪需求，则不会向该轴下发空命令。

**停止行为**：先取消队列中未启动的命令，再同步断开脉冲输出，**立即不再产生任何 STEP 脉冲**。停止后电机仍带保持力矩（驱动器 EN 常接地，固件不控制使能）。OTA 升级期间停止接口仍然可用。

## 接口详细说明

### `/api/get_status`

- **方法：** `GET`
- **描述：** 获取当前设备步数位置、双轴状态、跟踪状态及 OTA 状态。
- **请求参数：** 无
- **响应：** `200`

```json
{
    "current_ra_steps": 12000,
    "current_dec_steps": -4500,
    "stepmotor_status": {
        "RA": "tracking",
        "DEC": "idle"
    },
    "tracking": true,
    "ota_in_progress": false
}
```

`stepmotor_status.RA` / `DEC` 取值：`"idle"`、`"slewing"`、`"tracking"`。

### `/api/get_ap_config`

- **方法：** `GET`
- **描述：** 读取 SPIFFS 中的 `/Config.json`。
- **请求参数：** 无
- **响应：** `200`

```json
{
    "ssid": "ESP32-Access-Point",
    "pwd": "123456789"
}
```

- **错误：** `400`（纯文本 `Invalid JSON on SPIFFS`）—— 文件不存在或内容无法解析。

> ⚠️ 该接口**明文返回 AP 密码**。

### `/api/get_ratio_config`

- **方法：** `GET`
- **状态：** **已废弃**，固定返回 `500` 与 `API Deprecated!!!`

### `/api/set_ap_config`

- **方法：** `POST`
- **描述：** 写入 `/Config.json` 并延迟约 500 ms 后重启热点（确保 HTTP 200 响应先发回客户端）。
- **请求参数：**

```json
{
    "ssid": "ESP32-Access-Point",
    "pwd": "123456789"
}
```

| 字段 | 约束 |
|---|---|
| `ssid` | 非空，1~32 字符 |
| `pwd` | 留空表示开放网络；非空时须 **8~63 字符**（WPA2 硬约束） |

- **响应：** `200`

```json
{
    "status": "OK"
}
```

- **错误：**
  - `400`：JSON 非法 / `ssid` 为空或超过 32 字符 / 密码长度不在 8~63；
  - `500`：SPIFFS 写入失败（此时不会重启热点）。

设置成功后热点会在延迟后以新凭据重启，**已连接的客户端会断开**。

### `/api/set_ratio_config`

- **方法：** `POST`
- **状态：** **已废弃**，固定返回 `500` 与 `API Deprecated!!!`

### `/get_EfuseMac`

- **方法：** `GET`
- **描述：** 获取当前 ESP32 设备的芯片 ID。
- **请求参数：** 无
- **响应：** `200`

```json
{
    "EfuseMac": "24D2F344C9AB"
}
```

> 路径是 `/get_EfuseMac`，**没有 `/api` 前缀**。

### `/api/get_TiltFusion`

- **方法：** `GET`
- **描述：** 获取当前相机的空间姿态，单位：度。
- **请求参数：** 无
- **响应：** `200`

```json
{
    "roll": 1.1,
    "pitch": -31.2,
    "ztilt": 31.2
}
```

- **错误：** `503`（纯文本 `No MPU data`）—— 传感器尚未产出数据。

### `/get_ChipDiagnostics`

- **方法：** `GET`
- **描述：** 获取当前 ESP32 芯片的相关参数。
- **请求参数：** 无
- **响应：** `200`

```json
{
    "chip": {
        "model": "ESP32",
        "cores": 2,
        "revision": 3,
        "psram": 0
    },
    "clock": {
        "cpu_mhz": 240
    },
    "flash": {
        "size_mb": 4
    }
}
```

| 字段 | 说明 |
|---|---|
| `chip.model` | 芯片型号字符串 |
| `chip.cores` | 核心数 |
| `chip.revision` | 芯片版本号 |
| `chip.psram` | PSRAM 容量，**字节**；无 PSRAM 时为 `0`（旧版文档写的是布尔值，已变更） |
| `clock.cpu_mhz` | CPU 主频 |
| `flash.size_mb` | Flash 容量 |

> 路径是 `/get_ChipDiagnostics`，**没有 `/api` 前缀**。

### `/get_SystemStatus`

- **方法：** `GET`
- **描述：** 获取当前系统状态。
- **请求参数：** 无
- **响应：** `200`

```json
{
    "uptime_ms": 91269,
    "heap": {
        "total_bytes": 328508,
        "free_bytes": 162596,
        "min_free_bytes": 106608
    },
    "rtos": {
        "tick_rate_hz": 1000,
        "task_count": 15
    }
}
```

> 路径是 `/get_SystemStatus`，**没有 `/api` 前缀**。

### `/api/pluse_to_target`

- **方法：** `POST`
- **描述：** 下发双轴运动命令，两轴各自独立评估、独立下发。

**请求参数：**

```json
{
    "RA": {
        "steps": 114514,
        "dir": 0
    },
    "DEC": {
        "steps": 1145,
        "dir": 1
    },
    "tracking": true,
    "tracking_delay_us": 50000
}
```

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `RA.steps` | uint32 | 否 | RA 轴定位脉冲数；`0` 表示跳过定位段 |
| `RA.dir` | uint32 | 否 | `0` = 工作方向（`DIR_WORK`），`1` = 初始化方向（`DIR_INIT`） |
| `DEC.steps` | uint32 | 否 | DEC 轴定位脉冲数；`0` 表示跳过 DEC 轴 |
| `DEC.dir` | uint32 | 否 | 同上 |
| `tracking` | bool | 否 | 仅对 RA 有效。`true` 表示 RA 定位完成后继续沿 `DIR_WORK` 持续跟踪；DEC 恒为 `false` |
| `tracking_delay_us` | uint32 | 否 | 可选，RA 跟踪段半步周期（µs）；未传或为 `0` 时使用固件默认值 `Stepper_RA_TrackingHalfPeriodUs` |

**说明**

- `dir` **只接受 0 和 1**，其他值返回 `400`。停止请用 `/api/stop_moving`，不要靠 `dir`。
- 若 `RA.steps == 0 && !tracking && DEC.steps == 0`（没有任何轴需要动作），返回 `400`。
- 寻星定位段使用 `Stepper_*_StepHalfPeriodUs`；定位完成后的 RA 跟踪段固定沿 `DIR_WORK` 运行，速率由 `tracking_delay_us`（或 `Stepper_RA_TrackingHalfPeriodUs`）决定。

**响应（至少一轴被接受）：** `200`

```json
{
    "status": "moving",
    "RA": "moving",
    "DEC": "idle"
}
```

`RA` / `DEC` 字段取值：下发了请求的轴返回 `"moving"`（已接受）或 `"busy"`（该轴忙）；未请求动作的轴返回其当前状态（`"idle"` / `"slewing"` / `"tracking"`）。

**响应（所有请求的轴都被拒绝）：** `409`

```json
{
    "status": "busy",
    "RA": "busy",
    "DEC": "busy"
}
```

**错误**

| 码 | 场景 |
|---|---|
| `400` | JSON 非法 / `dir` 不是 0 或 1 / 未请求任何轴运动 |
| `409` | 所有请求的轴都忙 |
| `409` | OTA 升级进行中（正文为纯文本 `OTA in progress`） |

### `/api/start_tracking`

- **方法：** `GET`
- **描述：** 独立启动 RA 轴恒星时跟踪（固定沿 `DIR_WORK` 方向持续运行）。
- **请求参数：** 可选 Query 参数 `delay_us`（半步周期 µs，未传或 `<= 0` 时使用 `Stepper_RA_TrackingHalfPeriodUs`），例如 `GET /api/start_tracking?delay_us=50000`。
- **响应：** `200`

```json
{
    "status": "tracking",
    "RA": "tracking",
    "delay_us": 50000
}
```

- **错误：**
  - `409`：RA 轴当前忙（返回 `{"status": "busy", "RA": "<当前状态>"}`），或 OTA 升级进行中（纯文本 `OTA in progress`）。

### `/api/stop_moving`

- **方法：** `GET`
- **描述：** 停止全部电机的运动。
- **请求参数：** 无
- **响应：** `200`

```json
{
    "status": "stopped"
}
```

无论当前是否有电机在动，都返回这个结果。

### `/api/set_current_motor_position`

- **方法：** `POST`
- **描述：** 在电机处于 `idle` 状态时，初始化/标定 RA 与/或 DEC 轴的当前绝对步数位置（供归零或同步使用）。
- **请求参数：**（`RA` 和 `DEC` 至少传一个 int32 整数）

```json
{
    "RA": 0,
    "DEC": 0
}
```

- **响应（请求修改的轴全部更新成功）：** `200`

```json
{
    "status": "OK",
    "RA": {
        "position": 0,
        "updated": true
    },
    "DEC": {
        "position": 0,
        "updated": true
    }
}
```

- **错误：**
  - `400`：JSON 非法，或未提供 `RA` / `DEC` 整数字段；
  - `409`：目标轴正在运动（响应 JSON 中 `status` 为 `"busy"`，对应轴 `updated` 为 `false`），或 OTA 升级进行中。

### `/api/get_motor_status`

- **方法：** `GET`
- **描述：** 获取 RA 与 DEC 轴当前的步数位置、三态状态与运行标志。
- **请求参数：** 无
- **响应：** `200`

```json
{
    "RA": {
        "position": 12000,
        "status": "tracking",
        "running": true
    },
    "DEC": {
        "position": -4500,
        "status": "idle",
        "running": false
    }
}
```

## 错误代码

* 400 Bad Request：请求参数不完整、类型错误、取值越界或 JSON 非法。
* 409 Conflict：电机忙，或 OTA 升级进行中。
* 415 Unsupported Media Type：不支持请求数据的媒体格式（预留，当前未使用）。
* 500 Internal Server Error：接口未实现或已废弃。
* 503 Service Unavailable：传感器数据尚未就绪。

## 已知问题

1. **错误响应类型不一致**：个别错误分支正文为纯文本（如 `OTA in progress`、`Invalid JSON`），前端处理非 200 响应时需兼容纯文本。
2. **`/api/get_ap_config` 明文返回密码**。
3. **三条接口缺 `/api` 前缀**：`/get_SystemStatus`、`/get_EfuseMac`、`/get_ChipDiagnostics`。
4. **不支持分片请求体**：超过单个回调分片的 body 会解析失败。
5. **WebSocket 不可用**：`/ws` 已声明但未注册到服务器。
6. **暂未提供原生绝对定位接口**：目前运动控制仅提供相对步数接口（`/api/pluse_to_target`），后续可结合步数计数补充 `/api/move_to`；另外急停使用 `forceStopAndNewPosition()` 直接清空硬件脉冲队列，可能引入少量步数计数误差。
7. **Flash 空间紧张**：升级至 `espressif32 9.0.0` 后默认 4MB 分区下 Flash 占用约 90.9%，后续新增功能前建议调整分区表。

## 版本历史

* v1.0.0:初始版本，包含基础接口 `/get_status`、`/get_config`、`/get_time` 和 `/get_gps`以及 `/set_status`、`/set_config`、`/set_time` 和 `/set_gps`。
* v1.0.1：新增 `/get_coordinate`、`/move_relative`和 `/move_absolute`三个接口
* v1.0.2：更新了 `/move_relative`和 `/move_absolute`两个接口调用时电机忙碌状态下的返回json
* v1.0.3：新增了 `/get_EfuseMac`接口，用于获得esp32设备的唯一id。
* v1.1.0：新增了 `/get_RA_DEC_Float`、`/get_RA_DEC_HDMS`、`/set_RA_DEC_Float`和 `/set_RA_DEC_HDMS`四个接口。删除了 `/get_coordinate`、`/move_relative`和 `/move_absolute`。
* v1.1.1：新增了 `/get_TiltFusion`接口，用于获取当前相机的空间姿态。
* v1.1.2：调整了HTTP_GET部分的路由，优化代码可读性和维护性。在Configuration.h头部的注释部分补充了DM542C驱动的细分表。按照FreeRTOS的文档建议，调整了 `task_Move_RA`和 `task_Move_DEC`的 `parameters`传递方式。
* v1.1.3：新增了 `/update`接口的备忘说明。
* v1.1.4：新增了 `/get_ChipDiagnostics`，用于获取当前ESP32芯片的相关参数。新增了`/get_SystemStatus`，用于获取当前系统状态。
* v2.0.0 重构了部分API以适应新架构，当前计算量将从后端转移至前端本地,由计算得出需要向后端传递的脉冲量驱使点击运动，当前API设计的问题：
    -如何在前端实现电机步数同步（得出电机现有位置）
    -如何初始化电机位置
    -是否提供同步API以纠正可能的手工调整或自然扰动
    -是否提供手动同步API
* **v3（2026.11.18）**
  - 步进控制改用 FastAccelStepper，脉冲由 RMT 硬件产生，不再由任务软件翻转
  - 停止改为"入队 + 同步断脉冲"，不再有约 20 ms 的残余脉冲
  - 修复双轴命令互相牵连的问题（原 `&&` 短路会让 DEC 收不到命令）
  - 字段统一为 `steps`（原 RA 为 `step`、DEC 为 `steps`）
  - `dir` 增加校验，只接受 0/1；停止改用 `/api/stop_moving`
  - `pluse_to_target` 响应增加 `RA` / `DEC` 字段，说明各轴结果
  - OTA 期间拒绝运动命令
  - `set_ap_config` 增加 ssid / 密码校验
  - SPIFFS 接口改为互斥量串行化，读失败可被上层识别
  - `/api/get_TiltFusion` 修复（此前恒返回 503）
* **v3.1（2026.12.01）**
  - 完成 `espressif32 9.0.0`（`framework-arduinoespressif32 4.0.0` / ESP-IDF 6.x / GCC 15.2.0）兼容性验证与编译通过
  - 实现 4 个原未实现接口：`/api/get_status`、`/api/get_motor_status`、`/api/set_current_motor_position`、`/api/start_tracking`
  - 区分寻星速度与恒星时跟踪速度：新增 `Stepper_RA_TrackingHalfPeriodUs` 默认占位常量，`/api/pluse_to_target` 支持可选 `tracking_delay_us`，`/api/start_tracking` 支持可选 `?delay_us=`
  - 修复 RA 反向寻星后自动跟踪方向错误的问题（定位后跟踪强制使用 `DIR_WORK`）
  - 步进轴状态升级为三态（`idle` / `slewing` / `tracking`），并过滤 `steps=0` 的无效空轴下发
  - 修复 `/api/set_ap_config` 缺省字段转 `"null"`、`ssid > 32` 漏检、未检查 SPIFFS 写入结果的问题，并改为延迟 500 ms 重启 AP 避免截断 HTTP 200 响应
  - 全项目 `src/` 代码注释统一替换为英文
