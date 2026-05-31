/**
 * @file    phy_uart.c
 * @brief   USART2 物理层：RXNE 中断直收（绕过 HAL RX 状态机）+ TX DMA 分片发送
 *
 * @details RX 路径：USART2_IRQHandler 读 RDR 推软件环形缓冲，CommTask_OnTick 轮询消费。
 *          TX 路径：TxPush 写环形缓冲，DMA TC 回调链式启动下一段。
 */
#include "phy_uart.h"
#include "comm_config.h"
#include "usart.h"

#include <string.h>

/* -------------------------------------------------------------------------
 * RX 软件环形缓冲（ISR 写，任务轮询读）
 * -------------------------------------------------------------------------*/
/** @brief RX 数据缓冲区：ISR（RXNE）写、CommTask 轮询读，必须声明 volatile
 *         以防 -Os/-O2 将字节值缓存在寄存器中而不刷回内存，
 *         导致 CommTask 读到优化前的旧数据。 */
static volatile uint8_t  s_rx_ring[COMM_UART_RX_RING_SIZE];
static volatile uint16_t s_rx_head;          /**< ISR 写指针 */
static volatile uint16_t s_rx_tail;          /**< 任务读指针 */
static volatile uint32_t s_rx_overflow_cnt;  /**< 环形缓冲满丢字节计数 */
static volatile uint32_t s_rx_ore_cnt;       /**< USART2 ORE（过载）计数 */
static volatile uint32_t s_rx_isr_total;     /**< RXNE ISR 累计进入字节数（含溢出） */

/* -------------------------------------------------------------------------
 * TX 软件环形缓冲 + DMA
 * -------------------------------------------------------------------------*/
static uint8_t           s_tx_ring[COMM_UART_TX_RING_SIZE];
static volatile uint16_t s_tx_head;
static volatile uint16_t s_tx_tail;
static volatile uint8_t  s_tx_busy;
static volatile uint16_t s_tx_dma_len;
static volatile uint32_t s_tx_drop_cnt;

/* -------------------------------------------------------------------------
 * 内部辅助函数
 * -------------------------------------------------------------------------*/
static uint16_t ring_inc(uint16_t v, uint16_t cap)
{
  v++;
  if (v >= cap) {
    v = 0U;
  }
  return v;
}

/** @brief 向 RX 环形缓冲写入 1 字节；仅在中断上下文调用，无需额外保护。 */
static int rx_push(uint8_t b)
{
  uint16_t next = ring_inc(s_rx_head, COMM_UART_RX_RING_SIZE);
  if (next == s_rx_tail) {
    return -1; /* 缓冲满 */
  }
  s_rx_ring[s_rx_head] = b;
  s_rx_head = next;
  return 0;
}

static void uart_tx_kick(void);

/* =========================================================================
 * ISR 直接回调（由 stm32g4xx_it.c USART2_IRQHandler 调用）
 * =========================================================================*/

/**
 * @brief 接收 1 字节并入 RX 环（在 USART2_IRQHandler 读 RDR 后调用）。
 */
void Phy_Uart_RxIsrByte(uint8_t b)
{
  s_rx_isr_total++;
  if (rx_push(b) != 0) {
    s_rx_overflow_cnt++;
  }
}

/**
 * @brief ORE（接收过载）计数。
 */
void Phy_Uart_RxIsrOre(void)
{
  s_rx_ore_cnt++;
}

/* =========================================================================
 * HAL TX 完成回调（DMA TC 后由 DMA1_Channel2_IRQHandler 调用）
 * =========================================================================*/
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance != USART2) {
    return;
  }
  s_tx_tail    = (uint16_t)((s_tx_tail + s_tx_dma_len) % COMM_UART_TX_RING_SIZE);
  s_tx_dma_len = 0U;
  s_tx_busy    = 0U;
  uart_tx_kick();
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance != USART2) {
    return;
  }
  /* HAL_UART_IRQHandler 在调此回调前已清除错误标志；
   * 重新使能 RXNE 中断以防被 HAL 错误处理逻辑意外关闭。 */
  __HAL_UART_ENABLE_IT(&huart2, UART_IT_RXNE);
}

/* =========================================================================
 * TX DMA 内部驱动
 * =========================================================================*/
static void uart_tx_kick(void)
{
  uint16_t chunk;

  if (s_tx_busy != 0U) {
    return;
  }
  if (s_tx_head == s_tx_tail) {
    return;
  }
  if (s_tx_head > s_tx_tail) {
    chunk = (uint16_t)(s_tx_head - s_tx_tail);
  } else {
    /* 环绕：本轮只发到缓冲末尾，下次 TC 回调再发绕回部分 */
    chunk = (uint16_t)(COMM_UART_TX_RING_SIZE - s_tx_tail);
  }
  if (chunk == 0U) {
    return;
  }
  s_tx_dma_len = chunk;
  s_tx_busy    = 1U;
  if (HAL_UART_Transmit_DMA(&huart2, &s_tx_ring[s_tx_tail], chunk) != HAL_OK) {
    s_tx_busy    = 0U;
    s_tx_dma_len = 0U;
  }
}

/* =========================================================================
 * 对外接口实现
 * =========================================================================*/

void Phy_Uart_Init(void)
{
  s_rx_head        = 0U;
  s_rx_tail        = 0U;
  s_rx_overflow_cnt = 0U;
  s_rx_ore_cnt     = 0U;
  s_rx_isr_total   = 0U;
  s_tx_head        = 0U;
  s_tx_tail        = 0U;
  s_tx_busy        = 0U;
  s_tx_dma_len     = 0U;
  s_tx_drop_cnt    = 0U;

  /* 仅启用 RXNE 中断：绕过 HAL RX 状态机，直接在 ISR 读 RDR。
   * 不调用 HAL_UART_Receive_DMA / HAL_UART_Receive_IT，避免 RxState 冲突。*/
  __HAL_UART_ENABLE_IT(&huart2, UART_IT_RXNE);
}

int Phy_Uart_RxPop(uint8_t *out)
{
  /* 无需 DMA 轮询：数据已在 ISR 推入环形缓冲 */
  if (s_rx_head == s_rx_tail) {
    return 0;
  }
  *out     = s_rx_ring[s_rx_tail];
  s_rx_tail = ring_inc(s_rx_tail, COMM_UART_RX_RING_SIZE);
  return 1;
}

int Phy_Uart_TxPush(const uint8_t *data, uint16_t len)
{
  if (data == NULL || len == 0U) {
    return -1;
  }
  /* 单次临界区：检查空间 + 整块 memcpy，比逐字节关中断开销低 */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint16_t head = s_tx_head;
  uint16_t tail = s_tx_tail;
  uint16_t free_bytes;
  if (tail > head) {
    free_bytes = (uint16_t)(tail - head - 1U);
  } else {
    free_bytes = (uint16_t)((COMM_UART_TX_RING_SIZE - head) + tail - 1U);
  }
  if (len > free_bytes) {
    s_tx_drop_cnt++;
    if (primask == 0U) {
      __enable_irq();
    }
    return -1;
  }
  /* 分段 memcpy（可能跨环形缓冲末端） */
  uint16_t room_to_end = (uint16_t)(COMM_UART_TX_RING_SIZE - head);
  uint16_t first       = (len <= room_to_end) ? len : room_to_end;
  (void)memcpy(&s_tx_ring[head], data, first);
  if (len > first) {
    (void)memcpy(&s_tx_ring[0], &data[first], (uint16_t)(len - first));
  }
  s_tx_head = (uint16_t)((head + len) % COMM_UART_TX_RING_SIZE);
  if (primask == 0U) {
    __enable_irq();
  }
  uart_tx_kick();
  return 0;
}

void Phy_Uart_TxWaitIdle(void)
{
  for (;;) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    uint16_t head = s_tx_head;
    uint16_t tail = s_tx_tail;
    uint8_t  busy = s_tx_busy;
    if (primask == 0U) {
      __enable_irq();
    }
    if (head == tail && busy == 0U) {
      break;
    }
  }
}

uint32_t Phy_Uart_GetRxOverflowCount(void)
{
  return s_rx_overflow_cnt;
}

uint32_t Phy_Uart_GetTxDropCount(void)
{
  return s_tx_drop_cnt;
}

uint32_t Phy_Uart_GetRxOreCount(void)
{
  return s_rx_ore_cnt;
}

uint32_t Phy_Uart_GetRxIsrTotal(void)
{
  return s_rx_isr_total;
}
