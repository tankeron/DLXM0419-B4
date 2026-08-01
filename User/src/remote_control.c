#include "remote_control.h"
#include <string.h>

#define REMOTE485_TX_TURNAROUND_MS  2
#define REMOTE485_REPLY_TIMEOUT_MS  500
#define REMOTE485_POLL_INTERVAL_MS  200

static uint8_t remote_tx_buf[REMOTE485_MAX_FRAME_LEN] = {0};
static volatile uint8_t remote_rx_buf[REMOTE485_MAX_FRAME_LEN] = {0};
static volatile uint8_t remote_rx_count = 0;

QueueHandle_t Remote485_Rx_Queue = NULL;
QueueHandle_t Master485_Command_Queue = NULL;
QueueHandle_t Master485_StateChanged_Queue = NULL;
volatile Master485_State_Typedef g_master485_state = {0};

void vDummyCallback(TimerHandle_t xTimer)
{
    (void)xTimer;
}

static void Remote485_DirectionTx(void)
{
    GPIO_Pins_Set(GPIOB, GPIO_PIN_2);
}

static void Remote485_DirectionRx(void)
{
    GPIO_Pins_Reset(GPIOB, GPIO_PIN_2);
}

static void RwIoInit(void)
{
    GPIO_InitType GPIO_InitStructure;

    RCC_AHB_Peripheral_Clock_Enable(RCC_AHB_PERIPH_GPIOB);
    GPIO_Structure_Initialize(&GPIO_InitStructure);
    GPIO_InitStructure.Pin = GPIO_PIN_2;
    GPIO_InitStructure.GPIO_Mode = GPIO_MODE_OUT_PP;
    GPIO_InitStructure.GPIO_Current = GPIO_DS_4MA;
    GPIO_Peripheral_Initialize(GPIOB, &GPIO_InitStructure);
    Remote485_DirectionRx();
}

static void UART3_init(void)
{
    GPIO_InitType GPIO_InitStructure;
    USART_InitType USART_InitStructure;
    NVIC_InitType NVIC_InitStructure;

    RCC_AHB_Peripheral_Clock_Enable(RCC_AHB_PERIPH_GPIOB);
    RCC_APB2_Peripheral_Clock_Enable(RCC_APB2_PERIPH_AFIO);
    RCC_APB2_Peripheral_Clock_Enable(RCC_APB2_PERIPH_UART3);

    NVIC_Priority_Group_Set(NVIC_PER4_SUB0_PRIORITYGROUP);
    NVIC_InitStructure.NVIC_IRQChannel = UART3_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 5;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Initializes(&NVIC_InitStructure);

    GPIO_Structure_Initialize(&GPIO_InitStructure);
    GPIO_InitStructure.Pin = GPIO_PIN_10;
    GPIO_InitStructure.GPIO_Mode = GPIO_MODE_AF_PP;
    GPIO_InitStructure.GPIO_Alternate = GPIO_AF10_UART3;
    GPIO_Peripheral_Initialize(GPIOB, &GPIO_InitStructure);

    GPIO_InitStructure.Pin = GPIO_PIN_11;
    GPIO_InitStructure.GPIO_Mode = GPIO_MODE_AF_PP;
    GPIO_InitStructure.GPIO_Alternate = GPIO_AF10_UART3;
    GPIO_Peripheral_Initialize(GPIOB, &GPIO_InitStructure);

    USART_InitStructure.BaudRate = 115200;
    USART_InitStructure.WordLength = USART_WL_8B;
    USART_InitStructure.StopBits = USART_STPB_1;
    USART_InitStructure.Parity = USART_PE_NO;
    USART_InitStructure.HardwareFlowControl = USART_HFCTRL_NONE;
    USART_InitStructure.Mode = USART_MODE_RX | USART_MODE_TX;
    USART_Initializes(UART3, &USART_InitStructure);

    USART_Interrput_Enable(UART3, USART_INT_RXDNE);
    USART_Enable(UART3);
}

static uint8_t Remote485_CheckSum(const uint8_t *data, uint8_t size)
{
    uint8_t sum = 0;

    while(size--)
    {
        sum += *data++;
    }
    return sum;
}

static void Remote485_SendFrame(uint8_t type, uint8_t sequence, const uint8_t *payload, uint8_t payload_len)
{
    uint8_t i;
    uint8_t tx_len = 0;

    remote_tx_buf[tx_len++] = REMOTE485_FRAME_HEADER0;
    remote_tx_buf[tx_len++] = REMOTE485_FRAME_HEADER1;
    remote_tx_buf[tx_len++] = type;
    remote_tx_buf[tx_len++] = sequence;
    remote_tx_buf[tx_len++] = payload_len;
    for(i = 0; i < payload_len; i++)
    {
        remote_tx_buf[tx_len++] = payload[i];
    }
    remote_tx_buf[tx_len] = Remote485_CheckSum(remote_tx_buf, tx_len);
    tx_len++;

    vTaskDelay(pdMS_TO_TICKS(REMOTE485_TX_TURNAROUND_MS));
    Remote485_DirectionTx();
    vTaskDelay(pdMS_TO_TICKS(1));

    for(i = 0; i < tx_len; i++)
    {
        while(USART_Flag_Status_Get(UART3, USART_FLAG_TXDE) != SET)
        {
        }
        USART_Data_Send(UART3, remote_tx_buf[i]);
    }
    while(USART_Flag_Status_Get(UART3, USART_FLAG_TXC) != SET)
    {
    }
    Remote485_DirectionRx();
}

static void Master485_UpdateState(const uint8_t *payload)
{
    Master485_State_Typedef previous;
    uint8_t changed = 0;

    memcpy(&previous, (const void *)&g_master485_state, sizeof(previous));
    g_master485_state.valid = 1;
    g_master485_state.online = 1;
    g_master485_state.last_result = payload[0];
    g_master485_state.sound_power = payload[1];
    g_master485_state.eq_mode = payload[2];
    g_master485_state.treble = payload[3];
    g_master485_state.bass = payload[4];
    g_master485_state.vibrate = payload[5];
    g_master485_state.volume = payload[6];
    g_master485_state.play_state = payload[7];
    g_master485_state.bt_state = payload[8];
    g_master485_state.light_power = payload[9];
    g_master485_state.light_brightness = payload[10];
    g_master485_state.light_color = payload[11];
    g_master485_state.light_mode = payload[12];

    if(memcmp(&previous, (const void *)&g_master485_state, sizeof(previous)) != 0)
    {
        changed = 1;
    }
    if(changed && Master485_StateChanged_Queue != NULL)
    {
        xQueueOverwrite(Master485_StateChanged_Queue, &changed);
    }
}

static void Master485_SetOffline(void)
{
    uint8_t changed = 1;

    if(g_master485_state.online != 0)
    {
        g_master485_state.online = 0;
        if(Master485_StateChanged_Queue != NULL)
        {
            xQueueOverwrite(Master485_StateChanged_Queue, &changed);
        }
    }
}

static BaseType_t Master485_Transaction(uint8_t type, uint8_t operation, uint8_t value, uint8_t *sequence)
{
    Remote485_Frame_Typedef reply;
    uint8_t payload[2];
    uint8_t payload_len;
    uint8_t retry;

    if(type == REMOTE485_CMD_STATUS_QUERY)
    {
        payload_len = 0;
    }
    else
    {
        payload[0] = operation;
        payload[1] = value;
        payload_len = 2;
    }

    for(retry = 0; retry < 2; retry++)
    {
        Remote485_SendFrame(type, *sequence, payload, payload_len);
        if(xQueueReceive(Remote485_Rx_Queue, &reply, pdMS_TO_TICKS(REMOTE485_REPLY_TIMEOUT_MS)) == pdTRUE &&
           reply.type == REMOTE485_RSP_STATUS &&
           reply.sequence == *sequence &&
           reply.payload_len == REMOTE485_MAX_PAYLOAD_LEN)
        {
            Master485_UpdateState(reply.payload);
            (*sequence)++;
            return pdTRUE;
        }
    }

    (*sequence)++;
    Master485_SetOffline();
    return pdFALSE;
}

BaseType_t Master485_QueueCommand(uint8_t type, uint8_t operation, uint8_t value)
{
    Remote485_Command_Typedef command;

    if(Master485_Command_Queue == NULL)
    {
        return pdFALSE;
    }
    command.type = type;
    command.operation = operation;
    command.value = value;
    return xQueueSend(Master485_Command_Queue, &command, 0);
}

void Remote_Task(void *parameter)
{
    Remote485_Command_Typedef command;
    uint8_t sequence = 0;
    TickType_t last_request_tick;

    (void)parameter;
    RwIoInit();
    UART3_init();

    /* Query once at boot so BLE target commands use B3's current state. */
    Master485_Transaction(REMOTE485_CMD_STATUS_QUERY, 0, 0, &sequence);
    last_request_tick = xTaskGetTickCount();

    while(1)
    {
        if(xQueueReceive(Master485_Command_Queue, &command, pdMS_TO_TICKS(10)) == pdTRUE)
        {
            Master485_Transaction(command.type, command.operation, command.value, &sequence);
            last_request_tick = xTaskGetTickCount();
        }
        else if((xTaskGetTickCount() - last_request_tick) >= pdMS_TO_TICKS(REMOTE485_POLL_INTERVAL_MS))
        {
            Master485_Transaction(REMOTE485_CMD_STATUS_QUERY, 0, 0, &sequence);
            last_request_tick = xTaskGetTickCount();
        }
    }
}

static void Remote485_RxByte(uint8_t rx_data)
{
    Remote485_Frame_Typedef frame;
    uint8_t frame_len;
    uint8_t i;

    if(remote_rx_count == 0)
    {
        if(rx_data == REMOTE485_FRAME_HEADER0)
        {
            remote_rx_buf[remote_rx_count++] = rx_data;
        }
        return;
    }

    if(remote_rx_count == 1)
    {
        if(rx_data == REMOTE485_FRAME_HEADER1)
        {
            remote_rx_buf[remote_rx_count++] = rx_data;
        }
        else if(rx_data == REMOTE485_FRAME_HEADER0)
        {
            remote_rx_buf[0] = rx_data;
        }
        else
        {
            remote_rx_count = 0;
        }
        return;
    }

    if(remote_rx_count >= REMOTE485_MAX_FRAME_LEN)
    {
        remote_rx_count = 0;
        return;
    }

    remote_rx_buf[remote_rx_count++] = rx_data;
    if(remote_rx_count == 5 && remote_rx_buf[4] > REMOTE485_MAX_PAYLOAD_LEN)
    {
        remote_rx_count = 0;
        return;
    }

    if(remote_rx_count < 5)
    {
        return;
    }

    frame_len = (uint8_t)(remote_rx_buf[4] + 6);
    if(remote_rx_count == frame_len)
    {
        if(remote_rx_buf[frame_len - 1] == Remote485_CheckSum((const uint8_t *)remote_rx_buf, frame_len - 1))
        {
            frame.type = remote_rx_buf[2];
            frame.sequence = remote_rx_buf[3];
            frame.payload_len = remote_rx_buf[4];
            for(i = 0; i < frame.payload_len; i++)
            {
                frame.payload[i] = remote_rx_buf[5 + i];
            }
            xQueueSendFromISR(Remote485_Rx_Queue, &frame, NULL);
        }
        remote_rx_count = 0;
    }
	/* Determine if an error flag still exists and clear the error flag */
    if ((USART_Flag_Status_Get(UART3, USART_FLAG_OREF) != RESET)  || \
        (USART_Flag_Status_Get(UART3, USART_FLAG_NEF) != RESET)  || \
        (USART_Flag_Status_Get(UART3, USART_FLAG_PEF) != RESET)  || \
        (USART_Flag_Status_Get(UART3, USART_FLAG_FEF) != RESET))
    {
        /*Read the sts register first,and the read the DAT register to clear the all error flag*/
        (void)UART3->STS;
        (void)UART3->DAT;
        /* Under normal circumstances, all error flags will be cleared when the upper data is read and will not be executed here; 
           users can add their own processing according to the actual scenario. */
    }
}

void UART3_IRQHandler(void)
{
    if(USART_Interrupt_Status_Get(UART3, USART_INT_RXDNE) == SET)
    {
        Remote485_RxByte(USART_Data_Receive(UART3));
        USART_Interrupt_Status_Clear(UART3, USART_INT_RXDNE);
    }
    if ((USART_Flag_Status_Get(UART3, USART_FLAG_OREF) != RESET) ||
        (USART_Flag_Status_Get(UART3, USART_FLAG_NEF) != RESET) ||
        (USART_Flag_Status_Get(UART3, USART_FLAG_PEF) != RESET) ||
        (USART_Flag_Status_Get(UART3, USART_FLAG_FEF) != RESET))
    {
        (void)UART3->STS;
        (void)UART3->DAT;
    }
}
