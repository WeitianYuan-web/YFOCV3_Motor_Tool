# SEGGER RTT 完整使用指南

## 概述

SEGGER RTT (Real Time Transfer) 是一种高速、实时的调试信息输出方案，无需占用UART等外设资源。本项目已完整集成RTT功能，支持浮点数打印。

## 快速开始

### 1. 包含头文件

```c
#include "rtt_printf.h"  // 包含所有RTT功能（包括rtt_printf）
```

**注意：** `rtt_printf.h` 已经包含了 `SEGGER_RTT.h`，无需单独包含。

### 2. 基本使用

```c
// 初始化RTT
SEGGER_RTT_Init();

// 打印字符串
SEGGER_RTT_WriteString(0, "Hello RTT!\r\n");

// 打印整数（快速，不支持浮点数）
SEGGER_RTT_printf(0, "计数: %d\r\n", counter);

// 打印浮点数（完整功能，支持所有printf格式）
rtt_printf("角度: %.4f rad\r\n", angle);
```

### 2. MicroLink 调试器配置

```python
# 启动RTT Viewer（搜索整个32KB RAM区域）
RTTView.start(0x20000000, 32768, 0)

# 停止RTT
RTTView.stop()

# 重置并重启
reset()
RTTView.start(0x20000000, 32768, 0)
```

## 函数对比

| 函数 | 支持格式 | 速度 | 适用场景 |
|-----|---------|------|---------|
| `SEGGER_RTT_printf()` | `%c`, `%d`, `%u`, `%x`, `%s`, `%p` | 快 | 整数、字符串打印 |
| `rtt_printf()` | 完整printf（包括`%f`, `%e`, `%g`） | 稍慢 | 需要浮点数打印 |

## 浮点数打印

### 为什么需要 rtt_printf？

`SEGGER_RTT_printf()` 是轻量级实现，**不支持浮点数格式**（`%f`, `%e`, `%g`）。`rtt_printf()` 使用标准库的 `vsnprintf()`，支持完整的printf功能。

### 使用示例

```c
float angle = 1.5708f;
double voltage = 3.3;

// 基本浮点数
rtt_printf("角度: %.4f rad\r\n", angle);
rtt_printf("电压: %.2f V\r\n", voltage);

// 混合格式
rtt_printf("计数: %d, 角度: %.4f rad, 速度: %.1f rpm\r\n", 
           counter, angle, speed);

// 科学计数法
rtt_printf("小值: %.3e, 大值: %.2e\r\n", small_value, large_value);
```

## 硬件配置

### STM32G431CB 内存信息
- **RAM地址**: 0x20000000
- **RAM大小**: 32KB (0x8000 字节)
- **SRAM1**: 0x20000000 - 0x20004FFF (20KB)
- **SRAM2**: 0x20005000 - 0x20007FFF (12KB)

### MicroLink 推荐命令

```python
# 推荐：搜索整个RAM区域
RTTView.start(0x20000000, 32768, 0)

# 或使用十六进制
RTTView.start(0x20000000, 0x8000, 0)
```

## 常见问题

### 问题1: 看不到RTT输出

**解决方案：**
1. 确认程序已下载并运行
2. 使用正确的搜索范围（32KB）
3. 尝试重置目标板后重新启动RTT

```python
reset()
RTTView.start(0x20000000, 32768, 0)
```

### 问题2: 浮点数显示为0.000000

**原因：** 链接器未包含浮点数格式化库

**解决：** 在 `CMakeLists.txt` 中添加：
```cmake
add_link_options(-u _printf_float)
```

### 问题3: 输出被截断

**原因：** 缓冲区太小

**解决：** 在 `rtt_printf.h` 中调整缓冲区大小：
```c
#define RTT_PRINTF_BUFFER_SIZE 512  // 增加到512字节
```

## 性能优化

### 内存使用

| 缓冲区大小 | 内存占用 | 适用场景 |
|-----------|---------|---------|
| 128 字节 | 较小 | 简单调试 |
| 256 字节 | 中等 | 一般应用（推荐） |
| 512 字节 | 较大 | 复杂输出 |

### 使用建议

- **性能敏感场景**：使用 `SEGGER_RTT_printf()` 打印整数
- **需要浮点数**：使用 `rtt_printf()`
- **减少打印频率**：调整打印间隔（如从1秒改为5秒）

## 项目配置

### 已完成的配置

1. ✅ CMakeLists.txt - 添加SeggerRTT源文件
2. ✅ VSCode配置 - 添加头文件路径
3. ✅ main.c - 集成RTT初始化和示例代码
4. ✅ rtt_printf.h - 统一的RTT功能头文件

### 文件结构

```
SeggerRTT/
├── SEGGER_RTT.h          # SEGGER官方头文件
├── SEGGER_RTT.c          # SEGGER官方实现
├── SEGGER_RTT_Conf.h     # RTT配置文件
├── SEGGER_RTT_printf.c   # SEGGER轻量级printf（不支持浮点数）
├── rtt_printf.h          # 本项目统一头文件（推荐使用）
└── rtt_printf.c          # rtt_printf函数实现（支持浮点数）
```

### 使用建议

**推荐做法：**
- 只需包含 `#include "rtt_printf.h"` 即可使用所有RTT功能
- 需要浮点数打印时使用 `rtt_printf()`
- 性能敏感且只需整数打印时使用 `SEGGER_RTT_printf()`

## 完整示例

```c
#include "rtt_printf.h"  // 包含所有RTT功能

int main(void)
{
    HAL_Init();
    SystemClock_Config();
    
    // 初始化RTT
    SEGGER_RTT_Init();
    HAL_Delay(100);
    
    // 打印初始化信息
    SEGGER_RTT_WriteString(0, "\r\n=================================\r\n");
    rtt_printf("系统时钟: %lu MHz\r\n", HAL_RCC_GetSysClockFreq() / 1000000);
    rtt_printf("设备: STM32G431CB\r\n");
    
    // 主循环
    while(1)
    {
        float angle = 1.5708f;
        double voltage = 3.3;
        int counter = 100;
        
        // 使用rtt_printf打印浮点数（推荐）
        rtt_printf("计数: %d, 角度: %.4f rad, 电压: %.2f V\r\n", 
                   counter, angle, voltage);
        
        // 或使用SEGGER_RTT_printf打印整数（更快）
        SEGGER_RTT_printf(0, "快速打印: %d\r\n", counter);
        
        HAL_Delay(1000);
    }
}
```

## 相关资源

- [SEGGER RTT 官方文档](https://www.segger.com/products/debug-probes/j-link/technology/about-real-time-transfer/)
- [J-Link 软件下载](https://www.segger.com/downloads/jlink/)

---
更新时间: 2025-12-24  
适用于: STM32G431CB + MicroLink + SEGGER RTT

