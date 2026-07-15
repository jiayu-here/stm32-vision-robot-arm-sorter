/**
 * @file protocol.c
 * @brief USART1 中断接收、环形缓冲、AA55 增量解析、CRC 和命令分派。
 *
 * 中断每次只把一个字节放进 256 B 环形缓冲，避免在 ISR 中做 CRC、
 * 浮点逆解或阻塞发送。comm 任务调用 protocol_process() 完成全部重工作。
 * 多字节字段均为小端，与 Python struct 的 '<' 前缀一致。
 */
#include "protocol.h"

#include "FreeRTOS.h"
#include "app_config.h"
#include "main.h"
#include "robot_control.h"
#include "semphr.h"
#include <stdbool.h>
#include <string.h>

#define RX_RING_SIZE 256U
#define MAX_PAYLOAD 64U

/* head 只由 ISR 推进，tail 只由 comm 任务推进；单生产者/单消费者无需互斥锁。 */
static volatile uint8_t rx_ring[RX_RING_SIZE];
static volatile uint16_t rx_head;
static volatile uint16_t rx_tail;
static uint8_t uart_rx_byte;
/* parser_state: 0 等 0xAA，1 等 0x55，2 收 body/payload/CRC。 */
static uint8_t parser_state;
static uint8_t parser_buffer[5 + MAX_PAYLOAD + 2];
static uint16_t parser_index;
static uint16_t parser_expected;
/* STATUS、EVENT 和 ACK 可能来自不同任务，发送必须串行化。 */
static SemaphoreHandle_t tx_mutex;
static volatile TickType_t last_valid_rx_tick;

static uint16_t read_u16(const uint8_t *data)
{
    /* 不直接强转 uint16_t*，避免未对齐访问和严格别名问题。 */
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

static int16_t read_i16(const uint8_t *data)
{
    return (int16_t)read_u16(data);
}

uint16_t protocol_crc16(const uint8_t *data, uint16_t length)
{
    /* 与 Python crc16_ccitt 逐位实现一致，标准向量 123456789→0x29B1。 */
    uint16_t crc = 0xFFFFU;
    for (uint16_t i = 0; i < length; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000U) ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static void send_frame(uint8_t type, uint8_t sequence, const uint8_t *payload, uint16_t length)
{
    if (length > MAX_PAYLOAD || tx_mutex == NULL) {
        return;
    }
    uint8_t frame[2 + 5 + MAX_PAYLOAD + 2];
    /* 固定帧头不参与 CRC；CRC 从 version(frame[2]) 开始。 */
    frame[0] = 0xAA;
    frame[1] = 0x55;
    frame[2] = APP_PROTOCOL_VERSION;
    frame[3] = type;
    frame[4] = sequence;
    frame[5] = (uint8_t)(length & 0xFFU);
    frame[6] = (uint8_t)(length >> 8);
    if (length > 0 && payload != NULL) {
        memcpy(&frame[7], payload, length);
    }
    const uint16_t crc = protocol_crc16(&frame[2], (uint16_t)(5 + length));
    frame[7 + length] = (uint8_t)(crc & 0xFFU);
    frame[8 + length] = (uint8_t)(crc >> 8);
    /* 115200 下最长 73 字节帧约 6.4 ms，50 ms 锁和发送超时留有余量。 */
    if (xSemaphoreTake(tx_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        (void)HAL_UART_Transmit(&huart1, frame, (uint16_t)(9 + length), 50);
        xSemaphoreGive(tx_mutex);
    }
}

static void send_ack(uint8_t sequence, uint8_t command, uint8_t result)
{
    const uint8_t payload[2] = {command, result};
    send_frame(MSG_ACK, sequence, payload, sizeof(payload));
}

static void send_error(uint8_t sequence, uint8_t code)
{
    send_frame(MSG_ERROR, sequence, &code, 1);
}

static void handle_frame(const uint8_t *body, uint16_t payload_length)
{
    const uint8_t version = body[0];
    const uint8_t type = body[1];
    const uint8_t sequence = body[2];
    const uint8_t *payload = &body[5];
    if (version != APP_PROTOCOL_VERSION) {
        send_error(sequence, 0x01);
        return;
    }
    /* 只有版本和 CRC 均合法的帧才能喂通信看门狗。 */
    last_valid_rx_tick = xTaskGetTickCount();

    bool accepted = false;
    switch (type) {
    case MSG_HELLO:
        accepted = true;
        break;
    case MSG_MOVE_JOINTS:
        if (payload_length == 10) {
            /* 5 × uint16，单位 0.1°，顺序 base/shoulder/elbow/wrist/gripper。 */
            uint16_t angles[5];
            for (uint8_t i = 0; i < 5; ++i) {
                angles[i] = read_u16(&payload[i * 2]);
            }
            accepted = robot_manual_joints(angles);
        }
        break;
    case MSG_PICK:
        if (payload_length == 7) {
            /* int16 x/y/z mm + uint8 class_id。 */
            accepted = robot_start_pick(read_i16(&payload[0]), read_i16(&payload[2]), read_i16(&payload[4]), payload[6]);
        }
        break;
    case MSG_EMERGENCY_STOP:
        robot_emergency_stop();
        accepted = true;
        break;
    case MSG_HOME:
        robot_home();
        accepted = true;
        break;
    case MSG_QUERY_STATUS:
        /* 立即回复一帧；周期 telemetry 仍会继续发送。 */
        protocol_send_status();
        accepted = true;
        break;
    case MSG_CLEAR_STOP:
        robot_clear_stop();
        accepted = true;
        break;
    default:
        send_error(sequence, 0x02);
        return;
    }
    /* result=1 表示格式合法但命令因 busy/急停/不可达等原因未接受。 */
    send_ack(sequence, type, accepted ? 0 : 1);
}

void protocol_init(void)
{
    rx_head = 0;
    rx_tail = 0;
    parser_state = 0;
    parser_index = 0;
    parser_expected = 0;
    tx_mutex = xSemaphoreCreateMutex();
    last_valid_rx_tick = xTaskGetTickCount();
    if (tx_mutex == NULL) {
        Error_Handler();
    }
}

void protocol_start_receive(void)
{
    if (HAL_UART_Receive_IT(&huart1, &uart_rx_byte, 1) != HAL_OK) {
        Error_Handler();
    }
}

void protocol_rx_byte_from_isr(uint8_t byte)
{
    const uint16_t next = (uint16_t)((rx_head + 1U) % RX_RING_SIZE);
    if (next != rx_tail) {
        rx_ring[rx_head] = byte;
        rx_head = next;
    }
    /* 缓冲满时丢弃新字节；解析器会在后续 AA55 重新同步。 */
}

static void parser_feed(uint8_t byte)
{
    if (parser_state == 0) {
        /* 第一帧头字节。 */
        parser_state = byte == 0xAA ? 1 : 0;
        return;
    }
    if (parser_state == 1) {
        if (byte == 0x55) {
            /* 完整帧头命中，开始把 version 起的字节写入 parser_buffer。 */
            parser_state = 2;
            parser_index = 0;
            parser_expected = 0;
        } else {
            /* 连续 0xAA 仍可能是新帧头开头，不能直接丢失。 */
            parser_state = byte == 0xAA ? 1 : 0;
        }
        return;
    }

    parser_buffer[parser_index++] = byte;
    if (parser_index == 5) {
        /* 收齐 version/type/seq/length 后才能知道整帧期望长度。 */
        const uint16_t payload_length = read_u16(&parser_buffer[3]);
        if (payload_length > MAX_PAYLOAD) {
            /* 不可信长度立即放弃当前帧，限制栈/静态缓冲边界。 */
            parser_state = 0;
            return;
        }
        parser_expected = (uint16_t)(5 + payload_length + 2);
    }
    if (parser_expected > 0 && parser_index == parser_expected) {
        const uint16_t payload_length = read_u16(&parser_buffer[3]);
        const uint16_t expected_crc = read_u16(&parser_buffer[5 + payload_length]);
        /* CRC 错误静默丢帧；上位机心跳会继续，解析状态重新等待 AA55。 */
        if (protocol_crc16(parser_buffer, (uint16_t)(5 + payload_length)) == expected_crc) {
            handle_frame(parser_buffer, payload_length);
        }
        parser_state = 0;
    }
}

void protocol_process(void)
{
    /* 一次清空当时已有字节，期间 ISR 仍可继续推进 head。 */
    while (rx_tail != rx_head) {
        const uint8_t byte = rx_ring[rx_tail];
        rx_tail = (uint16_t)((rx_tail + 1U) % RX_RING_SIZE);
        parser_feed(byte);
    }
}

void protocol_send_status(void)
{
    /* Cortex-M3 小端且结构布局经字段顺序设计为 24 B，直接作为 payload。 */
    RobotStatusSnapshot snapshot;
    robot_get_status(&snapshot);
    send_frame(MSG_STATUS, 0, (const uint8_t *)&snapshot, sizeof(snapshot));
}

void protocol_send_event(uint8_t event_code)
{
    send_frame(MSG_EVENT, 0, &event_code, 1);
}

uint32_t protocol_last_valid_rx_ms(void)
{
    return (uint32_t)(last_valid_rx_tick * portTICK_PERIOD_MS);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart->Instance == USART1) {
        /* 先保存已收字节，再立刻重新挂起下一次 1 字节中断接收。 */
        protocol_rx_byte_from_isr(uart_rx_byte);
        (void)HAL_UART_Receive_IT(&huart1, &uart_rx_byte, 1);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart)
{
    if (uart->Instance == USART1) {
        /* 清溢出标志并恢复接收，拔插 USB-TTL 后仍有机会继续通信。 */
        __HAL_UART_CLEAR_OREFLAG(uart);
        (void)HAL_UART_Receive_IT(&huart1, &uart_rx_byte, 1);
    }
}
