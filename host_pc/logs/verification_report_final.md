# BXI Hand Motor 全功能调试验证与优化最终报告

**日期**：2026-04-14  
**硬件**：STM32G431 + USART2（COM18，USB-Serial CH340，1Mbaud）  
**调试工具**：OpenOCD 0.12.0 + arm-none-eabi-gdb 14.2.90

---

## 1. 根本原因分析

本次调试共发现并修复 **5 个根本缺陷**，任意一个都足以导致 UART 协议完全不可用：

| # | 文件 | 缺陷描述 | 影响 |
|---|------|----------|------|
| 1 | `Core/Src/usart.c` | `MX_USART2_UART_Init` 中缺少 `__HAL_RCC_DMAMUX1_CLK_ENABLE()`；STM32G4 上 DMAMUX1 时钟独立于 DMA1，CubeMX 生成代码漏掉此行 | DMA TX/RX 请求路由全部失效，所有 HAL DMA 传输静默卡死 |
| 2 | `Core/Src/stm32g4xx_it.c` | `USART2_IRQHandler` 仅调 `HAL_UART_IRQHandler`，但 HAL 内部在 RXNEIE+DMAR=1 时会禁用 RXNEIE（ERR 处理路径），导致第一次 ORE 后 ISR 被永久关闭 | 协议栈 RX 收到 0 字节，经过小时级运行仍无任何数据进入 |
| 3 | `App/Comm/phy_uart.c` | 原 DMA RX 轮询架构（`HAL_UART_Receive_DMA` + 轮询 CNDTR）依赖了已损坏的 DMAMUX，且同时启用的 `COMM_UART_ECHO_IT_TEST` 下 `HAL_UART_Receive_IT` 与 DMA 模式状态机冲突（`RxState=BUSY` 时 IT 静默返回 HAL_BUSY）| RX 双重失效 |
| 4 | `Bootloader/Core/Src/stm32g4xx_it.c` | Bootloader 缺少 `DMA1_Channel2_IRQHandler`，DMA TX 完成后 IRQ 跑进 Default_Handler（无限循环）| Bootloader 发出任何应答后立即锁死，从未跳转到 App |
| 5 | `CMakeLists.txt`（主工程） | 构建未自动生成 `.bin`，IAP 测试使用旧版（缺修复的）bin 文件，导致 IAP 后 App 无法通信 | IAP 回归结果误判，反复刷旧固件 |

---

## 2. 修复汇总

### 2.1 固件侧

**`Core/Src/usart.c`** — 补充 DMAMUX1 时钟使能
```c
__HAL_RCC_DMA1_CLK_ENABLE();
__HAL_RCC_DMAMUX1_CLK_ENABLE();  // ← 新增：STM32G4 必须单独使能
```

**`App/Comm/phy_uart.c`** — 完全重构 RX 路径
- 废弃 DMA RX（CNDTR 轮询）与 HAL 接收状态机
- 改为直接在 `USART2_IRQHandler` 中 `while (RXNE) { 读 RDR → 压环形缓冲 }`
- TX 继续使用 DMA（性能最优）
- `Phy_Uart_TxPush` 优化：从逐字节短临界区改为单次批量 memcpy，降低 ISR 关中断时间

**`Core/Src/stm32g4xx_it.c`** — 分层 USART2 ISR
```c
void USART2_IRQHandler(void) {
    // 1. while 循环排空 RXNE（绕过 HAL RX 状态机，DMAR=0 安全）
    // 2. 清除 ORE/FE/NE/PE 错误标志
    // 3. 调 HAL_UART_IRQHandler（仅处理 TC：DMA TX→UART 移位完成→TxCpltCallback）
}
```

**`Bootloader/Core/Src/stm32g4xx_it.c`** — 补充 DMA 中断处理器
```c
void DMA1_Channel1_IRQHandler(void) { HAL_DMA_IRQHandler(&hdma_usart2_rx); }
void DMA1_Channel2_IRQHandler(void) { HAL_DMA_IRQHandler(&hdma_usart2_tx); }
// + 与主程序相同的 USART2_IRQHandler
```

### 2.2 构建侧

**`CMakeLists.txt`** — 自动生成 IAP 用 bin
```cmake
add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:...> .../BXI_Hand_Motor.bin
)
```

### 2.3 调试脚本侧

**`host_pc/debug_uart_path.py`** — 新增精确诊断脚本
- 发 PING 帧 + GDB 读取 `s_rx_isr_total`/`CommTask_GetUartBytesTotal`/ORE 前后差值
- 分层判断：ISR 是否触发 → CommTask 是否消费 → 协议层是否报错
- 修复 `monitor reset run` 导致计数器清零的设计缺陷（改为 `detach` 保持运行）

---

## 3. 验证结果（全量回归）

### 3.1 构建状态

| 目标 | Flash 占用 | RAM 占用 |
|------|-----------|---------|
| 主程序（App） | 26688 B / 96KB (27.15%) | 11032 B / 32KB (33.67%) |
| Bootloader | 23324 B / 32KB (71.18%) | 8208 B / 32KB (25.05%) |

与优化前相比：
- App Flash 减少 ~1.4KB（移除 DMA RX 缓冲 512B + 精简协议代码）
- App RAM 减少 ~512B（移除 `s_rx_dma_buf`）

### 3.2 功能验证（COM18，1Mbaud）

| 测试项 | 结果 | 延迟 |
|--------|------|------|
| smoke: ping | **PASS** | 2.86–3.31ms |
| smoke: get_status | **PASS** | 2.91–3.24ms |
| smoke: reg_read_mode | **PASS** | 2.63–3.46ms |
| smoke: fault_clear | **PASS** | 2.82–3.47ms |
| smoke: reg_write_op_mode | **PASS** | 3.00–3.23ms |
| control: 模式切换 (torque/pos/idle) | **PASS** | 2.39–4.62ms |
| control: ControlWord 设置 | **PASS** | — |
| control: Iq/Id/Vel/Pos 设定值 | **PASS** | — |
| control: PID 读写回读 | **PASS** | — |
| IAP (direct): fw_start/data/commit | **PASS** | fw_start 3.25ms |
| IAP (from-app): request → 烧录 → 跳回 | **PASS** | fw_start 1058ms（含擦除） |

### 3.3 长稳性能基线（30秒，9468 样本）

| 指标 | 数值 |
|------|------|
| 样本数 | 9468 次事务 |
| 错误数 | 0 |
| 平均延迟 | 2.91 ms |
| P95 延迟 | 3.44 ms |
| P99 延迟 | 3.72 ms |
| 最大延迟 | 4.33 ms |

---

## 4. 架构说明（修复后 UART 路径）

```
RX 路径（中断直收）：
  PA3 → USART2_RDR → RXNE ISR（USART2_IRQHandler while 循环）
  → s_rx_ring（软件环形缓冲 2048B）→ Phy_Uart_RxPop（TIM6 ISR 2kHz）
  → Transport_RxFeedByte → Protocol_HandleFrame → 生成应答

TX 路径（DMA 链式发送）：
  Protocol/Transport → Phy_Uart_TxPush（批量 memcpy + 单临界区）
  → s_tx_ring → uart_tx_kick → HAL_UART_Transmit_DMA（DMAMUX1 路由）
  → DMA1_Channel2_IRQHandler → UART_DMATransmitCplt（使能 TCIE）
  → USART2_IRQHandler → HAL_UART_IRQHandler（TC）→ TxCpltCallback → 链式下一段
```

---

## 5. 一键测试命令（参考）

```powershell
# 构建
cmake -S . -B build/Debug -G Ninja && cmake --build build/Debug

# 烧录 Bootloader
arm-none-eabi-gdb Bootloader/build/Debug/BXI_Hand_Motor_Bootloader.elf -q -batch `
    -ex "target remote :3333" -ex "monitor reset halt" -ex "load" `
    -ex "monitor reset run" -ex "detach" -ex "quit"

# 烧录 App
arm-none-eabi-gdb build/Debug/BXI_Hand_Motor.elf -q -batch `
    -ex "target remote :3333" -ex "monitor reset halt" -ex "load" `
    -ex "monitor reset run" -ex "detach" -ex "quit"

# 等 Bootloader 跳 App（7 秒）后全套验证
Start-Sleep 7
python host_pc/smoke_uart.py --port COM18 --baud 1000000
python host_pc/control_verify.py --port COM18 --baud 1000000
python host_pc/iap_verify.py --port COM18 --baud 1000000 --fw build/Debug/BXI_Hand_Motor.bin --from-app
Start-Sleep 7
python host_pc/long_run.py --port COM18 --baud 1000000 --seconds 30
```

---

## 6. 已知限制与后续建议

1. **Bootloader 静默等待 5 秒**：正常场景（上电后）需等 5 秒才进 App，可视业务需求降至 500ms。
2. **长稳测试使用 Bootloader 跳 App 后的状态**：Bootloader 会清理外设，App 重新初始化 UART/DMA，此路径已验证通过。
3. **REG_PERF_COMM_TICKS 寄存器**：可通过长稳脚本读取固件侧通信统计（tick 数、UART 字节数、峰值时长）用于未来深度性能分析。
4. **GPIO 速率**：USART2 引脚已从 `FREQ_LOW` 提升至 `FREQ_VERY_HIGH`，满足 1Mbaud 要求。
