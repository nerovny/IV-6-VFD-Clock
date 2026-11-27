# ИВ-6 VFD Digital Clock
![board](hardware/assembly.jpg)
+ _board: revision 1.0.0_
+ _firmware: version 0.1 Alpha_
## Overview
This is a basic 6-digit, 7-segment clock based on Soviet ИВ-6 vacuum fluorescent tubes, powered by a widely accessible STM32F103CBT6 microcontroller. 

+ No AI
+ No WiFi
+ USB-C powered

The core concept involves using a single 5V (USB-C) power source and converting the voltage to the 3.3V, 1.2V, and 30–35V levels required to operate the VFD tubes, microcontroller, and logic ICs. 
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
The latest binary is [HERE](https://github.com/nerovny/IV-6-VFD-Clock/releases)

Use the onboard SWD header and STM32CubeProgrammer to flash it.

The firmware made with VSCode + PlatformIO using some HAL drivers. Source code is provided: just clone the repo and open the project with PIO VSCode plugin.
