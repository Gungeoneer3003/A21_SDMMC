# Introduction

This project provides a more personalized way of keeping track of the time and things that need to be done by implementing a custom hourly chime dependent on there being recent motion. The current time is always displayed on an LCD panel using the RTC, but the LCD panel also displays the selected alarm time. Recent motion lasts for five seconds and is provided through a pin interrupt from the motion sensor. The main loop polls PB0 and a falling edge activates an LED if there's motion detected, which is also activated if the main loop polling the alarm A flag finds it set. If there is recent motion and the clock is on the hour, then it will play a random chime corresponding to the hour. This random chime is determined by the board's RNG component and the full 32-bit RNG value is tempoarily displayed on the LCD panel. For example, 07/001.mp3 has a chance as well as 07/002.mp3 of being played at 7:00 if there was recent motion. This audio is played from the DFPlayer mini module, which is connected through UART1 and outputs to a speaker. Pressing a button for a short amount of time changes the alarm preset. For debug purposes, making a long press on this button can change the RTC time to 5 seconds before the next hour. 


## Target Assignments
* A6 - UART communication with a DFPlayer Mini at 9600 baud.
* A16 - Pin interrupts through the PIR falling-edge interrupt on PB0 that activates an on-board LED.
* A18 - Hardware RNG selects a random audio clip to be played. 
* A23 - Real-time clock displayed and measures time, sending an interrupt at a given alarm time.

## Software Architecture

There are various source code files in this project, one for each peripheral. Each one is brought together in main.c into a central program loop. The pir.c and pir.h pair manage the motion sensor peripheral, and is also responsible for the subsequent interrupt handler. The dfplayer.c and dfplayer.h pair are responsible for playing songs through the DFPlayer mini module through UART1. The rng and rtc pairs manage the RNG and RTC components within the STM32 board. Lastly, the lcd files are from past assignments and support the main loop.   

## Peripheral Interface and Verification

As there are a lot of peripherals involved in this project, each was programmed, calibrated, and tested individually before using it in main. First was the DFPlayer Mini module, which was calibrated using UART1 and then tested for a single song. Next was the PIR, which involved pin interrupts and tested through a falling-edge interrupt and by seeing if the on-board LED turned on. The RNG peripheral was then implemented and tested by adding an additional song, later displaying the full 32-bit RNG . The RTC was the last, requiring calibrating the write protection and the time set. It also involved displaying the time on the LCD and testing that the RTC alarm would set the on-board led when the PIR was turned off, which led to bringing all of the peripherals together in main. 

## Schematic

The schematic below shows how the hardware is wired.

![Hourly Chime schematic](KiCADSchematic.png)
