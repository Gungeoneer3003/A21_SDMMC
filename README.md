# Introduction

This project provides a more personalized way of keeping track of the time and things that need to be done by implementing a custom hourly chime dependent on there being recent motion. The current time is always displayed on an LCD panel using the RTC, but the LCD panel also displays the selected alarm time. Recent motion lasts for five seconds and is provided through a pin interrupt from the motion sensor. The main loop polls PB0 and a falling edge activates an LED if there's motion detected, which is also activated if the alarm sends an interrupt. If there is recent motion and the clock is on the hour, then it will play a random chime corresponding to the hour. This random chime is determined by the board's RNG component. For example, 07/0001.mp3 has a chance as well as 07/0002.mp3 and 07/0003.mp3 of being played at 7:00 if there was recent motion. This audio is played from the DFPlayer mini module, which is connected through UART1 and outputs to a speaker. Pressing a button for a short amount of time changes the alarm preset. For debug purposes, making a long press on this button can change the RTC time to 5 seconds before the next hour. 


## Target Assignments
* A6 - UART communication with a DFPlayer Mini at 9600 baud.
* A16 - Pin interrupts through the PIR falling-edge interrupt on PB0 that activates an on-board LED.
* A18 - Hardware RNG selects a random audio clip to be played. 
* A23 - Real-time clock displayed and measures time, sending an interrupt at a given alarm time.

## Software Architecture

There are various source code files in this project, one for each peripheral. Each one is brought together in main.c into a central program loop. The pir.c and pir.h pair manage the motion sensor peripheral, and is also responsible for the subsequent interrupt handler. The dfplayer.c and dfplayer.h pair are responsible for playing songs through the DFPlayer mini module through UART1. The rng and rtc pairs manage the RNG and RTC components within the STM32 board. Lastly, the lcd and init files are from past assignments and support the main loop.   

## Schematic

The schematic below shows how the hardware is wired.

![Hourly Chime schematic](KiCADSchematic.png)
