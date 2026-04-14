# STM32 全链路验证与优化回归报告（2026-04-14）

## 1. 变更落地情况

- 新增自动化验证脚本：
  - `host_pc/verify_common.py`
  - `host_pc/smoke_uart.py`
  - `host_pc/control_verify.py`
  - `host_pc/iap_verify.py`
  - `host_pc/long_run.py`
- 固件性能打点与优化已落地（并通过编译）：
  - `App/Comm/comm_task.c/.h`
  - `App/Comm/comm_config.h`
  - `App/Comm/phy.h`
  - `App/Comm/phy_uart.c`
  - `App/Comm/transport.c`
  - `App/Comm/protocol.c/.h`
  - `App/Comm/protocol_reg.c/.h`
- 上位机寄存器常量同步：
  - `host_pc/registers.py`
  - `host_pc/web/src/protocol/registers.ts`

## 2. 构建与烧录结果

- 主程序构建：`build/Debug/BXI_Hand_Motor.elf` 成功  
- Bootloader 构建：`Bootloader/build/Debug/BXI_Hand_Motor_Bootloader.elf` 成功  
- OpenOCD 烧录 Bootloader：`Verified OK`  
- OpenOCD 烧录主程序：`Verified OK`  
- 生成 IAP 测试 bin：`build/Debug/BXI_Hand_Motor.bin` 成功

## 3. 自动化功能验证执行记录（COM18，复测）

执行命令：

- `python host_pc/com18_listener.py --port COM18 --baud 1000000 --seconds 6`
- `python host_pc/smoke_uart.py --port COM18 --baud 1000000`
- `python host_pc/control_verify.py --port COM18 --baud 1000000`
- `python host_pc/iap_verify.py --port COM18 --baud 1000000 --fw build/Debug/BXI_Hand_Motor.bin --from-app`
- `python host_pc/long_run.py --port COM18 --baud 1000000 --seconds 10`

结果：

- `com18_listener`: 通过（观察到 `Hello World` 每秒稳定输出，6 秒 6 条）
- `smoke_uart`: 失败（`wait frame timeout 1.000s`）
- `control_verify`: 失败（`wait frame timeout 1.200s`）
- `iap_verify`: 失败（`wait frame timeout 2.000s`）
- `long_run`: 失败（`samples=0 err=1`，无有效样本）

产生日志：

- `host_pc/logs/smoke_uart_20260414_153547.jsonl`
- `host_pc/logs/control_verify_20260414_153548.jsonl`
- `host_pc/logs/iap_verify_20260414_153549.jsonl`
- `host_pc/logs/long_run_20260414_153552.jsonl`
- `host_pc/logs/smoke_uart_*.jsonl`
- `host_pc/logs/control_verify_*.jsonl`
- `host_pc/logs/iap_verify_*.jsonl`
- `host_pc/logs/long_run_*.jsonl`

## 4. 性能优化实现摘要

- 限制 `CommTask_OnTick` 单次处理预算，降低中断峰值抖动：
  - `COMM_TICK_UART_BUDGET`
  - `COMM_TICK_RTT_BUDGET`
- 加入通信路径轻量统计：
  - tick 计数、UART/RTT 字节累计、每 tick 字节峰值、tick 峰值时长
  - UART RX overflow、TX drop、协议帧处理峰值时长
- CRC 优化：
  - `transport.c` CRC16 改查表
  - `protocol.c` FW CRC32 改查表
- Bootloader IAP 写 Flash 优化：
  - 减少 `HAL_FLASH_Unlock/Lock` 频率，改为会话内保持打开并在结束路径关闭
- Tx 入队临界区缩短：
  - `Phy_Uart_TxPush` 改为按字节短临界区，降低长关中断窗口

## 5. 当前阻塞与建议（最新）

当前自动化验证仍阻塞在“COM18 无协议应答”。当前已确认串口 TX 可持续输出（`Hello World` 连续），因此问题更聚焦在“上位机到设备 RX 路径 / 协议栈接收链路”。建议按顺序排查：

1. 使用串口工具发送已知 `PING` 帧，观察是否有任意协议回复。  
2. 在 `Phy_Uart_RxPop` 前后增加计数（已收字节、溢出计数），确认 RX DMA 是否收到主机数据。  
3. 若经 RS485，重点确认 RE/DE 使能时序与默认接收态。  
4. 排查是否存在其他任务长期关中断导致 RX 中断/DMA 回调被饿死。  
5. 保持验证脚本串行执行，避免并发打开 COM 造成 `PermissionError(13)` 干扰判读。

## 6. 结论

- 计划中的“脚本闭环 + 打点 + 优化代码”已完成并可编译烧录。  
- 本轮复测确认串口持续打印正常，但协议自动化验证仍无应答，说明“链路可发”与“协议可通”之间仍有接收路径或协议层阻塞。  
- 下一步应优先抓取 `phy/transport` 接收计数与状态，再复跑四个脚本形成最终通过报告。

## 7. 本次执行（15:46 后）新增结果

### 7.1 环境与联调

- 工具链检查通过：`cmake/ninja/arm-none-eabi-gdb/openocd/python` 可用。  
- `COM18` 存在且可打开。  
- OpenOCD + GDB 验证通过：
  - 主程序可 `load`，并在 `Core/Src/main.c` 的 `main` 断点命中；
  - Bootloader 可 `load`，并在 `Bootloader/Core/Src/main.c` 的 `main` 断点命中。

### 7.2 功能验证复跑（串行执行，避免端口抢占）

- `smoke_uart.py`：失败（`wait frame timeout 1.000s`）  
- `control_verify.py`：失败（`wait frame timeout 1.200s`）  
- `iap_verify.py`：失败（`wait frame timeout 2.000s`）  
- `long_run.py`：失败（`samples=0 err=1`）

### 7.3 新增取证脚本与证据

- 新增脚本：`host_pc/debug_uart_path.py`  
- 脚本行为：发送 200 个 `PING` 帧，并通过 GDB 读取前后计数器差值：
  - `CommTask_GetUartBytesTotal()`
  - `Transport_GetRxErrorCount()`
  - `Phy_Uart_GetRxOverflowCount()`
- 实测结果：
  - `delta uart_bytes = 0`
  - `delta rx_err = 0`
  - `delta rx_ovf = 0`
- 结论：固件协议层未收到来自 `COM18` 的任何 RX 字节，当前阻塞点位于“物理接收路径之前/之上”（线序、收发使能、端口映射、外设拓扑）。

### 7.4 低风险性能优化（已落地）

- 文件：`App/Comm/phy_uart.c`
- 变更：`Phy_Uart_TxPush()` 由“逐字节短临界区”改为“单次容量检查 + 分段 memcpy 入队 + 一次性更新 head”
- 目的：
  - 减少临界区切换开销；
  - 降低高频帧发送时 CPU 负担；
  - 保持环形缓冲与 DMA 发送模型不变，控制改动风险。
- 构建结果（优化后）：
  - `RAM: 11544 B (35.23%)`
  - `FLASH: 28068 B (28.55%)`

### 7.5 下一步硬件排查（按优先级）

1. 核实 `USB-串口` 的 TX/RX 与 MCU `PA3/PA2` 是否交叉连接且共地。  
2. 若走 RS485，确认 DE/RE 默认接收态，且发送后及时回到接收态。  
3. 用示波器/逻辑分析仪观察 `PA3` 是否有来自 PC 的波形。  
4. 将上位机串口改接到板载 ST-LINK VCP（若可用）做 A/B 对照。  
5. 一旦 `debug_uart_path.py` 看到 `delta uart_bytes > 0`，立刻复跑四个自动化脚本完成闭环验收。
