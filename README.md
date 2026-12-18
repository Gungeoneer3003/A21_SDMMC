# Names
Chris Amey and Alan Kusparmakov

# Demo Link



# Introduction

This project implements SDMMC using an Adafruit SDIO MicroSD Breakout module. This implementation uses a serial terminal through UART2 allowing a user to press the on-board button increment a counter. The counter is saved with each successful button press and written to the MicroSD card. Upon the board resetting, including through powercycling, the program will retrieve the saved value and restore it. 


# Code Structure

A large bulk of this submission comes from the SDMMC implementation. It involves setting up gpio and clocks so that the data can be read in and read out, but that is only a small portion of it. A lot of the code is spent on sending commands and verifying that the return codes and responses are correct. The full details, including the command traceback, are shown through the serial terminal, which has been included in the SDMMC implementation for debugging purposes. The SDMMC header file provides functions for initialization, writing to a block, and reading from a block. Lastly, there is also a sleep function implemented that's used throughout the other three, which uses the SysTick register.


## Schematic

The schematic below shows how the hardware is wired.

![Hourly Chime schematic](KiCADSchematic.png)
