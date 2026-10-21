# Hexapod Robot

A hexapod robot based on the Raspberry Pi Pico (RP2040). 18 digital servos (2× PCA9685),
BNO055 IMU auto-leveling, and three input sources: ELRS CRSF / PS2 controller / USB.

[中文](README.md) · [STATUS.md](STATUS.md) (firmware details: GPIO / parameters / gaits / debugging / circuit protection)

> ⚠️ **This project is under active development; features and interfaces may change at any time.**

![Robot photo](docs/images/robot.png)

## Contents

- [Features](#features)
- [Quick Start](#quick-start)
- [Hardware Overview](#hardware-overview)
- [Frame](#frame)
- [Controls](#controls)
- [Repository Layout](#repository-layout)
- [License](#license)

## Features

### Motion Control

- Control loop (100 Hz by default, adjustable at runtime from 50–200 Hz) + real-time IK;
  four gaits (tripod 6/8, ripple, wave) + bionic continuously variable speed
- Balance mode (direct body-attitude control) + IMU attitude-compensated auto-leveling (optional)
- Kinematics geometry (leg segment lengths / stance height / servo zero positions / mounting
  angles / body and foot offsets) is exposed as runtime parameters, adjustable on the web
  "Geometry" page and applied at boot

### Input & Control

- CRSF and PS2 drivers are always compiled in; switch at runtime with `!MODE`, no rewiring or
  plugging. Both drivers share one set of channels and parameters (the controller's sticks and
  buttons are mapped to the same channel numbers in firmware); the RC page shows raw protocol
  values in real time at 5 Hz (CRSF 16 channels 172–1811 / PS2 four sticks 0–255 + 16 buttons)
- Betaflight-style "Modes" page: which channel and which positions arm / balance / gait /
  stand posture are on (mode matrix), plus which button group triggers one-shot actions
  (combo keys; RC buttons = channels CH5–CH16). All runtime parameters, persisted with
  `!CFGW`; each row can be set to "click-trigger" (toggle on a flip) or hold-to-activate.
  The same config works for both RC and gamepad — arming defaults to level semantics
  (flipping the switch away disarms); enabling "click-trigger" turns it back into
  flip-to-toggle

### Live Tuning

- 92 runtime parameters (gait stroke / thresholds / switches / direction inversion / IMU feel /
  channel mapping / mode matrix and combo keys / geometry / control period / peripheral
  ownership and baud rates / pin assignment) adjustable live from the web UI or serial:
  `!CFG` / `!CFGR` / `!CFGW`. Changes take effect immediately (geometry group excepted:
  after reboot); `!CFGW` stores them to flash
- Betaflight-style "Ports" page: one row per pin group; for remappable pins (UART0 / input
  UART1 / motors GP2-3 / foot switches GP16-21 / external header GP26-27) changing the
  function dropdown writes the parameter. GP23/24/29 are not broken out on the board (they are
  connected internally on the Pico module to SMPS mode / VBUS detect / VSYS detect); the page
  can still switch them between input and output and drive them with `!GPO`, but they are for
  debugging only. Fixed pins are read-only. The status column reports each pin's measured
  level (`!PORTS` polling), so mismatches between parameters and hardware are visible

### Protection & Reliability

- Battery protection (over-voltage / low-voltage / over-discharge automatically cuts servo
  power), hardware watchdog, I2C bus auto-recovery
- Non-volatile storage: calibration parameters (18× horn_offset + PWM period) persisted in
  flash; ring-buffered event log (BOOT / battery / calibration), `!SAVE` / `!LOG` / `!LOGC`

### Onboard Peripherals (controllable at runtime)

- 2× DC motors (speed only, no direction pin) / buzzer / dual LEDs
- External UART0 (GP0 / GP1) / external I2C or ADC (GP26 / 27) / 14 spare PCA9685 PWM channels
- Serial commands + web "Peripherals" page (peripherals not yet wired; see [STATUS.md](STATUS.md))
- TCP/IP remote access: the serial console includes a TCP bridge (multi-client broadcast +
  reverse command downlink); can run headless, use `tools/tcp_monitor.py` to operate remotely

### Open Source

- PCB design, Gerber, full project BOM, and mechanical STEP files are all open source
  (see [hardware/](hardware/))

## Quick Start

### Build & Flash

```bash
cd pico/build && make -j$(nproc)
```

Drag the resulting `hexapod_pico.uf2` onto the Pico's USB drive to flash; on Linux, no button
press needed: `picotool load -f -x build/hexapod_pico.uf2` (the running firmware is soft-reset
into BOOTSEL).

Debug console:

```bash
python3 tools/serial_console.py    # auto-connect, reconnect on disconnect
```

### Web Configurator

One page, three ways to open it:

| Method | Use case | How |
| --- | --- | --- |
| **Direct** (zero install) | Board plugged into your own computer | Open <https://gitcfyang.github.io/hexapod_robot/> in Chrome / Edge / Opera → click "Connect" → pick the Pico in the browser's serial-port picker. The page talks to USB serial directly (Web Serial); no local service, nothing to download |
| **Local file** | Same, but offline / no waiting for deployment | Double-click the local [index.html](tools/webconfig/index.html) — same page, same features; you just need the file yourself (Chrome treats `file://` as a secure context, so serial works) |
| **Local service** | Board plugged into another machine, or you need to flash | `python3 tools/webconfig/run.py start` → open `127.0.0.1:8080` |

- The direct-connect page is published automatically on every push to main (~10 minutes to go
  live; first time, set Settings → Pages Source to GitHub Actions — one-time). Safari does not
  support Web Serial; Firefox needs 151+. If your browser offers no serial-port picker, use
  "Local service".
- ⚠️ **Flashing is not available over direct connect** — drag the uf2 onto the Pico's USB drive
  as usual.
- `run.py` also has `stop` / `restart` / `status` / `logs` (restart = terminate the old process,
  then start a new one); it only manages the HTTP service, not the serial bridge. On Linux,
  `tools/webconfig/run.sh start` wraps it; running `python3 tools/webconfig/server.py` directly
  works the same. The cross-platform entry point is `run.py` (also works on Windows / WSL), but
  the serial bridge `serial_console.py` is Linux-only; on Windows, use the browser from another
  machine and forward the port via VSCode.

You first land on the **start page**: it shows whether the hardware is online and which firmware
the robot is running, and can flash new firmware with one click. Once a device is detected,
click "Connect" to enter the debug UI:

| Page | Function |
| --- | --- |
| Status | Live voltage / I2C / IMU / servo angles |
| Parameters | Tabbed by function (gait / posture / geometry / RC / modes / power / balance / control / peripherals / ports); sliders change parameters and write flash |
| Geometry | Leg lengths / stance height / servo zero positions / mounting angles / offsets (apply after reboot) |
| RC | Input-source switching + live channel display |
| Modes | Mode matrix for arm / gait / stand posture + combo keys + click-trigger + live status badges |
| Control | Servo power switch + walk / turn / gait / leg-lift buttons + PWM period sliders for both PCA9685 boards |
| Peripherals | Motor / LED / buzzer / external UART / external I2C + ADC / spare PWM control cards |
| Ports | Function selection per pin pair (remap pins, switch GP23/24/29 between input/output and drive levels, fixed pins read-only), plus measured pin levels |
| Calibration | Per-servo mechanical center (select cell → move slider to neutral → set center) → servo walkthrough / save / bus scan → voltage calibration (multimeter reading → divider ratio) → IMU calibration (calibration level display / reset and recalibrate) |
| Log | Serial log + command input |

Unplugging USB, losing the bridge, or clicking "Disconnect" returns to the start page; see
[STATUS.md](STATUS.md) for details.

Before connecting you can check "Allow RC control while debugging" — unchecked (default) means
the RC only reports channel values during debugging and the robot only accepts web commands;
the robot itself returns control to the RC after 6 s without a heartbeat (so a hung web page
cannot lock it up).

**Remote access**: the console also opens a TCP bridge by default (`127.0.0.1:7100`); open
another terminal and run `python3 tools/tcp_monitor.py` to send and receive commands remotely
(multiple instances allowed).

**Letting others use the web UI**: if the board is next to them, just have them open the Pages
direct-connect page above (nothing to do on your side). Only if the board is plugged into your
machine and another computer needs to see it do you need the following — the service listens on
`127.0.0.1` only (local browser) by default; to let other computers connect, pass a listen
address when starting it:

- Same LAN: `run.py start --host 0.0.0.0`, then open `http://<this-machine-IP>:8080` on any device
- Across networks without exposing it publicly: use Tailscale (already running on this machine)
  or another private network: `run.py start --host <tailnet IP>`; devices on the same network
  open `http://100.x.y.z:8080`; routes that fail on both interfaces do not go through it

⚠️ **The service has no authentication**: anyone who can reach the page can arm the robot,
drive all 18 servos, and flash firmware. So either do not open a public tunnel that "any browser
can reach", or add authentication first (TODO, see STATUS). (The direct-connect path does not
have this problem: the page is public, but only someone who plugs the board into their own
computer and personally selects the serial port in the browser prompt can operate it — commands
never pass through any server.) Keep the serial bridge (7100) bound to localhost; do not expose
it along with the web UI.

## Hardware Overview

![PCB photo](docs/images/pcb.jpg)

| Part | Configuration |
| --- | --- |
| MCU | Pico (RP2040) |
| Servos | 18× dual-axis digital servos, 2× PCA9685 |
| IMU | BNO055 (I²C 0x29) |
| Battery | 2S 18650, GP28 ADC2 divider 47/377 (330k+47k); over-voltage / low-voltage / over-discharge automatically cut servo power (implemented with dual AO4407A) (`batt_check` defaults to 0, to be enabled after the new board's divider is measured; the divider ratio can be recalibrated with one click on the web calibration page from a multimeter reading) |
| Other | 6× foot microswitches · passive buzzer · dual LEDs · 2× DC motors (speed control) |
| Reserved, not wired | External UART0 (GP0 / GP1) · external I2C or ADC (GP26 / 27) · 14 spare PCA9685 PWM channels (channel numbers do not overlap servo channels and can output in the same batch) |

Full GPIO map and battery-protection behavior: see the hardware section of [STATUS.md](STATUS.md).

## Frame

This project's frame uses 18× **dual-axis servos** (STEP model in
[hardware/mechanical/](hardware/mechanical/)). A low-cost alternative is the 3D-printed
[MakeYourPet/hexapod](https://github.com/MakeYourPet/hexapod) (MIT, MG996R single-axis servos):
porting this firmware only requires changing leg segment lengths, servo zero positions, mounting
angles and other geometry parameters (web "Geometry" page or `!CFG`, applied after reboot; see
[STATUS.md](STATUS.md) for details). The IK and gait algorithms need no changes (both are
3-joint legs).

## Controls

| Mode | CH1 | CH2 | CH3 | CH4 | CH5–CH8 |
| --- | --- | --- | --- | --- | --- |
| Normal | Strafe left/right | Forward / backward | Body height | Yaw in place | Arm / gait / stand posture / balance mode |
| Balance | Body roll | Body pitch | Body height | Body yaw | Same as above |

CH1–CH8 above are the **default** mapping and can all be changed in the web UI (the "RC" page
changes stick channels; the "Modes" page changes switches): stick channels accept `0–19`
(`!CFG ch_fwd <0-19>`); switches are a "channel + low / mid / high position" mode matrix.
**The RC transmitter and the gamepad share this one setup** — the gamepad's sticks and buttons
are first mapped to the same channel numbers, then go through the same mapping. Changes take
effect immediately and are persisted with `!CFGW`.

Each row can also be set to "click-trigger": unchecked = active only while inside the active
range (arming works this way from the factory); checked = act once when entering the range
(arm / balance toggle, gait / stand posture select once). One-shot gamepad actions (gait/stand
selection, leg lift, emergency stop) live in the combo-key table on the "Modes" page; RC buttons
are channels CH5–CH16.

Direction inversion defaults to 0. If a direction feels reversed, toggle "invert" on the "RC"
page (e.g. `!CFG inv_str 1`) rather than changing the channel number.

The input source is determined by the `input_mode` parameter (`!MODE crsf|ps2` or the web
button; persisted with `!CFGW`); `INPUT_CONTROL_MODE` is only the factory default. The full PS2
button mapping is in STATUS.md.

## Repository Layout

```text
hexapod_robot/
├── pico/        # RP2040 firmware (HAL structure: Inc/Src)
├── tools/       # serial console serial_console.py (+ TCP bridge) · IK simulator ik_gait_debug.py
│              # webconfig/ web configurator · tcp_monitor.py remote client · hardware-free tests
├── hardware/    # PCB design / mechanical / BOM (see hardware/README.md)
├── README.md    # Chinese
├── README_EN.md # English (this file)
└── STATUS.md    # firmware details: GPIO / parameters / gaits / debugging / circuit protection
```

## License

Firmware: GNU GPLv3 (see [LICENSE](LICENSE)). Hardware files are licensed separately (see
[hardware/README.md](hardware/README.md)).
