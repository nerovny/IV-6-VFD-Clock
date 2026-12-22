# ИВ-6 VFD Digital Clock
![board](hardware/assembly.jpg)
+ _board: revision 1_
+ _firmware: version 2.0.0 (ESP32)_
## Overview
This is a 6-digit, 7-segment clock based on Soviet ИВ-6 vacuum fluorescent tubes.
The firmware runs on an ESP32 and is set up from an Android app over Bluetooth LE.

+ Time from the phone, from NTP over WiFi, or by hand with the rotary encoder; the PCF8563 RTC keeps it without power
+ Alarms (once or by days of the week) and three countdown timers
+ Numbers from the network on the tubes: currency rates, Bitcoin, temperature, anything that comes as JSON over HTTP(S)
+ Brightness control and a night mode
+ USB-C powered

> The revision 1 board carries an STM32F103. The ESP32 firmware expects the same VFD, RTC, encoder and buzzer
> circuits wired to an ESP32-WROOM-32 module or DevKit as listed in [include/config.h](include/config.h).
> The last STM32 firmware is in the git history (commit `81f714a`).

The core concept involves using a single 5V (USB-C) power source and converting the voltage to the 3.3V, 1.2V, and 27V levels required to operate the VFD tubes, microcontroller, and logic ICs. 
These circuits can be seen around the location of the rotary encoder on the right side of the board.

![main_view](hardware/VFD_IV6_front.png)

The circuit employs sequential updating of CD4511 BCD-to-7-segment latches and static control of the vacuum fluorescent tubes using TBD62783A eight-channel drivers. 
The static function of the VFD eliminates the flickering, extends the life of the lamps, but requires much more ICs.

![rear_view](hardware/VFD_IV6_back.png)

The unused MCU pins and 5v, 3v3 power rails are accessible via the 2.54mm headers and can be used for an additional LEDs, buttons, logic circuitry etc.

## Hardware
The 110x54mm 4-layer board is tight, but definitely doable by hand with the good iron. The road is mastered by the one who walks it.
+ [Schematic PDF](hardware/schematic.pdf)
+ [Interactive BOM HTML](http://htmlpreview.github.io/?https://github.com/nerovny/IV-6-VFD-Clock/blob/main/hardware/bom/ibom.html)
+ [Board dimensions](hardware/VFD_IV6_dimensions.png)
+ [Fabrication files](hardware/Gerber/)

## Firmware
VSCode + PlatformIO, Arduino framework for ESP32. Clone the repo, open the folder with the PlatformIO extension, build and upload over USB:

    pio run -t upload

| Signal | ESP32 GPIO | | Signal | ESP32 GPIO |
|---|---|---|---|---|
| BCD A, B, C, D | 16, 17, 18, 19 | | RTC SDA, SCL | 21, 22 |
| CD4017 clock | 23 | | Encoder A, B | 32, 33 |
| CD4017 reset | 25 | | Encoder button | 34 |
| Colon LEDs | 26 | | MODE button | 35 |
| Brightness PWM (CD4511 BI) | 27 | | Buzzer | 4 |

GPIO 34 and 35 have no internal pull-ups, the pull-ups on the board are required. All the pins can be changed in [include/config.h](include/config.h).

### Controls on the clock
+ Encoder rotation: brightness
+ Encoder button: set the time by hand (hours, minutes, seconds), MODE cancels
+ MODE button: date, then the network numbers one by one
+ Any button silences a ringing alarm or timer

### What the tubes can show
The CD4511 drivers know only the digits 0..9 and a blank, so a network number is shown as digits:
first its position in the list (1..6) in the left tube, then the value. With two decimal places the colon LEDs
stand for the decimal point: 92.35 is shown as `  92:35`. A minus sign cannot be shown.

## Android app
The [android](android/) folder is an Android Studio project (Kotlin, Jetpack Compose, Android 8.0+). Open it in Android Studio and run it on a phone.

+ The app finds the clock by itself. At the first connection Android asks for a pairing code: it is the six digits shown on the tubes
+ Every connection sets the clock time and time zone from the phone
+ Tabs: clock (time, brightness), alarms, timers, info (network numbers), settings (WiFi, NTP, night mode)
+ WiFi is needed only for NTP and the network numbers. The WiFi password is sent over the encrypted BLE link and is never sent back
+ After erasing the ESP32 flash remove "VFD-Clock" from the phone's Bluetooth devices and pair again

The info sources are configured as an address, a path to the number inside the JSON answer (`bitcoin.usd`, `Valute.USD.Value`)
and a refresh period. The app has presets for BTC and ETH (CoinGecko, Binance), USD and EUR to RUB (Central Bank of Russia) and the outside temperature (Open-Meteo).
HTTPS certificates are not verified by the clock.

### BLE protocol
Nordic UART Service (`6E400001-B5A3-F393-E0A9-E50E24DCCA9E`), one JSON document per line. Every request has `cmd` and `id`, the answer repeats the `id` and has `ok`.

| cmd | Arguments | Action |
|---|---|---|
| `status` | | Time, WiFi state, network numbers, timers |
| `get` | | Read the settings |
| `set` | `cfg`: the keys to change | Change and store the settings |
| `time` | `t`: UTC seconds, `tz`: minutes east of UTC | Set the clock |
| `timer` | `i`: 0..2, `sec`: duration, 0 = cancel | Start or cancel a timer |
| `stop` | | Silence the alarm |
| `beep` | | Short beep |
| `show` | `n`: 0 = date, 1..6 = network number | Show a page on the tubes now |
