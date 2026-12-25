# 板级参考 · STM32F412RGT6

适用于 2026-12-22 版数字电源板。[固件目标与构建](../README.md#固件目标) · [下载工具的依赖](#下载工具的依赖) · [面板串口](#面板串口) · [电源遥测](#电源遥测)

## 引脚与外设

[时钟初始化](../BSP/bsp.c)从 HSI 启动 PLL。SYSCLK 和 APB2 为 48 MHz，APB1 为 24 MHz，TIM2 和 TIM5 的输入时钟为 48 MHz。TIM5 以 1 MHz 自由运行，供驱动超时和帧耗时测量使用。

| 器件 | MCU 引脚 | 外设与板级连接 |
|---|---|---|
| [面板按键](../Drivers/Input/input.c) | PA7 / PC4 / PC5 | SW3 / SW5 / SW6，低有效，连续 10 次采样确认 |
| [EC11L1525G01](../Drivers/Input/input.h) | PA6 / PA4 / PA5 | SW4 的 A / B / 按压，每圈 15 脉冲、30 格 |
| [WS2812B](../Drivers/LED/ws2812b.c) | PA3 | TIM2_CH4，TIM2 更新请求经 DMA1 Stream1 Channel3 写 CCR4，依次驱动 LED3、LED4、LED5 |
| [ST7789P3](../Drivers/LCD/lcd_spi.c) | PB13 / PB15，PC6 / PC7 / PC8 | SPI2 SCK / MOSI，RES / DC / CS。模式 0，12 MHz，DMA1 Stream4 Channel0。背光接 3V3 |
| [CH340N](../BSP/uart.c) | PA9 / PA10 | USART1 TX / RX，固件日志 115200 8N1 |
| [MP2984](../Drivers/MP2984/mp2984.c) | PB8 / PB9，PC10 | I²C1 SCL / SDA，地址 `0x66`。PC10 为中断信号输入，当前任务轮询状态寄存器 |
| [INA236](../Drivers/INA236/ina236.h) | PA8 / PC9 | I²C3 SCL / SDA。U3 输入 `0x40`，U18 输出 `0x41`，U19 开关支路 `0x43` |
| [CAN1](../Drivers/CAN/can.h) | PA11 / PA12 | RX / TX，四个目标均未启用。离线测试只覆盖位时序计算和帧编解码 |

[两条 I²C 总线](../BSP/i2c.c)均配置为 100 kHz。表中地址均为 7 位。`cv6` 只读取 U3 和 U18，U19 的 IN− 接地，不能用作输出母线电压读数。

## 下载工具的依赖

[panel.py](../panel.py) 在解析命令前导入两个相邻工程的模块，连 `check` 也需要。以下是现有工作区的目录关系。**公开仓库只包含 DigitalPower 目录**，安装 pyserial 无法补齐 `run.py` 和 `board.py`。

```text
工作区/
├── DigitalPower/
│   ├── build.ps1
│   ├── test.ps1
│   └── panel.py
├── mp2984-6v-cv/run.py     SRAM 分块写入、回读和会话互锁
└── uart-hello/
    ├── board.py            CH340 选口、复位、ROM 命令与设备识别
    └── .venv/Scripts/python.exe
```

[完整测试](../test.ps1)使用上图固定路径的 Python 环境，验证环境为 Python 3.13 和 pyserial 3.5。先编译全部目标，再运行测试。两个步骤都不连接设备。

```powershell
.\build.ps1
.\test.ps1
```

前七组主机测试覆盖输入、LED、面板、CAN、LCD、INA236 和电源控制。最后的 `panel.py check` 重新从 ELF 导出三个面板 BIN，核对二进制内容、向量表、必需符号及电源隔离。仅构建 `panel-lcd` 会缺少其他两个镜像和 `panel-reachable.elf`。

### 通过 SRAM 验证屏幕

面板测试只接 USB，断开主直流输入。SW1 控制启动方式，不能切断主电源。把 SW1 拨到 ON，关闭占用串口的终端，按实际端口替换示例中的 `COM9`。

```powershell
$python = '..\uart-hello\.venv\Scripts\python.exe'
& $python .\panel.py lcd --port COM9
```

脚本通过 CH340N 复位进 ROM，检查设备 ID `0x0441`，以 256 B 为上限逐块写入并回读，随后跳转到 `0x20008000`。屏幕先显示 `7789`、`DIGITALPOWER` 和红绿蓝色条，约 450 ms 后进入 Blue Iris。SW1 拨回 OFF 并复位可从原 Flash 启动。

| `panel.py` 子命令 | 操作 |
|---|---|
| `ram` / `lcd` | 分别加载 `panel` / `panel-lcd` 到 SRAM，不擦写 Flash |
| `monitor` / `reset` | 前者监听面板心跳，后者先复位再监听。运行中的 SRAM 演示会随复位结束 |
| `flash` | 仅写 `panel-flash`。内容相同则跳过，未知首扇区（含空白）拒绝覆盖。写后回读整个 16 KiB 扇区 |

`panel.py` 不接受 `cv6` 镜像。检测到外部 CV6 活动会话标记时，脚本拒绝访问串口。

## 面板串口

[控制台](../App/console.c)按行输出十进制字段。`PANEL` 约每秒一行，`INPUT` 只在按键变化或旋钮走完一格时发送。屏幕目标额外报告后三行。

| 报文 | 读法 |
|---|---|
| `PANEL mode level lost errors scans` | 模式 0 渐变、1 呼吸、2 彩虹、3 手动。`level` 表示开关状态（100 或 0）。后三项分别为累计队列丢失、LED 发送失败、输入扫描次数 |
| `INPUT pressed released held delta` | 前三项为按下、松开、保持掩码。SW3 / SW5 / SW6 / SW4 分别占 1 / 2 / 4 / 8。顺时针 `+1`，逆时针 `-1` |
| `ART target frames` | 本次绘制使用的目标格号 0–29，以及累计成功帧数。过渡中目标格号可能领先于显示相位 |
| `LCD_US first last` | 首幅曲线与最近一次局部更新的耗时，单位 µs，含计算与传输 |
| `LCD_PX pixels` | 最近一帧送出的 RGB565 像素数。除以 55,040 得屏幕覆盖率，不含窗口指令 |

`lcd` 会检查五次面板心跳，相邻扫描计数应增加 980–1,020，丢失和错误累计值应为零。它还要求收到 `LCD SPI OK`、`ART READY` 以及至少两次递增的帧计数。屏幕没有 MISO，串口无法验证玻璃面板上的方向和颜色。若出现 `LCD SPI ERROR`，[屏幕任务](../App/display.c)会挂起，其他面板任务仍能运行。

## 输入与显示任务

[App_Init](../App/app.c)静态创建任务。[FreeRTOS](../Config/FreeRTOSConfig.h) 使用 1 kHz 系统节拍，数值越大优先级越高。

| 任务 | 优先级 | 栈 / 32 位字 | 触发方式与数据流 |
|---|---:|---:|---|
| [scan_task](../Services/input_events.c) | 4 | 256 | 每 1 ms 采样。事件写入深度 32 的队列，队满时计数并丢弃新事件 |
| [power_task](../App/app.c) | 3 | 768 | 仅 `cv6` 创建。独占串口和两条 I²C，单次会话结束后挂起 |
| [panel_task](../Core/main.c) | 2 | 512 | 每 10 ms 消费至多 32 个事件，更新灯效，按需发布最新目标格号 |
| [lcd_task](../App/display.c) | 1 | 512 | 仅 `panel-lcd` 创建。每帧开始读取一次目标位置，传输时等待 DMA 通知 |

[Panel_Apply](../App/board_tests.c)维护面板状态。上电三灯同为红色。SW3、SW5、SW6 分别选择粉紫蓝渐变、粉色呼吸和彩虹。旋转 SW4 切回手动，每格改变 12°，按压只切换灯珠开关。关闭灯珠后仍可预选颜色和改变屏幕曲线。

[panel_task](../Core/main.c) 是输入队列的唯一消费者。若一帧内连续转过几格，`lcd_task` 直接追踪新位置，无需依次绘制途经的每一格。按下 SW4 的同时顺时针走一格可以产生 `INPUT 8 0 8 1`，应用需分别处理掩码和位移。

### 修改驱动

- [输入解码](../Drivers/Input/input.c)在 AB 到达 `00` 或 `11` 时结算。两个同向有效边沿算一格，反向边沿抵消，双位同时跳变会清空未完成的位移。
- [LED](../Drivers/LED/led.h) 接收 RGB888，`LED_SetRGB` 和 `LED_SetColor` 只改缓存，`LED_Show` 统一发送 GRB 数据。修改自动灯效看 [led_effect.c](../Drivers/LED/led_effect.c)，手动输出前先调用 `LED_EffectStop`。
- [LCD](../Drivers/LCD/lcd.h) 使用横屏 320 × 172，`MADCTL=0x70`，逻辑 Y 偏移 34。矩形必须完整落在屏内。普通 API 接收 RGB888，`LCD_Render` 回调从 `dst[0]` 开始填充 RGB565，坐标为绝对坐标。回调不可保留缓冲指针或嵌套绘图。
- [数字字模](../Drivers/LCD/lcd_digit.c)每字符 40 × 64，支持数字、小数点、减号及用于擦除的空格。一个字符开一个窗口，分八次传输，每次八行。
- [SPI2](../Drivers/LCD/lcd_spi.c) 轮询发送短命令。像素 DMA 完成中断通知初始化总线的任务，由任务检查传输余量、TXE 和 BSY 后释放片选。`panel-flash` 中保留的 LCD 接口使用轮询。

## 电源遥测

[Telemetry_Session](../Services/telemetry.c) 在 `cv6` 中取代面板日志。启动后打印 `PRE` 和预检结果。`REJECT` 表示预检失败。`READY` 后的握手窗口为 10 s，协议要求 `CV6ON!` 后紧跟一个 LF。握手通过后仍需[再次预检](../Services/power.c)。进入运行阶段后，收到任意字节、UART 接收错误或遥测发送失败均请求停止。**串口静默不会触发停机。**

| 报文 | 字段与单位 |
|---|---|
| `PRE vin vout r0 … r6` | 输入、输出电压（mV）与 MP2984 寄存器 0–6 的读数 |
| `CV6 ms vin vout si so status` | 运行时间（ms）、电压（mV）、输入与输出分流电压原始有符号码、MP2984 状态字 |
| `OFF ctrl vout status` | 关断后回读的控制字、输出电压（mV）及状态字。仍需检查是否出现 `FAULT UNCONFIRMED` |

[电流换算](../Drivers/INA236/ina236.c)采用 2.5 µV/码。U3 的 2 mΩ 分流器对应 1,250 µA/码，U18 的 10 mΩ 分流器对应 250 µA/码。例如 `si=80`、`so=80` 分别对应 100 mA 和 20 mA。固件内 [Power_GetData](../Services/power.h) 返回已换算的 µA 和 mW 快照，`Telemetry_Off` 使快照失效。
