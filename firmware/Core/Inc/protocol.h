#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

/** @file protocol.h @brief AA55/CRC16 串口协议和 UART 接收接口。 */

/** 消息编号；必须与 Python MessageType 保持一致。 */
typedef enum {
    MSG_HELLO = 0x01,
    MSG_MOVE_JOINTS = 0x10,
    MSG_PICK = 0x11,
    MSG_EMERGENCY_STOP = 0x12,
    MSG_HOME = 0x13,
    MSG_SET_MODE = 0x14,
    MSG_QUERY_STATUS = 0x15,
    MSG_CLEAR_STOP = 0x16,
    MSG_ACK = 0x80,
    MSG_STATUS = 0x81,
    MSG_EVENT = 0x82,
    MSG_ERROR = 0xE0
} ProtocolMessageType;

/** 清空环形缓冲/解析器并创建 UART 发送互斥锁。 */
void protocol_init(void);
/** 启动 USART1 单字节中断接收。 */
void protocol_start_receive(void);
/** ISR 写入一个字节到 256 B 环形缓冲；满时丢弃新字节。 */
void protocol_rx_byte_from_isr(uint8_t byte);
/** 在 comm 任务中取字节、解析帧并执行命令。 */
void protocol_process(void);
/** 发送 24 字节周期 STATUS 快照。 */
void protocol_send_status(void);
/** 发送事件：1 成功、2 最终失败、3 正在重试。 */
void protocol_send_event(uint8_t event_code);
/** CRC16-CCITT-FALSE：poly 0x1021、init 0xFFFF。 */
uint16_t protocol_crc16(const uint8_t *data, uint16_t length);
/** 返回最近一帧合法命令到达时刻，单位 ms，用于通信看门狗。 */
uint32_t protocol_last_valid_rx_ms(void);

#endif
