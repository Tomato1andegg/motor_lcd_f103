#include "app.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "lcd.h"
#include "main.h"
#include "tim.h"
#include "data_log.h"
#include "ui_assets.h"

#define MOTOR_SUPPLY_MV             6000U
#define PWM_PERIOD_TICKS            100U
#define WAVE_STEPS                  128U
#define WAVE_DISPLAY_PERIODS        4U
#define WAVE_TOTAL_STEPS            (WAVE_STEPS * WAVE_DISPLAY_PERIODS)
#define WAVE_UPDATE_MS              500U
#define SPEED_UPDATE_MS             100U
#define UI_UPDATE_MS                200U
#define KEY_SCAN_MS                 20U
#define KEY_DEBOUNCE_COUNT          3U

#define ENCODER_BASE_PPR            7L
#define ENCODER_GEAR_RATIO          100L
#define ENCODER_COUNTS_PER_REV      (ENCODER_BASE_PPR * ENCODER_GEAR_RATIO * 4L)

#define MOTOR_IN1_GPIO_PORT         GPIOF
#define MOTOR_IN1_GPIO_PIN          GPIO_PIN_0
#define MOTOR_IN2_GPIO_PORT         GPIOF
#define MOTOR_IN2_GPIO_PIN          GPIO_PIN_1

#define KEY1_GPIO_PORT              GPIOE
#define KEY1_GPIO_PIN               GPIO_PIN_3
#define KEY0_GPIO_PORT              GPIOE
#define KEY0_GPIO_PIN               GPIO_PIN_4

#define UI_LABEL_X                  24U
#define UI_VALUE_X                  160U
#define UI_VOLTAGE_Y                78U
#define UI_SPEED_Y                  126U
#define UI_GRAPH_X                  20U
#define UI_GRAPH_Y                  178U
#define UI_GRAPH_MARGIN             8U
#define UI_GRAPH_BOTTOM_MARGIN      20U

typedef enum
{
    WAVE_SINE = 0,
    WAVE_COMPLEX,
    WAVE_COS_TRI,
    WAVE_COUNT
} WaveSource;

static const uint8_t s_sine_duty[WAVE_STEPS] =
{
    50, 52, 55, 57, 60, 62, 65, 67, 69, 71, 74, 76, 78, 80, 82, 84,
    85, 87, 89, 90, 92, 93, 94, 95, 96, 97, 98, 99, 99, 99, 100, 100,
    100, 100, 100, 99, 99, 99, 98, 97, 96, 95, 94, 93, 92, 90, 89, 87,
    85, 84, 82, 80, 78, 76, 74, 71, 69, 67, 65, 62, 60, 57, 55, 52,
    50, 48, 45, 43, 40, 38, 35, 33, 31, 29, 26, 24, 22, 20, 18, 16,
    15, 13, 11, 10, 8, 7, 6, 5, 4, 3, 2, 1, 1, 1, 0, 0,
    0, 0, 0, 1, 1, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 13,
    15, 16, 18, 20, 22, 24, 26, 29, 31, 33, 35, 38, 40, 43, 45, 48
};

static volatile uint8_t s_pwm_duty;
static volatile uint8_t s_pwm_counter;

static WaveSource s_wave_source = WAVE_SINE;
static uint16_t s_wave_index;
static uint8_t s_output_duty;
static uint32_t s_output_mv;
static int32_t s_rpm_x10;
static int16_t s_last_encoder_count;

static uint8_t s_key0_last = 1U;
static uint8_t s_key1_last = 1U;
static uint8_t s_key0_stable_count;
static uint8_t s_key1_stable_count;

static void App_DrawStaticUi(void);
static void App_DrawRuntimeUi(void);
static void App_DrawWaveGraph(void);
static void App_DrawBitmap(uint16_t x, uint16_t y, const UiBitmap *bitmap, uint16_t fg, uint16_t bg);
static void App_HandleKeys(void);
static void App_UpdateWave(void);
static void App_UpdateSpeed(void);
static void App_LogSample(void);
static uint8_t App_GetWaveDuty(WaveSource source, uint16_t index);
static uint8_t App_GetComplexDuty(uint16_t index);
static void App_SetMotorDuty(uint8_t duty);
static void App_StopMotor(void);
static void App_NextWave(void);
static void App_PreviousWave(void);
static uint8_t App_KeyPressed(GPIO_TypeDef *port, uint16_t pin, uint8_t *last, uint8_t *stable_count);
static const char *App_WaveName(WaveSource source);

void App_Init(void)
{
    App_StopMotor();

    g_point_color = BLACK;
    g_back_color = WHITE;

    lcd_init();
    lcd_display_dir(1);
    lcd_clear(WHITE);
    LCD_BL(1);

    __HAL_TIM_SET_COUNTER(&htim4, 0);
    s_last_encoder_count = 0;
    HAL_TIM_Encoder_Start(&htim4, TIM_CHANNEL_ALL);
    HAL_TIM_Base_Start_IT(&htim6);

    DataLog_Init();
    DataLog_WriteCsvHeader();
    App_LogSample();

    App_DrawStaticUi();
    App_DrawRuntimeUi();
}

void App_Task(void)
{
    static uint32_t last_key_tick;
    static uint32_t last_wave_tick;
    static uint32_t last_speed_tick;
    static uint32_t last_ui_tick;
    const uint32_t now = HAL_GetTick();

    if ((now - last_key_tick) >= KEY_SCAN_MS)
    {
        last_key_tick = now;
        App_HandleKeys();
    }

    if ((now - last_wave_tick) >= WAVE_UPDATE_MS)
    {
        last_wave_tick = now;
        App_UpdateWave();
    }

    if ((now - last_speed_tick) >= SPEED_UPDATE_MS)
    {
        last_speed_tick = now;
        App_UpdateSpeed();
    }

    if ((now - last_ui_tick) >= UI_UPDATE_MS)
    {
        last_ui_tick = now;
        App_DrawRuntimeUi();
    }
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance != TIM6)
    {
        return;
    }

    s_pwm_counter++;
    if (s_pwm_counter >= PWM_PERIOD_TICKS)
    {
        s_pwm_counter = 0;
    }

    if ((s_pwm_duty > 0U) && (s_pwm_counter < s_pwm_duty))
    {
        HAL_GPIO_WritePin(MOTOR_IN1_GPIO_PORT, MOTOR_IN1_GPIO_PIN, GPIO_PIN_SET);
        HAL_GPIO_WritePin(MOTOR_IN2_GPIO_PORT, MOTOR_IN2_GPIO_PIN, GPIO_PIN_RESET);
    }
    else
    {
        HAL_GPIO_WritePin(MOTOR_IN1_GPIO_PORT, MOTOR_IN1_GPIO_PIN, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(MOTOR_IN2_GPIO_PORT, MOTOR_IN2_GPIO_PIN, GPIO_PIN_RESET);
    }
}

static void App_DrawStaticUi(void)
{
    uint16_t title_x = 20U;

    if (lcddev.width > UI_TITLE_ZH.width)
    {
        title_x = (uint16_t)((lcddev.width - UI_TITLE_ZH.width) / 2U);
    }

    lcd_clear(WHITE);
    App_DrawBitmap(title_x, 22U, &UI_TITLE_ZH, BLACK, WHITE);
    lcd_draw_hline(20U, 58U, (uint16_t)(lcddev.width - 40U), LGRAY);
    App_DrawBitmap(UI_LABEL_X, UI_VOLTAGE_Y, &UI_VOLTAGE_ZH, BLACK, WHITE);
    App_DrawBitmap(UI_LABEL_X, UI_SPEED_Y, &UI_SPEED_ZH, BLACK, WHITE);
    App_DrawWaveGraph();
}

static void App_DrawRuntimeUi(void)
{
    char text[32];
    uint32_t voltage_int = s_output_mv / 1000U;
    uint32_t voltage_frac = (s_output_mv % 1000U) / 10U;
    int32_t rpm = s_rpm_x10;

    lcd_fill(UI_VALUE_X, UI_VOLTAGE_Y, (uint16_t)(lcddev.width - 20U), (uint16_t)(UI_VOLTAGE_Y + 31U), WHITE);
    snprintf(text, sizeof(text), "%lu.%02lu V", (unsigned long)voltage_int, (unsigned long)voltage_frac);
    lcd_show_string(UI_VALUE_X, UI_VOLTAGE_Y, 180U, 32U, 24U, text, BLUE);

    lcd_fill(UI_VALUE_X, UI_SPEED_Y, (uint16_t)(lcddev.width - 20U), (uint16_t)(UI_SPEED_Y + 31U), WHITE);
    if (rpm < 0)
    {
        snprintf(text, sizeof(text), "-%ld.%ld RPM", (long)(-rpm / 10L), (long)(-rpm % 10L));
    }
    else
    {
        snprintf(text, sizeof(text), "%ld.%ld RPM", (long)(rpm / 10L), (long)(rpm % 10L));
    }
    lcd_show_string(UI_VALUE_X, UI_SPEED_Y, 220U, 32U, 24U, text, RED);

    App_DrawWaveGraph();
}

static void App_DrawWaveGraph(void)
{
    char text[32];
    uint16_t prev_x = 0U;
    uint16_t prev_y = 0U;
    uint16_t i;
    const uint16_t box_x0 = UI_GRAPH_X;
    const uint16_t box_y0 = UI_GRAPH_Y;
    const uint16_t box_x1 = (uint16_t)(lcddev.width - UI_GRAPH_X);
    const uint16_t box_y1 = (uint16_t)(lcddev.height - UI_GRAPH_BOTTOM_MARGIN);
    const uint16_t plot_x0 = (uint16_t)(box_x0 + UI_GRAPH_MARGIN);
    const uint16_t plot_x1 = (uint16_t)(box_x1 - UI_GRAPH_MARGIN);
    const uint16_t plot_y0 = (uint16_t)(box_y0 + 28U);
    const uint16_t plot_y1 = (uint16_t)(box_y1 - UI_GRAPH_MARGIN);
    const uint16_t plot_w = (uint16_t)(plot_x1 - plot_x0);
    const uint16_t plot_h = (uint16_t)(plot_y1 - plot_y0);
    const uint16_t cursor_x = (uint16_t)(plot_x0 + ((s_wave_index % WAVE_TOTAL_STEPS) * plot_w) / (WAVE_TOTAL_STEPS - 1U));

    if ((box_x1 <= (box_x0 + 40U)) || (box_y1 <= (box_y0 + 50U)))
    {
        return;
    }

    lcd_fill(box_x0, box_y0, box_x1, box_y1, WHITE);
    lcd_draw_rectangle(box_x0, box_y0, box_x1, box_y1, LGRAY);

    snprintf(text, sizeof(text), "SRC: %s  KEY0/KEY1", App_WaveName(s_wave_source));
    lcd_show_string((uint16_t)(box_x0 + 6U), (uint16_t)(box_y0 + 5U),
                    (uint16_t)(box_x1 - box_x0 - 12U), 18U, 16U, text, BLACK);

    lcd_draw_hline(plot_x0, plot_y0, (uint16_t)(plot_w + 1U), LGRAY);
    lcd_draw_hline(plot_x0, (uint16_t)(plot_y0 + (plot_h / 2U)), (uint16_t)(plot_w + 1U), LGRAY);
    lcd_draw_hline(plot_x0, plot_y1, (uint16_t)(plot_w + 1U), LGRAY);

    for (i = 0U; i < WAVE_TOTAL_STEPS; i++)
    {
        const uint8_t duty = App_GetWaveDuty(s_wave_source, i);
        const uint16_t x = (uint16_t)(plot_x0 + (i * plot_w) / (WAVE_TOTAL_STEPS - 1U));
        const uint16_t y = (uint16_t)(plot_y1 - ((uint16_t)duty * plot_h) / 100U);

        if (i > 0U)
        {
            lcd_draw_line(prev_x, prev_y, x, y, BLUE);
        }

        prev_x = x;
        prev_y = y;
    }

    lcd_draw_line(cursor_x, plot_y0, cursor_x, plot_y1, RED);
}

static void App_DrawBitmap(uint16_t x, uint16_t y, const UiBitmap *bitmap, uint16_t fg, uint16_t bg)
{
    uint16_t row;
    const uint16_t bytes_per_row = (uint16_t)((bitmap->width + 7U) / 8U);

    for (row = 0; row < bitmap->height; row++)
    {
        uint16_t col;

        for (col = 0; col < bitmap->width; col++)
        {
            const uint8_t byte = bitmap->data[(row * bytes_per_row) + (col / 8U)];
            const uint8_t bit = (uint8_t)(0x80U >> (col & 0x07U));
            lcd_draw_point((uint16_t)(x + col), (uint16_t)(y + row), (byte & bit) ? fg : bg);
        }
    }
}

static void App_HandleKeys(void)
{
    if (App_KeyPressed(KEY0_GPIO_PORT, KEY0_GPIO_PIN, &s_key0_last, &s_key0_stable_count) != 0U)
    {
        App_NextWave();
    }

    if (App_KeyPressed(KEY1_GPIO_PORT, KEY1_GPIO_PIN, &s_key1_last, &s_key1_stable_count) != 0U)
    {
        App_PreviousWave();
    }
}

static void App_UpdateWave(void)
{
    const uint8_t duty = App_GetWaveDuty(s_wave_source, s_wave_index);

    App_SetMotorDuty(duty);
    App_LogSample();

    s_wave_index++;
    if (s_wave_index >= WAVE_TOTAL_STEPS)
    {
        s_wave_index = 0;
    }
}

static void App_UpdateSpeed(void)
{
    const int16_t now_count = (int16_t)__HAL_TIM_GET_COUNTER(&htim4);
    const int16_t diff = (int16_t)(now_count - s_last_encoder_count);

    s_last_encoder_count = now_count;
    s_rpm_x10 = ((int32_t)diff * 6000L) / ENCODER_COUNTS_PER_REV;
}

static void App_LogSample(void)
{
    DataLog_WriteSample(HAL_GetTick(),
                        App_WaveName(s_wave_source),
                        s_output_duty,
                        s_output_mv,
                        s_rpm_x10);
}

static uint8_t App_GetWaveDuty(WaveSource source, uint16_t index)
{
    uint16_t duty;
    const uint16_t phase = index % WAVE_STEPS;

    switch (source)
    {
        case WAVE_COMPLEX:
            duty = App_GetComplexDuty(index % WAVE_TOTAL_STEPS);
            break;

        case WAVE_COS_TRI:
            if (phase < (WAVE_STEPS / 2U))
            {
                duty = s_sine_duty[(phase + (WAVE_STEPS / 4U)) % WAVE_STEPS];
            }
            else
            {
                const uint16_t tri_index = (uint16_t)(phase - (WAVE_STEPS / 2U));
                duty = (uint16_t)((tri_index * 100U) / ((WAVE_STEPS / 2U) - 1U));
            }
            break;

        case WAVE_SINE:
        default:
            duty = s_sine_duty[phase];
            break;
    }

    if (duty > 100U)
    {
        duty = 100U;
    }

    return (uint8_t)duty;
}

static uint8_t App_GetComplexDuty(uint16_t index)
{
    int32_t duty = 48L;
    const int32_t slow = (int32_t)s_sine_duty[(index + 11U) % WAVE_STEPS] - 50L;
    const int32_t mid = (int32_t)s_sine_duty[((index * 3U) + 37U) % WAVE_STEPS] - 50L;
    const int32_t fast = (int32_t)s_sine_duty[((index * 5U) + 83U) % WAVE_STEPS] - 50L;
    const int32_t wander = (int32_t)((index * 29U + (index / 7U) * 13U) % 19U) - 9L;

    duty += (slow * 30L) / 50L;
    duty += (mid * 16L) / 50L;
    duty += (fast * 8L) / 50L;
    duty += wander;

    if ((index >= 56U) && (index < 88U))
    {
        duty += 10L;
    }
    else if ((index >= 146U) && (index < 174U))
    {
        duty -= 13L;
    }
    else if ((index >= 235U) && (index < 288U))
    {
        duty += (int32_t)((index - 235U) / 4U);
    }
    else if ((index >= 360U) && (index < 420U))
    {
        duty -= (int32_t)((420U - index) / 5U);
    }
    else if ((index >= 466U) && (index < 496U))
    {
        duty += 7L;
    }

    if (duty < 12L)
    {
        duty = 12L;
    }
    else if (duty > 88L)
    {
        duty = 88L;
    }

    return (uint8_t)duty;
}

static void App_SetMotorDuty(uint8_t duty)
{
    if (duty > 100U)
    {
        duty = 100U;
    }

    __disable_irq();
    s_pwm_duty = duty;
    __enable_irq();

    s_output_duty = duty;
    s_output_mv = ((uint32_t)duty * MOTOR_SUPPLY_MV) / 100U;
}

static void App_StopMotor(void)
{
    App_SetMotorDuty(0U);
    HAL_GPIO_WritePin(MOTOR_IN1_GPIO_PORT, MOTOR_IN1_GPIO_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(MOTOR_IN2_GPIO_PORT, MOTOR_IN2_GPIO_PIN, GPIO_PIN_RESET);
}

static void App_NextWave(void)
{
    s_wave_source = (WaveSource)(((uint8_t)s_wave_source + 1U) % (uint8_t)WAVE_COUNT);
    s_wave_index = 0U;
    App_DrawRuntimeUi();
}

static void App_PreviousWave(void)
{
    if (s_wave_source == WAVE_SINE)
    {
        s_wave_source = WAVE_COS_TRI;
    }
    else
    {
        s_wave_source = (WaveSource)((uint8_t)s_wave_source - 1U);
    }

    s_wave_index = 0U;
    App_DrawRuntimeUi();
}

static uint8_t App_KeyPressed(GPIO_TypeDef *port, uint16_t pin, uint8_t *last, uint8_t *stable_count)
{
    const uint8_t current = (HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_RESET) ? 0U : 1U;

    if (current == *last)
    {
        if (*stable_count < KEY_DEBOUNCE_COUNT)
        {
            (*stable_count)++;
        }
        return 0U;
    }

    *last = current;
    *stable_count = 0U;

    if (current == 0U)
    {
        return 1U;
    }

    return 0U;
}

static const char *App_WaveName(WaveSource source)
{
    switch (source)
    {
        case WAVE_COMPLEX:
            return "MIX";

        case WAVE_COS_TRI:
            return "COS+TRI";

        case WAVE_SINE:
        default:
            return "SINE";
    }
}
