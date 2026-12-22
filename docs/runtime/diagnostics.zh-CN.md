# 诊断与串口调试

## 职责与所有权

Log 用于立即阅读的重要事件，Diagnostics 用于当前状态与计数。UART 继续使用 RT-Thread Console；FinSH/MSH 负责命令分词；ULog 负责过滤、格式化与异步输出。不引入自研 Logger、Shell、UART 协议或打印队列。

平台无关 diagnostics 库只依赖公共 contracts。应用静态持有 diagnostics 并绑定 Runtime；Core 不依赖 diagnostics。调用者必须串行化全部修改与快照复制，未绑定时观测为空操作。Host 可在没有 RT-Thread、LVGL、SDK 的环境中复用接口。

生产端口用 RT-Thread 优先级互斥锁短时复制 owner 计数，该状态锁为 `hmi_execution_state_lock`。MSH 在状态锁内复制快照与信号，随后在发布锁外格式化并输出 UART，独立命令锁保护查询缓冲。查询不采样设备、不发送 CAN。运行时线程独占 Core 与协议适配器；LVGL UI、CAN TX 与看门狗各在自己的线程。UI 只在成功呈现后递增看门狗心跳。板端查询使用已发布副本，不并发读取活动 Core 状态。线程细节见 runtime-production.zh-CN.md。

## 计数与快照语义

Runtime 与板级 driver 计数描述不同边界。Runtime 记录 accepted、dispatched、malformed、unrouted 与 decode_failed 帧；Runtime 连接变化推进 generation。板级 CAN 诊断记录物理 bus RX、driver TX 成功/失败和原生 drop。队列准入与 driver completion 独立，均不证明远端应用接受。按明确观察窗口比较增量。

CAN 诊断在启动时从板端采样，之后发布阶段最多每 100 ms 采样一次。`board_available` 区分已配置总线与仅通过 Runtime 计数得知的状态；`rx_seen` 与 `tx_seen` 控制最近活动时间的显示。age 用无符号毫秒差，适用范围为一个 uint32 时钟周期。不可用字段明确报告为 unavailable，而不是零值。原生驱动可用时，快照还包含控制器状态、总线错误类型计数、驱动收发帧计数，以及只读硬件快照（模式、状态、TEC、REC、最后错误码）。

signal 查询在状态锁内读取已发布的 Domain 快照并复制值。key 使用 canonical 名称，key/unit 借用不可变 Product catalog 的生命周期。age 用无符号毫秒差，适用范围为一个 uint32 时钟周期；UNKNOWN 明确显示，其数值 age 不能当作已收到数据的证明。读取诊断或计数不改变 Domain revision，也不修改车辆设置。

## 日志策略

各组件通过原生 ULog tag 记录重要事件：`hmi.boot`、`hmi.board`、`hmi.can`、`hmi.wdog`，LVGL 日志回调使用 `hmi.ui`。`hmi_debug_lvgl_log_init()` 在 LVGL 初始化后、创建对象前注册该回调。Debug 遵循原生 ULog 设置，现有 SDK 使用异步 Console 输出。诊断查询可与 Log 在串口上交错，raw capture 保留真实字节。

不提供结构化 Trace 历史、Trace 消费或按 owner 复制的日志缓冲。不采集 UI 或 Touch 计数，也不挂钩 LVGL flush 事件和输入回调。

### 运行事件

`hmi.exec` 在启动失败时给出阶段。动作丢弃、发送队列满、畸形帧和解码失败共用 `event=runtime` 累计摘要。驱动接收丢弃和错误计数变化按总线输出 `event=rx`，同时给出错误增量、控制器状态、错误类型分类（ACK、位、格式、填充、CRC、发送方向）和只读硬件快照（模式、状态、TEC、REC、最后错误码）。两类摘要在诊断采样点检查，共用 10 秒限频窗口。发送失败按总线分别限频，首次成功写入后记录 `event=tx result=recovered`。通过 `hmi_exec`、`hmi diag` 和 `hmi can` 核对当前计数。系统 UTC 时钟状态由 `hmi.rtc` 的 `source=system` 标识。

## MSH 查询

```text
hmi info
hmi diag
hmi_exec
hmi can
hmi can 1
hmi signal vehicle.speed
```

未知或多余参数只显示 usage，不修改状态。`hmi diag` 输出 Runtime 与两条总线摘要；`hmi can` 输出全部总线，`hmi can 1` 选择单条。`hmi_exec` 输出运行时线程轮次与 CAN 发送计数。signal 不存在时明确报告；Demo 已知 key 为 vehicle.speed。`info` 输出 Product、platform SHA、SDK SHA、LVGL 版本、board、编译日期/时间、显示版本与 uptime。CAN capture 预留为后续有界静态过滤缓冲（bus/id/count），没有无限实时 dump，也不在 RX callback 同步打印 UART。

SCons 通过 tools/build_identity.py 自动生成身份。生成的头文件还会以 HMI_BUILD_PRODUCT 记录选中的 Product（取清单 identity.id，否则取 hmi_product_t.id），并以 HMI_BUILD_PRODUCT_REVISION 记录其版本，因此归档的头文件本身就能说明镜像由哪个 Product 组成。干净仓库输出完整 SHA，dirty 仓库附加源码/状态指纹，包含未忽略的未跟踪源码；板名从 Kconfig 规范化。源码身份与镜像 SHA256 共同绑定证据，只有日期不足以识别镜像。仓库不可访问时显示 unavailable。SDK 可能因其他私有子模块脏而带标记，不得为了去掉标记清理其他任务的文件。

## Host 采集与证据

```sh
python -m pip install -r tools/serial/requirements.txt
python tools/serial/hmi_serial.py --port /dev/ttyUSB0 capture evidence/serial.log
python tools/serial/hmi_serial.py --port /dev/ttyUSB0 command "hmi info" --output evidence/info.txt
python tools/serial/hmi_serial.py --port /dev/ttyUSB0 command "hmi diag" --output evidence/diag.txt
python tools/serial/hmi_serial.py --port /dev/ttyUSB0 command "hmi can" --output evidence/can.txt
```

Windows 将 /dev/ttyUSB0 替换为明确的 COM 口。安装依赖与运行工具使用同一 Python 解释器。文件追加原始字节，保留 ANSI 与非法 UTF-8，不解读协议成功与否。capture 直到 Ctrl-C 或 --duration；command 收到数据后等待 --idle 静默，最长 --timeout，无响应退出失败。只有命令回显不等于执行成功。打开设备前设置控制线为 inactive，但 DTR/RTS 连到 reset 时仍需注意适配器与 OS 行为。

同一板端串口只能由一个进程持有：先停止 capture，再逐个执行 command，或使用能记录整个会话的外部终端。不要并发运行示例的 capture 与 command。采集 boot 时先启动 capture，再由操作者复位开发板，保存完整 boot 和每条命令响应。工具不会隐式烧录或重启。

烧录前按 SDK 项目管理规则预约共享开发板并记录恢复镜像。将精确的生成镜像复制到 evidence，保存 SHA256（PowerShell Get-FileHash 或 Linux sha256sum）、生成身份头、.config、image/map/ELF 与 SDK/platform revision。之后从实板获得 boot log、info.txt、diag.txt、can.txt 与已知 signal 响应，并在相应 Mixed 镜像运行 CAN fixture。禁止从 Host fixture 伪造板端日志。

## 验证与限制

HOST_PASS 要求纯框架构建与架构门禁通过。诊断查询格式、MSH 前端、串口工具与构建身份没有专门的 Host 测试，在实板检查。Linux 为默认 CI。

IMAGE_READY 要求当前 SDK 固件构建与产物哈希；BOARD_PASS 还须与该镜像绑定的物理 boot/MSH/fixture 证据。没有可用板端串口时报告 BOARD_NOT_RUN。不提供结构化 Trace 历史、coredump、网络日志、自研 UART parser 或无关 Demo 页面。

相邻架构见 [RT-Thread adapter](../../platform/rtthread/README.zh-CN.md) 与[协议契约](protocols.zh-CN.md)。
