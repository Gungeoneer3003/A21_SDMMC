#!/usr/bin/env bash

# Configure the Debug build before compiling its firmware target
cmake --fresh --preset Debug
configure_status=$?

if [ "$configure_status" -eq 0 ]; then
  cmake --build --preset Debug
  build_status=$?
else
  build_status=$configure_status
fi

printf '\nBuild exited with status %s.\n' "$build_status"
exit_status=$build_status

# Flash only on request and only after a successful build
if [ "$build_status" -eq 0 ] && [ "${1:-}" = "--flash" ]; then
  programmer_dir='/c/Program Files/STMicroelectronics/STM32Cube'
  programmer="$programmer_dir/STM32CubeProgrammer/bin/STM32_Programmer_CLI.exe"
  firmware='build/Debug/A21_SDMMC.elf'

  # Write the ELF over SWD, verify it, and reset the board
  "$programmer" -c port=SWD -w "$firmware" -v -rst
  exit_status=$?
  printf '\nFlash exited with status %s.\n' "$exit_status"
fi

# Keep a separately opened terminal visible so its output can be reviewed
read -r -p "Press Enter to close..."

exit "$exit_status"
