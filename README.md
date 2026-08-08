# motor_lcd_f103

基于 STM32F103ZET6 的直流减速电机输入输出测试项目。项目通过 DRV8833 驱动 N20 编码减速电机，在 TFTLCD 上实时显示指令电压、转速和电压波形，并通过 USART1 输出 CSV 数据，便于后续做电机参数辨识和输入输出关系分析。

## 实验目的

本实验主要用于采集电机在不同指令电压下的输出转速，用于电机系统参数辨识。实验关注以下问题：

- 探究电机系统的输入输出关系，即输入电压与输出转速之间的动态关系。
- 比较不同波形电压输入下，电机转速响应的差异。
- 在不同负载条件下采集指令电压、转速和时间数据，用于分析负载变化对电机响应的影响。
- 为后续建立电机数学模型、拟合系统参数、验证控制算法提供实验数据。

当前程序输出的电压为指令电压，也就是根据 PWM 占空比和设定电机供电电压计算得到的等效电压，并不是 ADC 实测电压。

## 硬件组成

- 主控开发板：正点原子/ALIENTEK 精英 STM32F103 开发板 V2，MCU 为 STM32F103ZET6。
- 显示屏：ALIENTEK 3.5 寸 TFTLCD，使用 FSMC 并口。
- 电机：N20/GM12-N20 直流减速电机，带磁性 AB 相霍尔编码器，实验中使用 6V100rpm 型号。
- 电机驱动：DRV8833 双路 H 桥驱动模块。
- 电源模块：面包板电源模块，输出 3.3V/5V 可切换，输出电流小于 700mA。当前建议仅用于 5V 空载测试；正式实验建议使用 6V 1A 或 6V 2A 独立电机电源。
- 调试器：ST-Link，用于烧录和调试。
- 数据采集连接：开发板 USB 转串口，USART1 输出 CSV 数据到电脑。

## 硬件接法

### DRV8833 与 STM32、电源、电机

本项目只使用 DRV8833 的 A 路驱动一个直流电机，B 路暂不使用。

| DRV8833 引脚 | 连接位置 | 说明 |
| --- | --- | --- |
| VM | 电机电源正极 | 当前可接电源模块 5V 输出；正式实验建议接 6V 电源 |
| GND | 电源 GND、STM32 GND | 必须共地 |
| STBY | STM32 3.3V | 拉高使能驱动板 |
| AIN1 | STM32 PF0 | 电机方向/PWM 控制输入 |
| AIN2 | STM32 PF1 | 电机方向/PWM 控制输入 |
| AO1 | 电机红线 | 电机电源正端，方向可通过对调 AO1/AO2 改变 |
| AO2 | 电机白线 | 电机电源负端 |
| BIN1/BIN2/BO1/BO2/NC | 悬空 | 当前不使用 B 路 |

注意：电机红线和白线不要直接接电源，必须通过 DRV8833 的 AO1/AO2 输出。

### 电机编码器与 STM32

| 电机线色 | 连接位置 | 说明 |
| --- | --- | --- |
| 黑线 | STM32 3.3V | 编码器电源正极 |
| 蓝线 | STM32 GND | 编码器电源负极 |
| 黄线 | STM32 PD12 / TIM4_CH1 | 编码器 A 相 |
| 绿线 | STM32 PD13 / TIM4_CH2 | 编码器 B 相 |
| 红线 | DRV8833 AO1 | 电机绕组 |
| 白线 | DRV8833 AO2 | 电机绕组 |

编码器建议使用 3.3V 供电，这样输出信号可以直接接 STM32 的 PD12/PD13。

### TFTLCD 与按键

- TFTLCD 使用 FSMC 接口，主要配置为 Bank1 NOR/PSRAM 4，NE4，LCD Interface，16-bit data，A10 作为 LCD Register Select。
- LCD 背光控制脚为 PB0。
- KEY0 接 PE4，低电平有效。
- KEY1 接 PE3，低电平有效。

程序中 KEY0/KEY1 用于切换不同输入波形。

## CubeMX 主要配置

- 芯片：STM32F103ZETx。
- 时钟：HSE 8MHz，PLL x9，SYSCLK/HCLK 72MHz。
- 调试接口：Serial Wire，保留 PA13/PA14 给 ST-Link。
- FSMC：NOR Flash/PSRAM/SRAM/ROM/LCD 4，NE4，LCD Interface，A10，16-bit data。
- TIM4：Encoder Mode，使用 PD12/TIM4_CH1 和 PD13/TIM4_CH2 读取编码器 AB 相。
- TIM6：基础定时器中断，用于软件 PWM。
- GPIO：PF0/PF1 输出到 DRV8833 AIN1/AIN2；PE3/PE4 输入按键；PB0 输出控制 LCD 背光。

## 软件功能

- TFTLCD 第一行显示项目标题。
- 实时显示指令电压和电机转速。
- 在屏幕下方绘制当前输入源的波形图。
- 通过 KEY0/KEY1 切换输入源。
- 通过 TIM4 编码器模式计算电机实时转速。
- 通过 TIM6 中断在 PF0/PF1 上生成软件 PWM，驱动 DRV8833。
- 通过 USART1 输出数据，便于电脑采集。

当前支持的输入源：

- `SINE`：正弦波占空比。
- `MIX`：复杂不规则波形。
- `COS+TRI`：前半段余弦波、后半段三角波。

## 数据采集

STM32 通过 USART1 输出 CSV 数据：

```csv
time_ms,source,duty_percent,voltage_v,rpm
```

字段含义：

| 字段 | 含义 |
| --- | --- |
| time_ms | STM32 上电后的毫秒时间戳 |
| source | 当前输入波形 |
| duty_percent | PWM 占空比，单位 % |
| voltage_v | 指令电压，单位 V |
| rpm | 电机输出转速，单位 rpm |

电脑端采集命令示例：

```bash
cd /Users/big_monster/Desktop/learn/motor_lcd_f103
./capture_csv.sh /dev/cu.usbserial-130 motor_test_001.csv
```

如果串口名称变化，可以先查看：

```bash
ls /dev/cu.*
```

采集过程中不要按开发板 RESET，否则 USB 转串口可能产生乱码或导致开发板进入异常状态。

## 数据文件

`data/` 文件夹中保存实验数据整理结果，例如：

- `motor_test_001_longest_segments.txt`：三个波形中最长连续数据段的文本记录。
- `motor_test_001_longest_segments.xlsx`：同一数据的 Excel 表格版本，包含 Summary、All_Selected_Data、SINE、MIX、COS_TRI 等工作表。

## 编译与烧录

使用 CLion/CMake 工程，构建命令：

```bash
cd /Users/big_monster/Desktop/learn/motor_lcd_f103
cmake --build --preset Debug
```

使用 ST-Link 烧录：

```bash
/Applications/STMicroelectronics/STM32Cube/STM32CubeCLT_1.22.0/STM32CubeProgrammer/bin/STM32_Programmer_CLI \
  -c port=SWD freq=4000 \
  -w build/Debug/motor_lcd_f103.hex -v -rst
```

## 实验效果

程序烧录后，TFTLCD 会显示电机电压转速实时显示界面，包括：

- 当前指令电压。
- 当前输出转速。
- 当前输入源名称。
- 当前输入源波形图。

电机接入后，系统会根据不同输入波形改变 PWM 占空比，DRV8833 输出等效电压驱动电机，编码器反馈转速。电脑端可以同步保存时间、电压、占空比和转速数据，用于后续绘图、拟合和参数辨识。

## 项目例图

### 系统连接示意

<img src="pic/sys_sympol.png" alt="系统连接示意图" width="520">

### TFTLCD 显示效果

<img src="pic/lcd.png" alt="TFTLCD 显示效果" width="520">

## 注意事项

- 电机电源和 STM32 必须共地。
- 不要用 STM32 的 3.3V 给电机供电。
- 当前面包板电源模块电流小于 700mA，只适合空载或轻载测试。
- 正式实验建议使用 6V 1A 或 6V 2A 独立电源给 DRV8833 的 VM 供电。
- 首次上电建议先空载测试，不要堵转电机。
- 如果电机方向相反，可以交换 AO1/AO2 上的电机红白线。
- 如果使用 5V 电源测试 6V 电机，实际转速和力矩会低于 6V 供电条件。
