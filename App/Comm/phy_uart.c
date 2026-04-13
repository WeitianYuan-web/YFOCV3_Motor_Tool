/**
 * @file    phy_uart.c
 * @brief   USART2：DMA RX 环形采集 + TX DMA 分片发送
 */
#include "phy_uart.h"
#include "comm_config.h"
#include "usart.h"

#include <string.h>

static uint8_t s_rx_ring[COMM_UART_RX_RING_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static uint8_t s_rx_dma_buf[COMM_UART_RX_DMA_BUF_SIZE];
static volatile uint16_t s_rx_dma_last_pos;
static volatile uint32_t s_rx_overflow_cnt;

static uint8_t s_tx_ring[COMM_UART_TX_RING_SIZE];
static volatile uint16_t s_tx_head;
static volatile uint16_t s_tx_tail;
static volatile uint8_t s_tx_busy;
static volatile uint16_t s_tx_dma_len;

static uint16_t ring_inc(uint16_t v, uint16_t cap)
{
  v++;
  if (v >= cap) {
    v = 0U;
  }
  return v;
}

static int rx_push(uint8_t b)
{
  uint16_t next = ring_inc(s_rx_head, COMM_UART_RX_RING_SIZE);
  if (next == s_rx_tail) {
    return -1;
  }
  s_rx_ring[s_rx_head] = b;
  s_rx_head = next;
  return 0;
}

static void uart_tx_kick(void);

/**
 * @brief  将 DMA 环形缓冲中的新字节搬运到软件 RX 环形缓冲。
 */
static void uart_rx_dma_poll(void)
{
  uint16_t pos;
  if (huart2.hdmarx == NULL) {
    return;
  }
  pos = (uint16_t)(COMM_UART_RX_DMA_BUF_SIZE - __HAL_DMA_GET_COUNTER(huart2.hdmarx));
  if (pos == s_rx_dma_last_pos) {
    return;
  }
  while (s_rx_dma_last_pos != pos) {
    if (rx_push(s_rx_dma_buf[s_rx_dma_last_pos]) != 0) {
      s_rx_overflow_cnt++;
    }
    s_rx_dma_last_pos = ring_inc(s_rx_dma_last_pos, COMM_UART_RX_DMA_BUF_SIZE);
  }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance != USART2) {
    return;
  }
  s_tx_tail = (uint16_t)((s_tx_tail + s_tx_dma_len) % COMM_UART_TX_RING_SIZE);
  s_tx_dma_len = 0U;
  s_tx_busy = 0U;
  uart_tx_kick();
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance != USART2) {
    return;
  }
  __HAL_UART_CLEAR_OREFLAG(huart);
  __HAL_UART_CLEAR_NEFLAG(huart);
  __HAL_UART_CLEAR_FEFLAG(huart);
  __HAL_UART_CLEAR_PEFLAG(huart);
  (void)HAL_UART_DMAStop(&huart2);
  s_rx_dma_last_pos = 0U;
  (void)HAL_UART_Receive_DMA(&huart2, s_rx_dma_buf, COMM_UART_RX_DMA_BUF_SIZE);
  if (huart2.hdmarx != NULL) {
    __HAL_DMA_DISABLE_IT(huart2.hdmarx, DMA_IT_HT | DMA_IT_TC);
  }
}

static void uart_tx_kick(void)
{
  uint16_t chunk;

  if (s_tx_busy) {
    return;
  }
  if (s_tx_head == s_tx_tail) {
    return;
  }

  if (s_tx_head > s_tx_tail) {
    chunk = (uint16_t)(s_tx_head - s_tx_tail);
  } else {
    chunk = (uint16_t)(COMM_UART_TX_RING_SIZE - s_tx_tail);
  }
  if (chunk == 0U) {
    return;
  }
  s_tx_dma_len = chunk;
  s_tx_busy = 1U;
  if (HAL_UART_Transmit_DMA(&huart2, &s_tx_ring[s_tx_tail], chunk) != HAL_OK) {
    s_tx_busy = 0U;
    s_tx_dma_len = 0U;
  }
}

void Phy_Uart_Init(void)
{
  s_rx_head = s_rx_tail = 0U;
  s_rx_dma_last_pos = 0U;
  s_rx_overflow_cnt = 0U;
  s_tx_head = s_tx_tail = 0U;
  s_tx_busy = 0U;
  s_tx_dma_len = 0U;
  (void)HAL_UART_Receive_DMA(&huart2, s_rx_dma_buf, COMM_UART_RX_DMA_BUF_SIZE);
  if (huart2.hdmarx != NULL) {
    __HAL_DMA_DISABLE_IT(huart2.hdmarx, DMA_IT_HT | DMA_IT_TC);
  }
}

int Phy_Uart_RxPop(uint8_t *out)
{
  uart_rx_dma_poll();
  if (s_rx_head == s_rx_tail) {
    return 0;
  }
  *out = s_rx_ring[s_rx_tail];
  s_rx_tail = ring_inc(s_rx_tail, COMM_UART_RX_RING_SIZE);
  return 1;
}

int Phy_Uart_TxPush(const uint8_t *data, uint16_t len)
{
  uint32_t primask;

  if (data == NULL || len == 0U) {
    return -1;
  }

  primask = __get_PRIMASK();
  __disable_irq();
  for (uint16_t i = 0U; i < len; i++) {
    uint16_t next = ring_inc(s_tx_head, COMM_UART_TX_RING_SIZE);
    if (next == s_tx_tail) {
      if (primask == 0U) {
        __enable_irq();
      }
      return -1;
    }
    s_tx_ring[s_tx_head] = data[i];
    s_tx_head = next;
  }
  if (primask == 0U) {
    __enable_irq();
  }
  uart_tx_kick();
  return 0;
}
