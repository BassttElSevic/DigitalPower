# DigitalPower · STM32F412RGT6

2026-12-22 版数字电源，寄存器驱动，FreeRTOS 10.3.1，GCC ARM_CM4F 移植。原来的 ws-pride、mp2984-6v-cv 等验证工程保持独立。

## 当前烧入的面板版

[panel-flash.bin](build/panel-flash.bin) 从 0x08000000 启动。烧录后将 SW1 拨到 OFF，下一次上电或复位从 Flash 启动。上电三灯同为红色，三个按键按元件面从左至右分配。按键、编码器和串口都没有启动电源的路径。Flash 保留 CAN、LCD、三路 INA236、MP2984、I²C、LED、按键、串口和电源服务接口。当前只开启串口、按键、旋钮和灯效。CAN1、屏幕 SPI2 和电源 I²C 都不初始化。SW1 只选择 MCU 启动方式，无法断开主输入。维修时保持只有 USB 供电。

| 操作 | 演示功能 | 引脚 |
|---|---|---|
| 左键 SW3 | 粉紫蓝渐变 | PA7 |
| 中键 SW5 | 呼吸 | PC4 |
| 右键 SW6 | 彩虹 | PC5 |
| SW4 旋转 | 每格改变 12° 色相，30 格一圈，逆时针反向选色 | PA6 A、PA4 B |
| SW4 按压 | 开关三颗 RGB 灯，保留颜色和模式 | PA5 |

演示映射集中在 [App/board_tests.c](App/board_tests.c)。手动模式三灯同色，停转保持。顺时针从红色依次经过黄、绿、青、蓝和品红，每 5 格到下一个主色。按任意灯效键启动动画，再转旋钮会从上次手选颜色继续。关灯时旋转可预选颜色。LED1、LED2 是硬件指示灯，不在三颗可编程灯内。

板上演示逻辑统一写在 [App/board_tests.c](App/board_tests.c)。[Core/main.c](Core/main.c) 中的 panel_task 取出事件后调用 Panel_Apply，随后用 Panel_Show 刷新灯。LCD 测试任务单独调用 BoardTest_LCD。电脑端的断言和模拟设备留在 Tests 目录，电源控制和保护仍在 Services 目录。

## 按功能修改

启动选择集中在 [App_Init](App/app.c)。BSP_Init 负责时钟、GPIO 端口时钟和微秒时基。面板 Flash 构建中 start_can、start_lcd 和 start_power 均为 false。独立的 panel-lcd 和 cv6 临时测试构建分别设置 WITH_LCD 和 CV6，只有 App_Init 使用这两个标志。电源测试独占串口，面板日志随之关闭。

| 修改内容 | 文件 |
|---|---|
| 按键和旋钮对灯的作用 | [App/board_tests.c](App/board_tests.c) 中的 Panel_Apply 和 Panel_Color |
| 去抖、方向和每格边沿数 | [Drivers/Input/input.c](Drivers/Input/input.c) |
| 扫描周期与事件队列 | [Services/input_events.c](Services/input_events.c) |
| 面板任务调度与灯光输出 | [Core/main.c](Core/main.c)、[Panel_Show](App/board_tests.c) |
| 渐变曲线、调色 | [Drivers/LED/led_effect.c](Drivers/LED/led_effect.c) |
| 面板串口格式 | [App/console.c](App/console.c) |
| 屏幕到货后的页面 | [Core/main.c](Core/main.c) 的 lcd_task，测试色条在 [BoardTest_LCD](App/board_tests.c)，Flash 不创建此任务 |
| 屏幕指令或 SPI 引脚 | [LCD 驱动](Drivers/LCD)，与页面分离 |
| CAN 位时序、收发和编解码 | [CAN 驱动](Drivers/CAN)，未绑定面板或电源协议 |
| 电源保护和运行流程 | [Services/power.c](Services/power.c)，PC10 中断脚单独放在 MP2984 驱动中 |

[Flash 接口清单](Config/flash_api.txt) 决定哪些函数即使未调用也要保留。新增需常驻的接口时，将函数名加入清单即可。链接器通过 --require-defined 保留并校验这些入口，panel.py 按同一清单核对 ELF。构建还会生成不强制保留的 panel-reachable.elf，用于检查正常启动路径是否意外调用电源代码。

## 驱动接口

在 [Core/main.c](Core/main.c) 的 panel_task 内使用 [led.h](Drivers/LED/led.h) 和 [led_effect.h](Drivers/LED/led_effect.h)。LED_Init 在启动时调用一次。手动配色先停止自动灯效，修改缓存后统一发送，避免同一帧被多次刷新。要持续显示静态色，须让应用保持手动模式，不再调用 LED_EffectStart。

```c
LED_EffectStop();
LED_SetBrightness(30);
LED_SetColor(0, COLOR_PINK);
LED_SetRGB(1, 32, 112, 255);
LED_SetColor(2, COLOR_RGB(180, 24, 90));
bool sent = LED_Show();
```

下标 0、1、2 分别为 LED3、LED4、LED5。`LED_SetAll(COLOR_TEAL)` 后同样需要 `LED_Show()`。`LED_Off()` 直接发灭灯帧。颜色为 RGB888，接口见 [colors.h](Drivers/LED/colors.h)，支持任意 0xRRGGBB 和 16 种宏。LED 驱动转换为 GRB，屏幕驱动转换为 RGB565。

[Input_Scan](Drivers/Input/input.h) 每次返回 pressed/released/held 位掩码和有符号位移，同一次扫描可能同时包含旋转和按键事件。由唯一的 scan_task 调用，应用只消费队列。

```c
if (e.pressed & INPUT_KEY1) { /* SW3 按下 */ }
if (e.released & INPUT_ENCODER) { /* 旋钮松开 */ }
if ((e.held & INPUT_ENCODER) && e.delta) { /* 按住旋转 */ }
```

四路按压低有效，各连续 10 次一致才改变状态。[EC11L1525G01](https://atta.szlcsc.com/upload/public/pdf/source/20220411/178C78D91D042177C355D008FA29ADBD.pdf#page=9) 每圈 15 脉冲、30 格，每两个有效边沿产生 ±1，反向抖动抵消，漏相舍弃不完整一步。板上外接 10 kΩ 上拉，闭合约 0.33 mA，触点长期可靠性和快速旋转漏步需实测。

## 调度、资源与其它模块

[启动代码](Core/startup.c) 设置 VTOR、FPU、数据段和中断向量，再进入 [main()](Core/main.c)。main() 调用 BSP_Init、App_Init，最后启动 FreeRTOS 调度器。[FreeRTOSConfig.h](Config/FreeRTOSConfig.h) 使用静态任务栈、静态队列和 1 kHz SysTick。HSI 经 PLL 得 48 MHz，APB1 为 24 MHz，APB2 为 48 MHz。[TIM5](https://www.st.com/resource/en/datasheet/stm32f412rg.pdf#page=34) 作为 1 MHz 自由运行计数器，TIM2_CH4 专供 PA3 灯珠，DMA1 Stream1 Channel3。

| 任务 | 优先级 | 调用方式 |
|---|---:|---|
| scan_task | 4 | 每 1 ms 读取 GPIO，变化入 32 项队列，不等待队列空位 |
| power_task | 3 | 仅 cv6，独占两条 I²C 和 CV6 串口协议 |
| panel_task | 2 | 每 10 ms 消费事件、刷新灯效，面板版独占串口输出 |
| lcd_task | 1 | 仅 panel-lcd，初始化并显示色条后挂起 |

- [串口](BSP/uart.h) 使用 USART1 PA9/PA10，115200 8N1。发送有超时，接收中断写入环形缓冲。面板每秒发送 `PANEL 模式 亮度 队列累计丢失 DMA累计错误 扫描累计次数`，模式 0、1、2、3 对应渐变、呼吸、彩虹、手动选色。事件为 `INPUT 按下 松开 保持 位移`，掩码 1、2、4、8 对应三个按键和旋钮按压。
- [LCD](Drivers/LCD/lcd.h) 按本地 TB147-01-08-B 蓝板 ST7789P3、172×320 编写。SPI2 PB13/PB15，PC6/PC7/PC8 分别接 RES/DC/CS。U15 第 8 脚固定接 3V3，无软件背光调节。仅在确认模块匹配后选用，SPI 写成功不能确认屏幕有画面。
- [CAN](Drivers/CAN/can.h) 预留 PA11/PA12，默认未启用。支持经典 CAN 只听、静默回环和正常模式，轮询收发，无自动重发。收发器和实际波特率容差未测试。
- [INA236](Drivers/INA236/ina236.h) 使用 I²C3 PA8/PC9，U3 输入 0x40、U18 输出 0x41、U19 低侧开关采样 0x43，地址依据 [TI INA236 手册第 16 页](https://www.ti.com/lit/ds/symlink/ina236.pdf#page=16)。先调用 INA236_Init 验证量程，再读取 mV 和有符号 µA。U19 的 IN− 接地，不能用作输出电压；默认不读取它。
- [MP2984](Drivers/MP2984/mp2984.h) 使用 I²C1 PB8/PB9，0x66，PC10 为 INT。仅 [cv6 服务](Services/power.c) 使用，沿用 12 V 输入、6 V 空载测试限制和 CV6ON! 握手。软件保护依赖 MCU 和 I²C 正常工作。Power_GetData 返回最近一次有效上报的整数快照。该版本尚未带电验证，不支持任意电压或恒流。

## 构建与离线检查

在本目录运行 PowerShell。依赖本机 STM32Cube_FW_F4_V1.28.3 的 CMSIS、FreeRTOS 源码和 ARM GCC，主机测试使用 gcc。Python 复用相邻 uart-hello 的环境及串口库、mp2984-6v-cv 的 ROM 下载函数。

```powershell
.\build.ps1
.\test.ps1
```

两个脚本均不连接硬件。build.ps1 可用 -CubeF4 指定包路径，-Target 单独构建。panel 与 panel-lcd 位于 SRAM 0x20008000，panel-flash 仅占 Flash 第 0 扇区，cv6 是独立 SRAM 镜像。[panel.py](panel.py) 拒绝 cv6 镜像，check 只检查文件，monitor 只监听，ram 和 lcd 分别加载两个临时面板版本，flash 会核对首扇区指纹，拒绝覆盖未知固件，跳过相同固件。写入后回读整个首扇区校验。下载动作需要 SW1 在 ON，普通启动在 OFF。

版本由本地 Git 管理，烧录不生成备份文件。5976d46 对应已上板的面板固件，含未启动的电源控制库。
