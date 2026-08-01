#ifndef _SOUND_BOX_H_
#define _SOUND_BOX_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"

#define CMD_TREBLE_UP       0x01
#define CMD_TREBLE_DOWN     0x02
#define CMD_BASS_UP         0x03
#define CMD_BASS_DOWN       0x04
#define CMD_VOLUME_UP       0x05
#define CMD_VOLUME_DOWN     0x06
#define CMD_VIBRATE_UP      0x07
#define CMD_VIBRATE_DOWN    0x08
#define CMD_BLE_DISABLE     0x09
#define CMD_PLAY_STOP       0x0A
#define CMD_AURACAST_ON_OFF 0X10

#define SOUND_RAW_CMD_FLAG  0x80
#define SOUND_RAW_CMD(cmd)  ((uint8_t)((cmd) | SOUND_RAW_CMD_FLAG))
#define SOUND_RAW_CMD_VALUE(cmd) ((uint8_t)((cmd) & 0x7F))

#define SOUND_FUN_EQ_MODE       0x01
#define SOUND_FUN_TREBLE        0x02
#define SOUND_FUN_BASS          0x03
#define SOUND_FUN_VIBRATE       0x05
#define SOUND_FUN_PLAY_PAUSE    0x06
#define SOUND_FUN_PREV          0x07
#define SOUND_FUN_NEXT          0x08
#define SOUND_FUN_VOLUME_UP     0x09
#define SOUND_FUN_VOLUME_DOWN   0x0A
#define SOUND_FUN_BLE_DISABLE   0x0B
#define SOUND_FUN_SHOW   		0x0C

#define SOUND_NOTIFY_CODE       0xFF
#define SOUND_NOTIFY_LEN        0x07
#define SOUND_NOTIFY_PLAY_STATE 0x01
#define SOUND_NOTIFY_VOLUME     0x02
#define SOUND_NOTIFY_BT_STATE   0x03

/* Constants */

/* Macros */

/* Types */
typedef struct
{
    uint8_t msg_fun;
    uint8_t msg_data;
}Sound_CMD_Typedef;

typedef struct
{
    uint8_t power_state;
    uint8_t volume;
    uint8_t bt_state;
    uint8_t play_state;
}Sound_Box_Status_Typedef;

extern uint8_t EQ_mode;
extern uint8_t sound_high_pitch;
extern uint8_t sound_low_pitch;
extern uint8_t vibrate_level;
extern uint8_t sound_volume;
extern uint8_t sound_power_state;
extern uint8_t sound_play_state;
extern uint8_t sound_bt_state;
extern QueueHandle_t Sound_Box_CMD_Queue;
extern QueueHandle_t Sound_Box_Reply_Queue;
extern QueueHandle_t Sound_Box_Status_Queue;
extern TimerHandle_t xTimer_UsartSoundTimeout;
/* Functions */
void Sound_Box_Task(void *parameter);
void UsartSoundTimeoutCallback(TimerHandle_t xTimer);
void Sound_Box_Config_Task(void *parameter);

#ifdef __cplusplus
}
#endif

#endif /* _SOUND_BOX_H_ */
