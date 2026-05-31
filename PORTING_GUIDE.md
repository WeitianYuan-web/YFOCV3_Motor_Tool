# STM32G4 通讯与固件更新 (IAP/OTA) 移植指南

这份详细的移植指南将帮助您将本项目的**通讯协议栈（UART/RTT）**以及**固件更新（IAP/OTA）功能**移植到其他 STM32G4 平台项目中。

整个系统架构的特点为：**绕过 HAL 库接收状态机使用原生 RXNE 中断接收数据（软件环形队列） + TX DMA 链式分片发送 + 定时器轮询解析协议 + TAMP 备份寄存器传递 IAP 请求**。

以下是具体的移植步骤：

## 1. 移植前准备：文件与依赖拷贝

在新项目（目标项目）中，需要将本项目涉及通讯和 IAP 相关的核心文件原封不动地拷贝过去。

**需要拷贝的文件夹和文件：**
- `App/Comm/` 文件夹（包含所有通讯协议栈文件：`comm_config.h`, `comm_task.c/.h`, `phy.h`, `phy_uart.c/.h`, `phy_rtt.c/.h`, `protocol.c/.h`, `protocol_reg.c/.h`, `transport.c/.h`）
- `Core/Src/boot_iap_request.c` 和 `Core/Inc/boot_iap_request.h`（负责向 Bootloader 传递软复位魔数的接口）
- `Core/Inc/boot_layout.h`（包含了 Bootloader 与 App 之间的内存布局定义）

**注意第三方依赖：**由于底层包含了 RTT 物理层（`phy_rtt.c`），如果新项目需要 RTT 通讯，请确保已经包含了 **SEGGER_RTT** 相关源文件。如果不使用 RTT，可在新项目中将 `phy_rtt.c` 从编译中剔除，并将 `CommTask_OnTick()` 中的 RTT 读取逻辑注释掉。

---

## 2. STM32CubeMX 硬件配置

在目标项目的 CubeMX 中进行如下配置，以支撑物理层的工作：

### 2.1 串口 (USART) 与 DMA 配置
项目中默认使用 `USART2`，如果是其他串口请按需修改（见后文说明）。
- **Basic Configuration**: 设定好所需的波特率、8 Bits、无校验、1 Stop bit。
- **当前工程默认波特率**: `1000000`（上位机与下位机需保持一致）。
- **NVIC Settings**: 勾选 `USARTx global interrupt`（**开启串口全局中断**）。
- **DMA Settings**: 
  - 添加 `USARTx_TX`，模式设置为 `Normal`（单次模式），开启内存地址递增（Memory Increment）。
  - **不要添加 RX DMA**。因为本项目为了极致响应和避免 ORE 错误，采用纯 RXNE 寄存器直接读取的软环形缓冲，避开了 HAL 库的 RX 状态机。

### 2.2 定时器 (TIM) 配置
通讯任务（`CommTask_OnTick`）运行在定时器中断中，负责轮询处理 RX 队列中的数据。项目中默认使用 `TIM6`。
- **Parameter Settings**: 配置预分频器 (Prescaler) 和计数值 (Counter Period)，使得定时器频率为 **2kHz (每 0.5ms 一次中断)**。
- **NVIC Settings**: 勾选 `TIM6 global interrupt` 并**开启中断**。

### 2.3 电源与 RTC (IAP 请求需要)
系统复位进入 Bootloader 时，需要通过备份寄存器保留状态（系统掉电复位清空，只有 Vbat 或后备域供电时保留，或在软复位时保留）。
- 确保系统时钟或电源配置中没有干涉到后备域，或者确保在代码里可以通过 `HAL_PWR_EnableBkUpAccess()` 开启后备区域访问。

---

## 3. 代码修改与适配

将文件加入目标工程编译后，需要对部分外设绑定代码和中断入口进行修改。

### 3.1 适配目标串口实例 (`phy_uart.c`)
如果目标项目使用的不是 `USART2`（比如 `USART1`），需要全局替换 `phy_uart.c` 中硬编码的实例：
1. 将 `#include "usart.h"` 中引用的 `extern UART_HandleTypeDef huart2;` 替换为目标串口句柄（如 `huart1`）。
2. 将代码中所有的 `USART2` 替换为 `USART1`，`huart2` 替换为 `huart1`。
3. 同理，确保在 `stm32g4xx_it.c` 中的中断处理函数也对应修改。

### 3.2 中断接管修改 (`stm32g4xx_it.c`)
由于本项目**高度定制了串口接收中断**，您必须手动修改 `stm32g4xx_it.c` 中对应串口的中断服务函数。

找到您的串口全局中断处理函数（例如 `USART2_IRQHandler`），**删除 CubeMX 自动生成的默认代码**，替换为以下定制代码：

```c
/* 在 stm32g4xx_it.c 顶部包含头文件 */
#include "phy_uart.h"

/**
 * @brief USART2 全局中断——手动排空 RXNE 寄存器，结合 HAL 处理其余标志
 */
void USART2_IRQHandler(void)
{
  uint32_t isr = READ_REG(huart2.Instance->ISR);

  /* 1. 先排空所有已到达字节，直接推入软件环形缓冲区 */
  while ((isr & USART_ISR_RXNE_RXFNE) != 0U) {
    uint8_t b = (uint8_t)(READ_REG(huart2.Instance->RDR) & 0xFFU);
    Phy_Uart_RxIsrByte(b);
    isr = READ_REG(huart2.Instance->ISR);
  }

  /* 2. 清除 RX 错误标志（ORE / FE / NE / PE）避免 HAL 错误回调关闭接收 */
  if ((isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE)) != 0U) {
    if ((isr & USART_ISR_ORE) != 0U) {
      Phy_Uart_RxIsrOre(); // 统计过载溢出错误
    }
    WRITE_REG(huart2.Instance->ICR,
              USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF);
  }

  /* 3. 将剩余标志（主要是 TC：DMA TX 完成标志）交给 HAL 处理 */
  HAL_UART_IRQHandler(&huart2);
}
```

### 3.3 定时器轮询任务接入 (`comm_task.c`)
在目标项目中，找到处理定时器溢出的回调函数（通常在 `main.c` 或您自己的中断回调文件中），并在其中调用 `CommTask_OnTick()`：

```c
/* 包含头文件 */
#include "comm_task.h"

/**
 * @brief 定时器周期回调，用于驱动通讯协议栈轮询
 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6) { // 替换为 CubeMX 中您实际使用的定时器
    CommTask_OnTick();
  }
}
```

### 3.4 `main.c` 初始化接入
在进入主循环前，初始化通讯任务并打开全局中断。

```c
/* USER CODE BEGIN Includes */
#include "comm_task.h"
/* USER CODE END Includes */

int main(void)
{
  /* ... HAL_Init, SystemClock_Config, MX_Init ... */

  /* USER CODE BEGIN 2 */
  Comm_Init(); // 启动通讯层（包含UART配置、RTT配置以及定时器中断开启）
  
  // 确保全局中断被打开
  if (__get_PRIMASK() != 0U) {
    __enable_irq();
  }
  /* USER CODE END 2 */

  while (1)
  {
    /* ... 业务代码 ... */
  }
}
```

---

## 4. Bootloader IAP 机制说明

本项目的 IAP（在应用编程）逻辑非常轻量，它通过 `Core/Src/boot_iap_request.c` 维护了一套软件复位跳入 Bootloader 的握手机制。如果目标项目要完美支持 OTA，需要满足以下流程：

1. **上位机发送进入 IAP 请求**：通过串口协议下发特定命令。
2. **App 标记并软复位**：
   收到请求后，协议栈调用 `BootIapRequest_ArmForResetAfterAck()` 准备复位。
   通讯定时器在下一次 `CommTask_OnTick()` 调用 `BootIapRequest_PollExecute()` 时，会等待串口 TX 发送完毕，然后向 `TAMP->BKP15R` （备份寄存器 15）写入**魔数（`0xB00710AD`）**，并执行 `NVIC_SystemReset()`。
3. **Bootloader 端的配合工作（需要开发者在自己的 Boot 源码中实现）**：
   目标板重启进入 Bootloader，在 Bootloader 决定是否要静默跳转到 App 之前，**必须先读取** `TAMP->BKP15R`。
   - 如果读到的值为 `0xB00710AD`：说明是 App 故意软复位上来要更新固件的。此时 Bootloader 需要**清空该寄存器（写 0）**，并**停留在 Bootloader 等待上位机下发固件**，不要跳转 App。
   - 如果读到的值为其他值：说明是正常的断电上电，Bootloader 可执行静默等待，超时未收到连接请求则直接跳转 App。

---

## 5. Bootloader 固件信息与内存布局

为实现 IAP 功能，目标项目必须区分 **Bootloader** 和 **应用程序 (App)** 两个独立的工程。
参考 `Core/Inc/boot_layout.h` 的内存布局设定：

* **Flash 总容量**：128KB（STM32G431xx 为例）
* **Bootloader 区**：32KB（占用 `0x08000000` 到 `0x08007FFF`）
* **App 应用程序区**：96KB（占用 `0x08008000` 到 `0x0801FFFF`）

Bootloader 的主要职责为：
1. 校验应用程序区的有效性（SP栈顶地址和Reset Vector）。
2. 在跳转到 App 之前，关闭所有中断、重置外设状态，并将中断向量表偏移寄存器（`SCB->VTOR`）指向 App 的起始地址（`0x08008000`）。
3. 跳转至 App 运行。

---

## 6. App 工程链接脚本修改

为确保 App 固件生成在正确的 Flash 地址，且不与 Bootloader 冲突，必须修改 App 工程的链接脚本（以 GCC 的 `.ld` 为例）：

在目标工程的 `STM32G4xxxx_FLASH.ld` 文件中，找到 `MEMORY` 块，并将 `FLASH` 的起始地址与长度修改如下：

```ld
/* 修改前 */
/* FLASH (rx)      : ORIGIN = 0x08000000, LENGTH = 128K */

/* 修改后 */
MEMORY
{
  RAM (xrw)      : ORIGIN = 0x20000000, LENGTH = 32K
  FLASH (rx)     : ORIGIN = 0x08008000, LENGTH = 96K
}
```

*注意：部分 STM32 系列还需要在 `system_stm32g4xx.c` 中修改 `VECT_TAB_OFFSET` 为 `0x8000`。但在本项目中，Bootloader 在执行跳转（`Boot_JumpToApplication`）时已通过 `SCB->VTOR = APP_START_ADDRESS` 显式重定向了中断向量表，因此 App 侧无需额外操作，保证不将 VTOR 重置为 `0x08000000` 即可。*

---

## 7. 固件烧录与调试指南

由于拆分了 Bootloader 和 App，烧录流程和以往有少许区别：

### 7.1 首次整机烧录
设备出厂或擦除了全片 Flash 时，必须分别烧录 Bootloader 和 App：
1. 先打开 Bootloader 工程，编译并烧录至基地址 `0x08000000`。
2. 再打开 App 工程，编译并烧录。由于我们在 `.ld` 脚本里已经设定了 `ORIGIN = 0x08008000`，调试器（如 ST-Link / J-Link）会自动将 App 写入正确的偏移地址区，**不需要手动设置烧录偏移**。

*(进阶：您也可以利用 ST-Link Utility、STM32CubeProgrammer 或 Python 脚本，将 Bootloader 的 hex 和 App 的 hex 合并为单个文件进行一次性烧录。)*

### 7.2 日常 App 开发与调试
日常开发 App 逻辑时，只要 Bootloader 未被破坏，您可以像往常一样在 App 工程中直接点击 Debug 或 Download。IDE 会将程序自动更新到 `0x08008000`，板子复位后 Bootloader 依然会优先启动，并在一瞬间完成跳转，丝毫不影响日常的单步断点调试体验。

### 7.3 OTA 在线固件升级
当设备封装好后，可直接利用上位机进行 OTA 更新：
1. 上位机（如 Python 脚本）通过现有的通讯协议（UART/RTT），向运行中的 App 发送 **"进入升级模式"** 的指令。
2. App 响应该指令并在 TAMP 备份寄存器写入约定魔数，并触发软复位（NVIC_SystemReset）。
3. Bootloader 启动并读取魔数后，截获执行流进入接收固件状态。
4. 上位机分片下发新的 App 固件，Bootloader 擦写 `0x08008000` 区域后，再次校验通过并跳转，更新完成。