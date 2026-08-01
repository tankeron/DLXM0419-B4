/**
 * @file        ble_module.c
 * @author      KimQi
 * @date        2024-12-18
 * @copyright   Copyright (c) 2024, KimQi. All rights reserved.
 *              This file is part of an embedded project and is licensed
 *              under the terms specified in the LICENSE file.
 */

/*******************************************************
 *                  Include Files
 *******************************************************/
#include "ble_module.h"
#include "motor_hall.h"
#include "fan_heat_massage.h"
#include "remote_control.h"
#include <string.h>
/*******************************************************
 *                  Macro Definitions
 *******************************************************/

/*******************************************************
 *                  Global Variables
 *******************************************************/
uint8_t ble_tx_buf[BLE_MAX_BUF_LEN] = {0};
uint8_t ble_rx_buf[BLE_MAX_BUF_LEN] = {0};

TaskHandle_t xBleModeHandle = NULL;

QueueHandle_t ble_rx_queue = NULL;
QueueHandle_t ble_mac_queue = NULL;
TimerHandle_t xTimer_UsartTimeout = NULL;

BLE_RECEIVE_BUF_type ble_receive;
BLE_SEND_STRUCT_type ble_send;

TimerHandle_t xTimer_HeartBeatTimeout = NULL;
/*******************************************************
 *                  Function Definitions
 *******************************************************/


void BLE_USART_init(void)
{
    GPIO_InitType GPIO_InitStructure;
    USART_InitType USART_InitStructure;
    NVIC_InitType NVIC_InitStructure;
	
    RCC_AHB_Peripheral_Clock_Enable(RCC_AHB_PERIPH_GPIOB);
    RCC_APB2_Peripheral_Clock_Enable(RCC_APB2_PERIPH_UART4);
	
    NVIC_InitStructure.NVIC_IRQChannel                   = UART4_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority    = 4;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority           = 1;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Initializes(&NVIC_InitStructure);
	
    GPIO_InitStructure.Pin            = GPIO_PIN_14;    
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStructure.GPIO_Alternate = GPIO_AF7_UART4;
    GPIO_Peripheral_Initialize(GPIOB, &GPIO_InitStructure);

    GPIO_InitStructure.Pin            = GPIO_PIN_15;
    GPIO_InitStructure.GPIO_Alternate = GPIO_AF7_UART4;
    GPIO_Peripheral_Initialize(GPIOB, &GPIO_InitStructure);

    USART_InitStructure.BaudRate            = 115200;
    USART_InitStructure.WordLength          = USART_WL_8B;
    USART_InitStructure.StopBits            = USART_STPB_1;
    USART_InitStructure.Parity              = USART_PE_NO;
    USART_InitStructure.HardwareFlowControl = USART_HFCTRL_NONE;
    USART_InitStructure.Mode                = USART_MODE_RX | USART_MODE_TX;

    USART_Initializes(UART4, &USART_InitStructure);

    USART_Interrput_Enable(UART4, USART_INT_RXDNE);
    //USART_Interrput_Enable(UART4, USART_INT_IDLEF);

    USART_Enable(UART4);
}

void BLE_UART_DMA_Init(void)
{
    DMA_InitType DMA_InitStructure;
    NVIC_InitType NVIC_InitStructure;
    RCC_AHB_Peripheral_Clock_Enable(RCC_AHB_PERIPH_DMA);

    NVIC_Priority_Group_Set(NVIC_PER4_SUB0_PRIORITYGROUP);

    NVIC_InitStructure.NVIC_IRQChannel                   = DMA_Channel4_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority           = 5;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Initializes(&NVIC_InitStructure);

    /* USARTy_Tx_DMA_Channel (triggered by USARTy Tx event) Config */
    DMA_Reset(DMA_CH2);
    DMA_InitStructure.PeriphAddr = (UART4_BASE + 0x04);
    DMA_InitStructure.MemAddr = (uint32_t)ble_tx_buf;
    DMA_InitStructure.Direction = DMA_DIR_PERIPH_DST;
    DMA_InitStructure.BufSize = BLE_MAX_BUF_LEN;
    DMA_InitStructure.PeriphInc = DMA_PERIPH_INC_MODE_DISABLE;
    DMA_InitStructure.MemoryInc = DMA_MEM_INC_MODE_ENABLE;
    DMA_InitStructure.PeriphDataSize = DMA_PERIPH_DATA_WIDTH_BYTE;
    DMA_InitStructure.MemDataSize = DMA_MEM_DATA_WIDTH_BYTE;
    DMA_InitStructure.CircularMode = DMA_CIRCULAR_MODE_DISABLE;
    DMA_InitStructure.Priority = DMA_CH_PRIORITY_HIGHEST;
    DMA_InitStructure.Mem2Mem = DMA_MEM2MEM_DISABLE;
    DMA_Initializes(DMA_CH2, &DMA_InitStructure);
    DMA_Interrupts_Enable(DMA_CH2, DMA_INT_TXC);
    DMA_Channel_Request_Remap(DMA_CH2, DMA_REMAP_UART4_TX);
}

void BLE_dma_send(uint8_t *buf, uint8_t len)
{
    DMA_Memory_Address_Config(DMA_CH2, (uint32_t)buf);
    DMA_Buffer_Size_Config(DMA_CH2, len);
    USART_DMA_Transfer_Enable(UART4, USART_DMAREQ_TX);
    DMA_Channel_Enable(DMA_CH2);
}


uint8_t check_sum(uint8_t *data, uint8_t size)
{
    int sum = 0;
    while (size--)
    {
        sum += *(unsigned char *)data++;
    }
    return sum;
}

static uint8_t machine_setting_timer = 0;
static uint8_t machine_setting_show_mode = 0;
static uint8_t machine_setting_power = 0;

static uint8_t limit_percent(uint8_t value)
{
    return (value > 100) ? 100 : value;
}

static uint8_t Master485_StateReady(void)
{
    if(g_master485_state.valid == 0)
    {
        Master485_QueueCommand(REMOTE485_CMD_STATUS_QUERY, 0, 0);
        return 0;
    }
    return 1;
}

static void Master485_QueueAudio(uint8_t operation, uint8_t value)
{
    Master485_QueueCommand(REMOTE485_CMD_AUDIO_CONTROL, operation, value);
}

static void Master485_QueueLight(uint8_t operation, uint8_t value)
{
    Master485_QueueCommand(REMOTE485_CMD_LIGHT_CONTROL, operation, value);
}

void MachineAudioHandle(const uint8_t *data, uint8_t from_isr)
{
    uint8_t value;

    (void)from_isr;
    if(data[0] != 0)
    {
        Master485_QueueAudio(REMOTE485_AUDIO_EQ_SET, data[0]);
    }

    value = limit_percent(data[1]);
    Master485_QueueAudio(REMOTE485_AUDIO_TREBLE_SET, value);

    value = limit_percent(data[2]);
    Master485_QueueAudio(REMOTE485_AUDIO_BASS_SET, value);

    value = limit_percent(data[5]);
    Master485_QueueAudio(REMOTE485_AUDIO_VIBRATE_SET, value);
}

void MachineLightHandle(const uint8_t *data, uint8_t from_isr)
{
    (void)from_isr;
    Master485_QueueLight(REMOTE485_LIGHT_POWER_SET, (data[0] == 0) ? 0 : 1);
    if(data[0] != 0)
    {
        Master485_QueueLight(REMOTE485_LIGHT_BRIGHTNESS_SET, limit_percent(data[1]));
        Master485_QueueLight(REMOTE485_LIGHT_COLOR_SET, data[3]);
        Master485_QueueLight(REMOTE485_LIGHT_MODE_SET, data[4]);
    }
}
void MachineSettingHandle(const uint8_t *data, uint8_t data_len)
{
    machine_setting_timer = data[0];
    machine_setting_show_mode = data[1];
    if(data_len > 2)
    {
        machine_setting_power = data[2];
    }
    else
    {
        machine_setting_power = 0;
    }
}

void MachineBtHandle(const uint8_t *data, uint8_t from_isr)
{
    (void)from_isr;
    switch(data[1])
    {
        case 0x01:
            Master485_QueueAudio(REMOTE485_AUDIO_VOLUME_UP, 0);
        break;
        case 0x02:
            Master485_QueueAudio(REMOTE485_AUDIO_VOLUME_DOWN, 0);
        break;
        default:
        break;
    }

    if(data[2] == 0x01)
    {
        Master485_QueueAudio(REMOTE485_AUDIO_BLE_DISABLE, 0);
    }

    switch(data[3])
    {
        case 0x01:
            Master485_QueueAudio(REMOTE485_AUDIO_PLAY_PAUSE, 0);
        break;
        case 0x02:
            Master485_QueueAudio(REMOTE485_AUDIO_PREVIOUS, 0);
        break;
        case 0x03:
            Master485_QueueAudio(REMOTE485_AUDIO_NEXT, 0);
        break;
        case 0x04:
            Master485_QueueAudio(REMOTE485_AUDIO_SHOW, 0);
        break;
        default:
        break;
    }
}
volatile uint8_t ble_rx_count = 0;
static volatile uint8_t ble_rx_overflow = 0;
void UART4_IRQHandler(void)//主蓝牙芯片
{
    uint8_t rx_data;
//    uint8_t check;
    FlagStatus status;

    if (USART_Interrupt_Status_Get(UART4, USART_INT_RXDNE) == SET)
    {
        rx_data = USART_Data_Receive(UART4);
        if(ble_rx_count < BLE_MAX_BUF_LEN)
        {
            ble_rx_buf[ble_rx_count++] = rx_data;
        }
        else
        {
            ble_rx_overflow = 1;
        }
        xTimerResetFromISR(xTimer_UsartTimeout, 0);
        USART_Interrupt_Status_Clear(UART4, USART_INT_RXDNE);
    }

    if (USART_Interrupt_Status_Get(UART4, USART_INT_IDLEF) == SET)
    {
        // if(ble_rx_count > 4)
        // {
        //     check =  check_sum(ble_rx_buf,ble_rx_count-1);
        //     if(ble_rx_buf[0] == 0xd0 && ble_rx_buf[1] == 0xd0)
        //     {
        //         if(ble_rx_buf[ble_rx_count-1] == check)
        //         {
        //             xQueueSendFromISR(ble_rx_queue, &ble_rx_buf, NULL);
        //         }
        //     }
        // }
        // ble_rx_count = 0;
        status = USART_Interrupt_Status_Get(UART4,USART_INT_IDLEF);
        rx_data = USART_Data_Receive(UART4);
    }
	/* Determine if an error flag still exists and clear the error flag */
    if ((USART_Flag_Status_Get(UART4, USART_FLAG_OREF) != RESET)  || \
        (USART_Flag_Status_Get(UART4, USART_FLAG_NEF) != RESET)  || \
        (USART_Flag_Status_Get(UART4, USART_FLAG_PEF) != RESET)  || \
        (USART_Flag_Status_Get(UART4, USART_FLAG_FEF) != RESET))
    {
        /*Read the sts register first,and the read the DAT register to clear the all error flag*/
        (void)UART4->STS;
        (void)UART4->DAT;
        /* Under normal circumstances, all error flags will be cleared when the upper data is read and will not be executed here; 
           users can add their own processing according to the actual scenario. */
    }
}

void UsartTimeoutCallback(TimerHandle_t xTimer)
{
    uint8_t ble_rx_frame[BLE_MAX_BUF_LEN];
    uint8_t ble_rx_len;
    uint8_t ble_rx_frame_overflow;
    uint8_t check;
    uint8_t i;

    taskENTER_CRITICAL();
    ble_rx_len = ble_rx_count;
    ble_rx_frame_overflow = ble_rx_overflow;
    for(i = 0; i < ble_rx_len; i++)
    {
        ble_rx_frame[i] = ble_rx_buf[i];
    }
    ble_rx_count = 0;
    ble_rx_overflow = 0;
    taskEXIT_CRITICAL();

    if(ble_rx_frame_overflow != 0 || ble_rx_len <= 4)
    {
        return;
    }

    check = check_sum(ble_rx_frame, ble_rx_len - 1);
    if(ble_rx_frame[0] == 0x55 && ble_rx_frame[1] == 0xaa &&
       ble_rx_frame[ble_rx_len - 1] == check)
    {
        xQueueSend(ble_rx_queue, ble_rx_frame, NULL);
    }
}

void ble_control_Task(void* parameter)
{

	uint32_t find_data = 0;
	uint16_t motor_cmd_t[MAX_MOTOR_NUM];
	uint8_t machine_mac[6];
    uint8_t ble_rx_buf[BLE_MAX_BUF_LEN] = {0};
    uint8_t ble_tx_count = 0;
	Fan_Heat_Massage_Typedef notfiy_Fan_Heat_Massage_Data1;
	Fan_Heat_Massage_Typedef set_fan_heat_massage_temp;
    uint8_t master_state_changed;
    uint8_t reset_flag = 0;
    BLE_UART_DMA_Init();
    BLE_USART_init();
    while (1)
    {
		if (xTaskNotifyWait(0, 0, &find_data, 0) == pdTRUE)//收到搜寻按键消息，发给BLE通知遥控器
		{
			ble_tx_count = 0;
			ble_tx_buf[ble_tx_count++] = 0x55;
			ble_tx_buf[ble_tx_count++] = 0xAA;
			ble_tx_buf[ble_tx_count++] = MACHINE_FIND;
			ble_tx_buf[ble_tx_count++] = 5;
			ble_tx_buf[ble_tx_count] = check_sum(ble_tx_buf,ble_tx_count);
			BLE_dma_send(ble_tx_buf,++ble_tx_count);
		}
        if (xQueueReceive(ble_rx_queue, &ble_rx_buf, 0) == pdTRUE)//BLE通过串口发过来的数据
        {
			uint8_t lumbar_support_cmd = 0;
			switch(ble_rx_buf[2])
			{
				case MACHINE_HEARTBEAT://心跳
					xTimerReset(xTimer_HeartBeatTimeout, 0);
				break;
				case MACHINE_READ_LOCATION:
					ble_tx_count = 0;
					ble_tx_buf[ble_tx_count++] = 0x55;
					ble_tx_buf[ble_tx_count++] = 0xAA;
					ble_tx_buf[ble_tx_count++] = MACHINE_READ_LOCATION;
					ble_tx_buf[ble_tx_count++] = 13;
					ble_tx_buf[ble_tx_count++] = motor[0].cur_step>>8;
					ble_tx_buf[ble_tx_count++] = motor[0].cur_step&0x00ff;
					ble_tx_buf[ble_tx_count++] = motor[1].cur_step>>8;
					ble_tx_buf[ble_tx_count++] = motor[1].cur_step&0x00ff;
					ble_tx_buf[ble_tx_count++] = motor[2].cur_step>>8;
					ble_tx_buf[ble_tx_count++] = motor[2].cur_step&0x00ff;
					ble_tx_buf[ble_tx_count++] = motor[3].cur_step>>8;
					ble_tx_buf[ble_tx_count++] = motor[3].cur_step&0x00ff;
					ble_tx_buf[ble_tx_count] = check_sum(ble_tx_buf,ble_tx_count);
					BLE_dma_send(ble_tx_buf,++ble_tx_count);
				break;
				case MACHINE_MOTO:
					if(ble_rx_buf[3] == 0X0D)
					{
						motor_cmd_t[0] = 	ble_rx_buf[4];
						motor_cmd_t[0] = 	motor_cmd_t[0]<<8;
						motor_cmd_t[0] |= 	ble_rx_buf[5];
						motor_cmd_t[1] = 	ble_rx_buf[6];
						motor_cmd_t[1] = 	motor_cmd_t[1]<<8;
						motor_cmd_t[1] |= 	ble_rx_buf[7];
						motor_cmd_t[2] = 	ble_rx_buf[8];
						motor_cmd_t[2] = 	motor_cmd_t[2]<<8;
						motor_cmd_t[2] |= 	ble_rx_buf[9];
						motor_cmd_t[3] = 	ble_rx_buf[10];
						motor_cmd_t[3] = 	motor_cmd_t[3]<<8;
						motor_cmd_t[3] |= 	ble_rx_buf[11];
						xQueueSendFromISR( motor_queue, &motor_cmd_t, NULL);
					}
				break;
				case MACHINE_MASSAGE:
					set_fan_heat_massage_temp.msg_select = 2;
					set_fan_heat_massage_temp.Massage_level = ble_rx_buf[4];
					xQueueSend(Set_Fan_Heat_Massage_Queue1, &set_fan_heat_massage_temp, 0);
				break;
				case MACHINE_LUMBAR:
					set_fan_heat_massage_temp.msg_select = 1;
					set_fan_heat_massage_temp.Massage_level = ble_rx_buf[4];
					xQueueSend(Set_Fan_Heat_Massage_Queue1, &set_fan_heat_massage_temp, 0);
				break;
				case MACHINE_FAN:
					set_fan_heat_massage_temp.msg_select = 3;
					set_fan_heat_massage_temp.fan_level = ble_rx_buf[4];
					xQueueSend(Set_Fan_Heat_Massage_Queue1, &set_fan_heat_massage_temp, 0);
				break;
				case MACHINE_HEAT:
					set_fan_heat_massage_temp.msg_select = 4;
					set_fan_heat_massage_temp.hot_level = ble_rx_buf[4];
					xQueueSend(Set_Fan_Heat_Massage_Queue1, &set_fan_heat_massage_temp, 0);
				break;
                case MACHINE_AUDIO:
                    if(ble_rx_buf[3] >= 11)
                    {
                        MachineAudioHandle(&ble_rx_buf[4], 0);
                    }
                break;
                case MACHINE_LIGHT:
                    if(ble_rx_buf[3] >= 10)
                    {
                        MachineLightHandle(&ble_rx_buf[4], 0);
                    }
                    else
                    {
                        Master485_QueueLight(REMOTE485_LIGHT_POWER_SET, 0);
                    }
                break;
                case MACHINE_SETTING:
                    if(ble_rx_buf[3] >= 7)
                    {
                        MachineSettingHandle(&ble_rx_buf[4], ble_rx_buf[3] - 5);
                    }
                break;
                case MACHINE_BT:
                    if(ble_rx_buf[3] >= 9)
                    {
                        MachineBtHandle(&ble_rx_buf[4], 0);
                    }
                break;
                case MACHINE_BLE_REST:
                    Master485_QueueAudio(REMOTE485_AUDIO_AURACAST_TOGGLE, 0);
                break;
                case MACHINE_BLE_DISCONNECT:
                    Master485_QueueAudio(REMOTE485_AUDIO_BLE_DISABLE, 0);
                break;
                case MACHINE_UP_LIGHT:
                    if(Master485_StateReady())
                    {
                        uint8_t color = (g_master485_state.light_color >= 8) ? 1 : (uint8_t)(g_master485_state.light_color + 1);
                        Master485_QueueLight(REMOTE485_LIGHT_COLOR_SET, color);
                    }
                break;
                case MACHINE_DOWN_LIGHT:
                    if(Master485_StateReady())
                    {
                        uint8_t color = (g_master485_state.light_color <= 1) ? 8 : (uint8_t)(g_master485_state.light_color - 1);
                        Master485_QueueLight(REMOTE485_LIGHT_COLOR_SET, color);
                    }
                break;
                case MACHINE_UP_SHAKE:
                    if(Master485_StateReady())
                    {
                        Master485_QueueAudio(REMOTE485_AUDIO_VIBRATE_SET, (g_master485_state.vibrate >= 95) ? 100 : (uint8_t)(g_master485_state.vibrate + 5));
                    }
                break;
                case MACHINE_DOWN_SHAKE:
                    if(Master485_StateReady())
                    {
                        Master485_QueueAudio(REMOTE485_AUDIO_VIBRATE_SET, (g_master485_state.vibrate < 5) ? 0 : (uint8_t)(g_master485_state.vibrate - 5));
                    }
                break;
                case MACHINE_UP_VOL:
                    Master485_QueueAudio(REMOTE485_AUDIO_VOLUME_UP, 0);
                break;
                case MACHINE_DOWN_VOL:
                    Master485_QueueAudio(REMOTE485_AUDIO_VOLUME_DOWN, 0);
                break;
            }
        }
		if (xQueueReceive(cs_status_Queue, &notfiy_Fan_Heat_Massage_Data1, 0) == pdTRUE)//风机更新过来的状态，通过串口发给BLE跟新给手控器
		{
			ble_tx_count = 0;
			ble_tx_buf[ble_tx_count++] = 0x55;
			ble_tx_buf[ble_tx_count++] = 0xAA;
			ble_tx_buf[ble_tx_count++] = MACHINE_MASSAGE;
			ble_tx_buf[ble_tx_count++] = 8;
			ble_tx_buf[ble_tx_count++] = notfiy_Fan_Heat_Massage_Data1.Massage_level;
			ble_tx_buf[ble_tx_count++] = notfiy_Fan_Heat_Massage_Data1.fan_level;
			ble_tx_buf[ble_tx_count++] = notfiy_Fan_Heat_Massage_Data1.hot_level;
			ble_tx_buf[ble_tx_count] = check_sum(ble_tx_buf,ble_tx_count);
			BLE_dma_send(ble_tx_buf,++ble_tx_count);
		}
        if (xQueueReceive(Master485_StateChanged_Queue, &master_state_changed, 0) == pdTRUE && g_master485_state.valid)
        {
            ble_tx_count = 0;
            ble_tx_buf[ble_tx_count++] = 0x55;
            ble_tx_buf[ble_tx_count++] = 0xAA;
            ble_tx_buf[ble_tx_count++] = MACHINE_BT_STATUS;
            ble_tx_buf[ble_tx_count++] = 9;
            ble_tx_buf[ble_tx_count++] = g_master485_state.sound_power;
            ble_tx_buf[ble_tx_count++] = g_master485_state.volume;
            ble_tx_buf[ble_tx_count++] = g_master485_state.bt_state;
            ble_tx_buf[ble_tx_count++] = g_master485_state.play_state;
            ble_tx_buf[ble_tx_count] = check_sum(ble_tx_buf,ble_tx_count);
            BLE_dma_send(ble_tx_buf,++ble_tx_count);
        }
        vTaskDelay(1);
    }
}
