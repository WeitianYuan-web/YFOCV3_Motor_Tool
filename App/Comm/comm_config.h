/**
 * @file    comm_config.h
 * @brief   通讯模块可配置参数（与上位机 Python 保持一致）
 */
#ifndef COMM_CONFIG_H
#define COMM_CONFIG_H

/** @brief RTT 通讯通道：使用 Channel0 与当前 Microlink RTTView 配置一致 */
#define COMM_RTT_CHANNEL 0U

#define COMM_UART_RX_RING_SIZE 2048U
#define COMM_UART_TX_RING_SIZE 2048U
/** @brief UART DMA RX 硬件环形缓冲大小（建议 2 的幂） */
#define COMM_UART_RX_DMA_BUF_SIZE 512U

/** @brief 单帧 payload 最大长度 */
#define COMM_MAX_PAYLOAD 512U

/** @brief 固件分片单块最大数据长度 */
#define COMM_FW_CHUNK_MAX 256U

/**
 * @brief 非零时：UART 发送同时镜像到 RTT Up 通道（调试）
 */
#ifndef COMM_MIRROR_TO_RTT
#define COMM_MIRROR_TO_RTT 0
#endif


/** @brief 协议版本（与 host_pc 一致）；0x02 起含 FOC 寄存器命令 */
#define COMM_PROTO_VER 0x02U

/**
 * @brief 单次 2kHz tick 内最多处理 UART 字节数（限制 ISR 占用，降低抖动峰值）
 */
#ifndef COMM_TICK_UART_BUDGET
#define COMM_TICK_UART_BUDGET 192U
#endif

/**
 * @brief 单次 2kHz tick 内最多处理 RTT 字节数
 */
#ifndef COMM_TICK_RTT_BUDGET
#define COMM_TICK_RTT_BUDGET 64U
#endif

#endif /* COMM_CONFIG_H */
