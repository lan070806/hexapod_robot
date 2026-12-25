# STM32F407ZGT6 串口舵机移植

本目录将 gitcfyang/hexapod_robot 的应用移植至 STM32F407ZGT6，18路关节输出采用 ZP35D ASCII 串口。上游基线提交为 `67df4cc88b7e9c1e2fa54823f1895c6393976e80`，串口移植基线分支为 `codex/f407-zp-serial`，键盘任务分支为 `codex/keyboard-control`。

当前交付为可编译、经过主机软件测试的移植代码。板上运行、USB枚举、各外设、舵机跟随与停止效果均待现场验证。默认构建保持关节输出禁用，沿用现有机器人项目尚未开放普通硬件动作的状态。

## 功能与适配

- 步态相位、足端轨迹、逆运动学、机身姿态、键盘输入、参数、标定和事件日志纳入 F407 构建。
- `tools/webconfig`、串口控制台及 TCP 桥保存在完整工程中。F407 增加 TinyUSB CDC 适配，保留网页串口命令协议。PA9/PA10 的 USART1 也提供诊断控制台，请一次选用一个输入连接。
- 舵机经 `hal_servo_set_angle → servo_backend → zp_serial → USART2 DMA` 输出。查询功能按当前讨论暂不接入。
- IMU、足端开关、电池采样、左右舵机电源门控、电机、蜂鸣器、LED和扩展接口通过 `platform.c` 映射到 F407。
- 原项目空闲14路PWM外设保留其PCA9685实现，使用该项功能时仍需接入对应PCA9685。18个关节的串口输出可独立于PCA9685工作。
- 原项目网页UF2烧录入口仍面向Pico。F407固件采用本目录Arm GNU构建及PyOCD/SWD下载，网页内F407烧录适配待完成。

## 键盘使用

电脑浏览器读取键盘，经USB CDC把输入送到F407，再由USART2输出ZP35D目标。键盘使用电脑的USB接口，机器人控制线连接F407的PA11/PA12 USB接口。也可通过PA9/PA10诊断串口与USB转串口适配器连接电脑，一次使用一个控制连接。

在Chrome或Edge打开 `tools/webconfig/index.html`，点击连接并选择F407串口，进入“控制”页，点击“启用键盘”，再按Enter解锁。网页也支持原有本地串口桥连接方式。默认固件仍受 `BOARD_MOTION_ENABLED=0` 和逐路标定门槛约束，上板步骤见“构建”及“后续现场验收”。

| 按键 | 功能 |
|---|---|
| W / S | 前进 / 后退 |
| A / D | 左移 / 右移 |
| Q / E | 左转 / 右转 |
| R / F | 升高 / 降低机身，累计约10mm/s |
| Enter | 解锁 / 上锁，解锁时方向与升降键需全部松开 |
| B | 切换行走 / 姿态模式 |
| 1–5 | 波纹12 / 三足6 / 三足8 / 波浪24 / 快三足4 |
| [ / 反斜杠 / ] | 窄 / 正常 / 宽站姿 |
| Z / X | 降低 / 增加抬脚高度，每次5mm |
| Space | 清除行走及姿态输入，清除网页已按住的方向键 |
| Esc | 上锁并退出键盘 |

姿态模式下，W/S、A/D、Q/E分别调整俯仰、横滚和偏航，松键后对应姿态输入归零。R/F松开后保持已设机身高度。相反方向同时按下时相互抵消。Enter、B、步态、站姿和抬脚高度按单次按下触发，操作系统自动重复按键会被忽略。

本次选择固定键盘幅值。前后步长上限60mm、侧移及转向步长上限40mm，同时取运行参数中相应上限的较小值。左右及转向符号沿用原有 `!L/!R/!Q/!E` 命令。姿态幅值为 `body_rot_max` 的四分之一，默认10°。机身高度、抬脚高度沿用运行参数的范围。方向、幅值、实际位移与连续动作效果需现场验证。

键盘启用时先发中性帧并上锁，每100ms发送最新按键状态。固件在控制循环内检测有效键盘帧的400ms超时，触发后清除行走、姿态输入并设置 `robot_on=false`，当前会话随即作废。网页在发送间隔达到350ms时主动退出。窗口失焦、切换标签页、离开控制页、输入框获取焦点或连接断开，也会撤销键盘并尝试发送上锁帧。恢复连接后再次启用键盘，再按Enter解锁。

协议为 `!KEY <session> <sequence> <mask>`，使用32位无符号十进制数。新会话以中性帧开始，同一会话序号严格递增。固件拒绝重复、乱序、非法掩码和溢出值，这些帧会保留原有超时截止时间。网页同一时刻仅发送一个键盘请求，等待期间合并为最新方向状态，单次功能键以按下脉冲串行发送。标定模式会拒绝键盘动作。

失焦与断线的上锁帧属于尽力发送，固件超时构成独立保护。实际舵机停止、动力门控、失联及机器人支撑效果均待现场验证。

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
| 原CRSF接口预留 | PA0 TX、PA1 RX / UART4 | GP4、GP5 |
| 扩展串口 | PB10 TX、PB11 RX / USART3 | GP0、GP1 |
| IMU及可选PCA9685 | PB7 SDA、PB6 SCL / I2C1 | GP14、GP15 |
| 原PS2接口预留 | PD0、PD1、PD2、PD3 | GP6–GP9 |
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

- Arm GNU分别构建默认版与输出使能版，生成ELF/HEX/BIN，严格警告零报错。
- `test_keyboard.c` 使用主机gcc与ASan/UBSan验证组合方向、相反方向抵消、松键、姿态、高度、按键沿、限幅、非法/重复/乱序帧、超时、过期会话和时钟回绕。
- `test_keyboard.js` 验证浏览器键位、单次按键、发送合并、退出、异步启用取消、断线失败及网页脚本语法。Edge无头浏览器另完成7项页面交互检查，发送接口使用模拟函数。
- `test_zp_serial.c`通过主机gcc严格警告及AddressSanitizer/UndefinedBehaviorSanitizer检查，覆盖编码、映射、18路整组、最新目标、限速、停止、超时及发送失败。
- 上游网页解析/固件契约/启动器检查177项通过。完整串口桥端到端测试尚待具备socat的环境执行。
- 现有六足机器人项目的全量438项Python回归通过。这组回归覆盖原项目已有功能，新串口驱动由上面的专门C测试覆盖。

键盘页面逻辑测试可使用 `node stm32/test_keyboard.js`。主机C测试可在Linux/WSL运行。

```sh
mkdir -p tmp
gcc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -I pico/Inc stm32/keyboard.c stm32/test_keyboard.c -o tmp/keyboard-test
./tmp/keyboard-test
gcc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined stm32/zp_serial.c stm32/test_zp_serial.c -o tmp/zp-test
./tmp/zp-test
```

## 后续现场验收

先验证禁用输出版的USB枚举、版本信息、网页参数读取与存储，再验证UART2空载波形和实际板级路由。随后按现场确认的ID、模式、机械范围和支撑条件，进行独立单舵机动作，再扩展单腿、整机悬空及落地步态。

尚待验证的项目包括全部板级外设、总线发送节奏、单舵机跟随、停止/断电、连续步态和负载响应。当前代码不构成这些项目的实机通过记录。

## 许可与来源

上游固件GPLv3及作者声明保留在工程中。TinyUSB来源为 `hathach/tinyusb` 提交 `2d09fd9ba9179ce2ed3853a685d65bfbd35165a6`，其MIT许可证随源码保存。CMSIS Core和STM32F4设备头文件附带各自许可证。
