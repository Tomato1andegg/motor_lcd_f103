#include "data_log.h"

#include <stdio.h>

#include "main.h"

#define DATA_LOG_BAUDRATE        115200U
#define DATA_LOG_TX_TIMEOUT      1000000U

static uint8_t s_data_log_ready;

static void DataLog_WriteString(const char *text);
static uint32_t DataLog_UsartBrr(uint32_t pclk_hz, uint32_t baudrate);

void DataLog_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_AFIO_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();

    GPIO_InitStruct.Pin = GPIO_PIN_9;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    USART1->CR1 = 0U;
    USART1->CR2 = 0U;
    USART1->CR3 = 0U;
    USART1->BRR = DataLog_UsartBrr(HAL_RCC_GetPCLK2Freq(), DATA_LOG_BAUDRATE);
    USART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;

    s_data_log_ready = 1U;
    DataLog_WriteString("\r\n");
}

void DataLog_WriteCsvHeader(void)
{
    DataLog_WriteString("time_ms,source,duty_percent,voltage_v,rpm\r\n");
}

void DataLog_WriteSample(uint32_t time_ms,
                         const char *source,
                         uint8_t duty_percent,
                         uint32_t voltage_mv,
                         int32_t rpm_x10)
{
    char line[96];
    const uint32_t voltage_int = voltage_mv / 1000U;
    const uint32_t voltage_frac = (voltage_mv % 1000U) / 10U;

    if (rpm_x10 < 0)
    {
        const int32_t rpm_abs = -rpm_x10;
        snprintf(line, sizeof(line), "%lu,%s,%u,%lu.%02lu,-%ld.%ld\r\n",
                 (unsigned long)time_ms,
                 source,
                 duty_percent,
                 (unsigned long)voltage_int,
                 (unsigned long)voltage_frac,
                 (long)(rpm_abs / 10L),
                 (long)(rpm_abs % 10L));
    }
    else
    {
        snprintf(line, sizeof(line), "%lu,%s,%u,%lu.%02lu,%ld.%ld\r\n",
                 (unsigned long)time_ms,
                 source,
                 duty_percent,
                 (unsigned long)voltage_int,
                 (unsigned long)voltage_frac,
                 (long)(rpm_x10 / 10L),
                 (long)(rpm_x10 % 10L));
    }

    DataLog_WriteString(line);
}

static void DataLog_WriteString(const char *text)
{
    if (s_data_log_ready == 0U)
    {
        return;
    }

    while (*text != '\0')
    {
        uint32_t timeout = DATA_LOG_TX_TIMEOUT;

        while (((USART1->SR & USART_SR_TXE) == 0U) && (timeout > 0U))
        {
            timeout--;
        }

        if (timeout == 0U)
        {
            return;
        }

        USART1->DR = (uint8_t)(*text);
        text++;
    }
}

static uint32_t DataLog_UsartBrr(uint32_t pclk_hz, uint32_t baudrate)
{
    return (pclk_hz + (baudrate / 2U)) / baudrate;
}
