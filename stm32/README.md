# STM32F407ZGT6 串口舵机移植

本目录将 gitcfyang/hexapod_robot 的应用移植至 STM32F407ZGT6，18路关节输出采用 ZP35D ASCII 串口。上游基线提交为 `67df4cc88b7e9c1e2fa54823f1895c6393976e80`，任务分支为 `codex/f407-zp-serial`。

当前交付为可编译、经过主机软件测试的移植代码。板上运行、USB枚举、各外设、舵机跟随与停止效果均待现场验证。默认构建保持关节输出禁用，沿用现有机器人项目尚未开放普通硬件动作的状态。

## 功能与适配

- 步态相位、足端轨迹、逆运动学、机身姿态、CRSF/PS2输入映射、参数、标定和事件日志纳入 F407 构建。
- `tools/webconfig`、串口控制台及 TCP 桥保存在完整工程中。F407 增加 TinyUSB CDC 适配，保留网页串口命令协议。PA9/PA10 的 USART1 也提供诊断控制台，请一次选用一个输入连接。
- 舵机经 `hal_servo_set_angle → servo_backend → zp_serial → USART2 DMA` 输出。查询功能按当前讨论暂不接入。
- IMU、足端开关、电池采样、左右舵机电源门控、电机、蜂鸣器、LED和扩展接口通过 `platform.c` 映射到 F407。
- 原项目空闲14路PWM外设保留其PCA9685实现，使用该项功能时仍需接入对应PCA9685。18个关节的串口输出可独立于PCA9685工作。
- 原项目网页UF2烧录入口仍面向Pico。F407固件采用本目录Arm GNU构建及PyOCD/SWD下载，网页内F407烧录适配待完成。

## 串口执行方式

CPU及APB保持16MHz HSI，USART2为115200、8N1，PA2输出。DMA1 Stream6 Channel4发送完整缓存。每个目标编码为 `#nnnPppppTtttt!`，单条15字节。

步态计算沿用运行参数 `loop_ms`，串口下发初始设为40ms，每组最多270字节，纯线传输约23.44ms。传输期间更新的目标保存在下一组缓存，同一路采用最新目标。发送前检查整批目标和速度，传输中缓冲独立，失败后锁定并尝试逐ID停止。

T使用实际下发周期40ms，上游 `speed_control` 继续用于步态相位。两者有独立时基。此处对上游PWM路径中未生效的 `move_time` 作了串口适配。

串行命令在各舵机上的到达时刻不同，首末路可相差约22ms，实际同步及连续覆盖目标的响应待测。传输完成仅表示主控完成发送。

角度以0.1度计，270°定位模式的映射为 `P = center_p + round(direction × angle × 2000 / 2700)`。方向、中心、机械范围和速度逐路配置。配置文件 `board.h` 的ID来自历史映射参考，各路 `verified=false`，数值字段为待核对模板。初次目标的限速锚点采用已核对的 `center_p`，现场起点需与其一致。上游几何、舵盘偏移和方向也需按本机核对。

发送故障使用 `PDST` 请求当前位置停止，软件同时撤销左右电源使能。PDST保持位置的语义与PULK释力不同，实际断电依赖板上电源门控接线。现场必须验证该控制路径。`hal_servo_is_movement_done`在本移植中表示命令调度空闲。

## 建议引脚分配

下表是本次软件分配，现场需与当前F407板原理图、插座及板载驱动器核对。

| 功能 | F407引脚 | 原网页逻辑标号 |
|---|---|---|
| ZP35D动作输出 | PA2 / USART2_TX | 独立关节总线 |
| USB FS CDC | PA11 D−、PA12 D+ | USB控制台 |
| 诊断控制台 | PA9 TX、PA10 RX / USART1 | 控制台备用 |
| CRSF或串口输入 | PA0 TX、PA1 RX / UART4 | GP4、GP5 |
| 扩展串口 | PB10 TX、PB11 RX / USART3 | GP0、GP1 |
| IMU及可选PCA9685 | PB7 SDA、PB6 SCL / I2C1 | GP14、GP15 |
| PS2 DAT/CMD/SEL/CLK | PD0、PD1、PD2、PD3 | GP6–GP9 |
| 左右舵机电源使能 | PD4、PD5，高有效 | GP10、GP11 |
| 红灯、绿灯 | PD6、PD13 | GP12、GP25 |
| 蜂鸣器 | PD12 / TIM4_CH1 | GP13 |
| 两路电机PWM | PC6、PC7 / TIM3 | GP2、GP3 |
| 六路足端输入 | PE0–PE5 | GP16–GP21 |
| IMU BOOT | PD7 | GP22 |
| 扩展I2C或ADC | PC2、PC3 | GP26、GP27 |
| 电池ADC | PC4 / ADC14 | GP28 |
| 通用调试GPIO | PC0、PC1、PC5 | GP23、GP24、GP29 |

SCL/SDA上拉到3.3V。舵机用符合铭牌的独立动力电源并与主控共地。左右电源使能要接实际电源开关电路。

USB时钟假设板上HSE晶振为8MHz，`board.h`中 `BOARD_HSE_HZ` 可按实物修改。USB使用晶振经PLL得到48MHz，CPU保持HSI16MHz。PA9同时承担诊断TX，所以CDC配置关闭VBUS引脚检测，USB连接与供电方式需现场核对。TinyUSB开发描述符使用VID 0xCAFE/PID 0x4001，量产应配置合法分配的标识。

## 构建

安装 Python 3 与 Arm GNU Toolchain，执行以下命令。

```powershell
py -3 stm32/build.py
```

产物位于 `stm32/build/hexapod_f407_zp.elf`、`.hex`、`.bin`。脚本启用 `-Wall -Wextra -Werror`。默认编译关节输出禁用。若已完成板级接线、270°模式、逐路配置和起点核对，可使用显式构建选项。

```powershell
py -3 stm32/build.py --enable-motion
```

该产物位于独立的 `stm32/build-enabled/`。各路 `verified` 仍须按真实标定设置，具体限位和速度应来自当前机器人证据。

下载入口为PyOCD及CMSIS-DAP/DAPLink的SWD，目标 `stm32f407zgtx`，默认1MHz。

```powershell
pyocd load --target stm32f407zgtx --frequency 1000000 stm32/build/hexapod_f407_zp.elf
```

此命令供现场使用，本轮未执行。首次上板验证应断开舵机动力电源，先确认USB、串口、引脚和使能状态。

Flash分配为前640KiB固件、sector9参数、sector10标定、sector11日志。烧录前需备份板上原程序及尾部存储，防止覆盖既有数据。该存储布局按本移植新建，已有固件的存储内容须核对。

## 软件验证

- Arm GNU分别构建默认版与输出使能版，生成ELF/HEX/BIN。
- `test_zp_serial.c`通过主机gcc严格警告及AddressSanitizer/UndefinedBehaviorSanitizer检查，覆盖编码、映射、18路整组、最新目标、限速、停止、超时及发送失败。
- 上游网页解析/固件契约/启动器检查177项通过。完整串口桥端到端测试尚待具备socat的环境执行。
- 现有六足机器人项目的全量438项Python回归通过。这组回归覆盖原项目已有功能，新串口驱动由上面的专门C测试覆盖。

主机测试可在Linux/WSL运行。

```sh
gcc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined stm32/zp_serial.c stm32/test_zp_serial.c -o /tmp/hexapod-zp-test
/tmp/hexapod-zp-test
```

## 后续现场验收

先验证禁用输出版的USB枚举、版本信息、网页参数读取与存储，再验证UART2空载波形和实际板级路由。随后按现场确认的ID、模式、机械范围和支撑条件，进行独立单舵机动作，再扩展单腿、整机悬空及落地步态。

尚待验证的项目包括全部板级外设、总线发送节奏、单舵机跟随、停止/断电、连续步态和负载响应。当前代码不构成这些项目的实机通过记录。

## 许可与来源

上游固件GPLv3及作者声明保留在工程中。TinyUSB来源为 `hathach/tinyusb` 提交 `2d09fd9ba9179ce2ed3853a685d65bfbd35165a6`，其MIT许可证随源码保存。CMSIS Core和STM32F4设备头文件附带各自许可证。
