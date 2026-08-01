#ifndef _REMOTE_CONTROL_H_
#define _REMOTE_CONTROL_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"

#define REMOTE485_FRAME_HEADER0        0x55
#define REMOTE485_FRAME_HEADER1        0xAA
#define REMOTE485_MAX_PAYLOAD_LEN      14
#define REMOTE485_MAX_FRAME_LEN        20

#define REMOTE485_CMD_AUDIO_CONTROL    0x30
#define REMOTE485_CMD_LIGHT_CONTROL    0x31
#define REMOTE485_CMD_STATUS_QUERY     0x32
#define REMOTE485_RSP_STATUS           0xB0

#define REMOTE485_AUDIO_VOLUME_UP      0x01
#define REMOTE485_AUDIO_VOLUME_DOWN    0x02
#define REMOTE485_AUDIO_TREBLE_UP      0x03
#define REMOTE485_AUDIO_TREBLE_DOWN    0x04
#define REMOTE485_AUDIO_BASS_UP        0x05
#define REMOTE485_AUDIO_BASS_DOWN      0x06
#define REMOTE485_AUDIO_VIBRATE_SET    0x07
#define REMOTE485_AUDIO_EQ_SET         0x08
/* The following operations require the corresponding B3 server update. */
#define REMOTE485_AUDIO_BLE_DISABLE    0x09
#define REMOTE485_AUDIO_PLAY_PAUSE     0x0A
#define REMOTE485_AUDIO_PREVIOUS       0x0B
#define REMOTE485_AUDIO_NEXT           0x0C
#define REMOTE485_AUDIO_SHOW           0x0D
#define REMOTE485_AUDIO_AURACAST_TOGGLE 0x0E
#define REMOTE485_AUDIO_TREBLE_SET     0x0F
#define REMOTE485_AUDIO_BASS_SET       0x10

#define REMOTE485_LIGHT_POWER_SET      0x01
#define REMOTE485_LIGHT_BRIGHTNESS_SET 0x02
#define REMOTE485_LIGHT_COLOR_SET      0x03
#define REMOTE485_LIGHT_MODE_SET       0x04

typedef struct
{
    uint8_t type;
    uint8_t sequence;
    uint8_t payload_len;
    uint8_t payload[REMOTE485_MAX_PAYLOAD_LEN];
} Remote485_Frame_Typedef;

typedef struct
{
    uint8_t type;
    uint8_t operation;
    uint8_t value;
} Remote485_Command_Typedef;

typedef struct
{
    uint8_t valid;
    uint8_t online;
    uint8_t last_result;
    uint8_t sound_power;
    uint8_t eq_mode;
    uint8_t treble;
    uint8_t bass;
    uint8_t vibrate;
    uint8_t volume;
    uint8_t play_state;
    uint8_t bt_state;
    uint8_t light_power;
    uint8_t light_brightness;
    uint8_t light_color;
    uint8_t light_mode;
} Master485_State_Typedef;

extern QueueHandle_t Remote485_Rx_Queue;
extern QueueHandle_t Master485_Command_Queue;
extern QueueHandle_t Master485_StateChanged_Queue;
extern volatile Master485_State_Typedef g_master485_state;

BaseType_t Master485_QueueCommand(uint8_t type, uint8_t operation, uint8_t value);
void vDummyCallback(TimerHandle_t xTimer);
void Remote_Task(void *parameter);

#ifdef __cplusplus
}
#endif

#endif /* _REMOTE_CONTROL_H_ */
