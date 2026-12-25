# DigitalPower

适用于 2026-12-22 版数字电源板的 STM32F412RGT6 固件。主控以 48 MHz 运行 FreeRTOS 10.3.1，通过寄存器驱动外设。MP2984 负责稳压，两颗 INA236 分别监测输入和输出。面板使用 320 × 172 的 ST7789P3、EC11 编码器和三颗 WS2812B。

**三个面板目标均无开启电源输出的入口。** 旋钮调节灯色和画面。独立目标 `cv6` 仅用于 12 V 输入、6 V 空载恒压实验，其 FreeRTOS 实现已通过离线测试，尚未带电验证。

[构建固件](#构建固件) · [离线测试](#离线测试) · [电源控制](#电源控制) · [屏幕局部刷新](#屏幕局部刷新) · [引脚、下载与串口](docs/board.md)

## 固件目标

| `-Target` | 装载位置 | BIN（B） | `.bss`（B） | 启动后运行的功能 |
|---|---|---:|---:|---|
| `panel` | SRAM `0x20008000` | 7,632 | 4,796 | 按键、编码器、RGB 灯和串口日志 |
| `panel-lcd` | SRAM `0x20008000` | 19,684 | 8,096 | 面板、屏幕自检和 Blue Iris 曲线动画 |
| `panel-flash` | Flash `0x08000000` | 15,200 | 5,476 | 常驻面板，保留外设 API，屏幕和电源任务关闭 |
| `cv6` | SRAM `0x20008000` | 12,164 | 7,980 | 面板输入和灯效继续运行，电源任务独占串口 |

以上为 Arm GCC 13.3.1 的构建结果。`.bss` 包含静态任务栈，不含镜像本身。[Flash 链接脚本](Core/flash.ld)只分配第 0 扇区的 16 KiB。`panel-flash` 还剩 1,184 B，`panel-lcd` 超出 3,300 B，因此屏幕演示从 [SRAM](Core/sram.ld) 运行。

## 构建固件

在仓库根目录用 PowerShell 构建。将 Arm GNU 工具链的 `bin` 目录加入 `PATH`，确保能找到 `arm-none-eabi-gcc`、`arm-none-eabi-objcopy`、`arm-none-eabi-size` 和 `arm-none-eabi-nm`。固件使用 [STM32CubeF4 v1.28.3](https://github.com/STMicroelectronics/STM32CubeF4/tree/v1.28.3#how-to-use) 中的 CMSIS 和 FreeRTOS（`GCC/ARM_CM4F`）。从 Git 获取 CubeF4 时需递归初始化子模块。

```powershell
$cube = "$HOME\STM32Cube\Repository\STM32Cube_FW_F4_V1.28.3"
.\build.ps1 -CubeF4 $cube -Target panel-lcd
```

在 `build/` 下生成同名的 `.elf`、`.map` 和 `.bin`，构建过程不访问串口。若 CubeF4 安装在其他位置，将 `$cube` 改为同时包含 `Drivers/CMSIS` 和 `Middlewares/Third_Party/FreeRTOS/Source` 的目录。省略 `-Target` 可构建全部四个目标。

[build.ps1](build.ps1) 对 `panel-flash` 链接两次。第一次用 `panel-reachable.elf` 检查正常启动路径有没有引入电源符号，第二次按 [flash_api.txt](Config/flash_api.txt) 强制保留驱动入口。因此在最终 ELF 中能查到 `MP2984_EnableCV6`，但 [App_Init](App/app.c) 不会创建 `power_task`。

## 离线测试

以下两项只需要本机 GCC 和 PowerShell。无需开发板、CubeF4 或 Python。

**面板与渲染。** [test_panel.c](Tests/test_panel.c) 在内存中模拟屏幕，把每次局部更新后的 55,040 个 RGB565 像素与同一状态的全幅重绘逐一比较。`--preview` 另存 30 个旋钮位置的静帧到 `build/iris-00.ppm` 至 `iris-29.ppm`。

```powershell
New-Item -ItemType Directory -Force build | Out-Null
gcc -std=c11 -O2 -IApp -IDrivers/Input -IDrivers/LED -IDrivers/LCD `
    Tests/test_panel.c App/board_tests.c App/iris.c `
    Drivers/LED/led.c Drivers/LED/led_effect.c -o build/test_panel.exe
.\build\test_panel.exe --preview
```

**电源故障注入。** [test_power.c](Tests/test_power.c) 模拟 I²C、时钟和遥测，覆盖预偏置、使能应答丢失、稳压失败、寄存器漂移、计时器回绕及关断失败等 32 个场景。单项输出是模拟的返回值，全部断言通过时末行显示 `Passed 32 offline control cases`。

```powershell
New-Item -ItemType Directory -Force build | Out-Null
gcc -std=c11 -O2 -IBSP -IServices -IDrivers/INA236 -IDrivers/MP2984 `
    Tests/test_power.c Services/power.c Drivers/INA236/ina236.c `
    Drivers/MP2984/mp2984.c -o build/test_power.exe
.\build\test_power.exe
```

[完整测试与串口下载](docs/board.md#下载工具的依赖)另需仓库外的 `run.py` 和 `board.py`。这两个模块在 `panel.py` 启动时导入，缺少它们时连 `check` 也无法执行。

## 电源控制

[MP2984 驱动](Drivers/MP2984/mp2984.c)按反馈电阻比 R22/R23 = 110/10 计算，6 V 输出对应的参考电压为 `6000 mV / (1 + 110 / 10) = 500 mV`。STM32 写入参考值并监督运行状态，调压环路在 MP2984 内部。

| [控制阶段](Services/power.c) | 判据与动作 |
|---|---|
| 预检 | 输入 11–13 V，输出预偏置 0–300 mV。核对采样器身份和量程、控制字、参考值及故障位 |
| 配置 | 收到有效握手后重新预检。写限流码和参考值，回读并等待 GO 清零，再次检查后才允许置位 ENPWR |
| 运行 | 轮询故障位和输入电压，输出超过 6.4 V 或采样失败即退出。25 ms 后还要求输出 ≥ 5.6 V、输入电流在 −100 至 180 mA 之间、输出电流在 ±100 mA 内 |
| 关断 | 每轮最多尝试三次写关断并回读控制字 `0x44`。确认后等待 251 ms 测残压。无法确认关断、残压读数无效或高于 300 mV 均报 `UNCONFIRMED` |

表中电流范围用于软件判断空载，与 MP2984 的硬件限流值分开。运行期首条遥测最早在 30 ms 后发出，之后间隔至少 100 ms。[串口会话](Services/telemetry.c)没有运行期心跳超时，拔掉串口不能保证停机。I²C 失效时软件也可能无法关闭输出。详见[会话状态与测量单位](docs/board.md#电源遥测)。

## 屏幕局部刷新

![Blue Iris 从第 19 格向第 20 格过渡。左为原画面，中为写入范围，右为过渡第一帧](docs/iris-update.png)

用[模拟屏幕](Tests/test_panel.c)记录旋钮从第 19 格转向第 20 格的第一帧。左图是原画面，右图已走完 75% 的相位差。中图标出 96 个写入窗口，浅紫色为 31,531 个变色像素，深紫色为随窗口重发的 2,413 个像素，黑色区域保留屏幕原值。这一帧共发送 33,944 个像素，占整屏的 61.67%。

一帧 RGB565 需要 110,080 B。在 12 MHz SPI 上，仅传输整屏像素就需 73.4 ms。[Iris_Draw](App/iris.c) 保存上一帧的相位和时间，按行重算新旧曲面的控制点。每个 4 × 2 像素块由四角插值确定，只有四角颜色与上一帧逐一相同才可跳过。旧曲线移走后露出的背景也会更新。旋钮停下后，流动效果只影响中央 76 行。

[驱动](Drivers/LCD/lcd.c)与渲染器的三块主要静态数据合计 **1,144 B**，其中行缓冲 640 B、两行控制点和变化标记 488 B、画面状态 16 B。代价是每帧要重算上一帧的部分颜色，并多次设置写入窗口。

| 测试条件 | 样本 | 平均发送像素 / 帧 | 占整屏 |
|---|---:|---:|---:|
| 主机模拟旋转、反转与跨零 | 133 帧 | 35,596.6 | 64.7% |
| 主机模拟旋钮停留、曲线流动 | 64 帧 | 14,305.2 | 26.0% |
| 板上静置，位置 0 | 20 秒，21 次串口采样 | 13,778.7 | 25.0% |

板上 20 秒内累计帧数从 501 增至 812，平均 **15.55 帧/秒**。像素数取每次 `LCD_PX` 报告的最近一帧。旋转期间的板上帧率尚未测量。

## 许可证

原创代码和文档采用 [MIT + NO CLAUDE（MITNC-1.0）](LICENSE)。商秋提供的[数字字模](Drivers/LCD/digits_40x64.inc)和[字母字模](App/iris_letters.inc)保留[原 MIT 许可](Drivers/LCD/LICENSE-font.txt)。
