# BLDC test platform firmware

ESP32-S3 (N16R8 mini) + SimpleFOCMini v2.3 (DRV8316) + AS5047P encoder + GC9A01 round LCD,
driving an iPower GBM5208-12 gimbal motor (12N/14P = 7 pole pairs, ~15 Ω).

The firmware uses the SimpleFOC library from this repository (`symlink://..`).
Pictures of the boards are in [`../hardware`](../hardware).

## Build & flash

Requires [PlatformIO](https://platformio.org/). The platform is pinned to Arduino-ESP32 3.3.7 (IDF 5.5),
which this version of the library needs.

```
cd firmware
pio run -t upload
pio device monitor        # 115200, newline is sent on Enter
```

`Serial` is the native USB port (USB-C connector). The UART0 pins (TX/RX = IO43/IO44) are used as normal GPIOs.

## Wiring

Everything is 3.3 V logic, 12 V for the motor. **Only the inner pin rows of the ESP32 board are used.**
All grounds must be connected together.

```
          ESP32-S3 mini (USB-C at the bottom)

   inner-left                inner-right
   EN    ── (not used)                       IO1   ── Mini CS1
   IO8   ── Mini IN1                           IO4   ── Mini CS2
   IO10  ── Mini IN2                           IO6   ── AS5047P CSn
   IO12  ── Mini IN3                           TX    ── LCD DC          (IO43)
   IO14  ── Mini EN                            RX    ── AS5047P CLK     (IO44)
   IO16  ── LCD SCL                            IO46  ── AS5047P MISO
   IO18  ── LCD SDA                            IO39  ── AS5047P MOSI
   3V3   ── AS5047P 3V3, LCD VCC, LCD RES/BLK
   GND   ── GND of Mini, AS5047P, LCD
```

### SimpleFOCMini v2.3

| Mini pin | Connect to |
|---|---|
| `8-35V` screw terminal | 12 V supply (`+` / `–`) |
| `M1` `M2` `M3` | motor phases (any order, direction is detected automatically) |
| `IN1` / `IN2` / `IN3` | IO8 / IO10 / IO12 |
| `EN` | IO14 |
| `GND` | ESP32 GND |
| `CS1` / `CS2` | IO1 / IO4 (low-side current sense, 150 mV/A) |
| `CS3`, `VCC x0.1`, `3V3` | **not connected** (`3V3` is an *output* of the DRV8316, never tie it to the ESP32 3V3 rail) |

### AS5047P encoder board (3.3 V mode)

| Encoder pin | Connect to |
|---|---|
| `3V3` | ESP32 3V3 |
| `GND` | GND |
| `CSn` | IO6 |
| `CLK` | IO44 (RX) |
| `MISO` | IO46 |
| `MOSI` | IO39 |
| `5V`, `ABI`, `UVW` pins | not connected |

### GC9A01 1.28" round LCD

| LCD pin | Connect to |
|---|---|
| `VCC` | ESP32 3V3 |
| `GND` | GND |
| `SCL` | IO16 |
| `SDA` | IO18 |
| `DC` | IO43 (TX) |
| `CS` | GND (always selected) |
| `RES` | 3V3 |
| `BLK` | 3V3 (backlight always on) |

### Why these pins

* GPIO26–37 are used by flash / octal PSRAM, IO0/3/45/46 are strapping pins (IO46 is input-only, so it is only used as MISO), IO48 drives the on-board RGB LED – all avoided for outputs.
* The two SPI devices are on **separate SPI buses** (encoder: SPI2, LCD: SPI3), so LCD refreshes (core 0) never delay the encoder reads in the FOC loop (core 1).
* After counting driver (4) + encoder (4) + LCD (3) + current sense (2) there is no free inner-row pin left. That is why only two phase currents are measured (phase C is derived), the LCD `CS` is tied to GND, `RES`/`BLK` to 3V3, and the Mini's supply-voltage output isn't read.
* The photo's pin labels were read as "label column nearest to the board = inner row". Please check that against the silkscreen once.

## First power-up

1. USB only (no 12 V): the LCD shows `BOOT`/`ALIGNING`, the serial monitor prints the raw encoder angle – turn the rotor by hand, the value must change. If it doesn't: check the SPI wiring and the magnet.
2. Apply 12 V: at boot the rotor moves for ~2 s (sensor + current sense alignment, `ALIGN_VOLTAGE` = 3 V). Then the motor holds its current position in angle mode.
3. Send `A90` – the motor goes to 90°.

If the current sense alignment fails the firmware keeps running in plain voltage control (LCD shows the currents in orange) – check `CS1`/`CS2`.

## Serial commands

115200 baud, terminate with newline. Send `H` for the list.

| Command | Action |
|---|---|
| `A<deg>` | closed-loop **angle** (absolute, multi-turn), e.g. `A90`, `A-45` |
| `V<rad/s>` | closed-loop **velocity**, e.g. `V10` |
| `T<volt>` | **torque** mode (voltage), e.g. `T1.5` |
| `a<deg>` / `v<rad/s>` | open-loop angle / velocity (no encoder needed) |
| `E0` / `E1` | disable / enable motor, `X` = emergency stop |
| `Z` | set current position as 0° (until reset) |
| `S` | print status once |
| `D<ms>` | stream `ms,angle,target,vel,Uq,Iq,Imag` as CSV (`D0` stops) |
| `M...` | full SimpleFOC [Commander motor interface](https://docs.simplefoc.com/commander_interface): `MC0..5` motion mode, `MT0..3` torque type (current modes use the current sense), `MLU/MLV/MLC` limits, `MVP/MVI/MVF` velocity PID, `MAP` angle P, `MQP/MQI` current PID, ... |
| `?` | list registered commands |

Defaults (`src/config.h`): 12 V supply, 6 V voltage limit, 30 rad/s velocity limit.
The PID defaults are conservative starting points – tune them live with `M` commands, then copy the values to `config.h`.

## LCD

Dial ring with the shaft position (filled dot) and the target (white circle, angle modes), mode name, big angle in degrees,
target, velocity, motor current (magnitude / `Iq`), and `Uq`. During alignment it shows `ALIGNING...`, on a failed init `INIT FAILED`.
If the colours look inverted set `LCD_INVERT` to `false` in `config.h`.

## Notes / limits

* Current sense: DRV8316 low-side amplifiers at 150 mV/A and the 12-bit ESP32 ADC give ~5 mA per LSB; the displayed current is low-pass filtered. With a 15 Ω motor the current is only ~0.4 A at 6 V, so the current-controlled torque modes (`MT1`/`MT2`) are coarse – voltage control is the default.
* The AS5047P is an absolute encoder, so 0° is reproducible after a reset unless `Z` was used.
