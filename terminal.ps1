param(
    [string]$Port = "COM8",
    [int]$Baud = 115200
)

python -m serial.tools.miniterm COM8 115200
