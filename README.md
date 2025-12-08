# ble_app_car_control
Use nRF51822 to control BP Bluetooth Cars

The protocol is the same as used [Shell Motorsport Bluetooth Remote Control](https://gist.github.com/scrool/e79d6a4cb50c26499746f4fe473b3768) so it was easy to implement.

The application is flashed using ARM GDB with the help of Black Magic Probe.

## How to
Download nordic nRF5 SDK (nrf51sdk1000dc26b5e.zip) and SoftDevice S120 (s120_nRF51_210.zip) from https://www.nordicsemi.com/Products/nRF51822/Download#infotabs

Download GNU Arm Embedded Toolchain from https://developer.arm.com/downloads/-/gnu-rm

Extract all the zip files

Clone this repo into the extracted file
```
- nrf51sdk1000dc26b5e
  - ble_app_car_control
    - tiny-AES-c
  - components
  - documentation
  - examples
  - ...
```

Setup GCC by setting the path in file `nrf51sdk1000dc26b5e\components\toolchain\gcc\Makefile.windows` or `nrf51sdk1000dc26b5e\components\toolchain\gcc\Makefile.posix`

Change the COM port in Makefile line 4 or add `SERIAL_DEVICE=/dev/ttyUSB0` to flash the device

Flash the nordic SoftDevice S120 with `make flash_softdevice` or `make flash_softdevice SERIAL_DEVICE=/dev/ttyUSB0`

Compile the code with `make`

Compiling with logging via UART with `make TRACE_UART=1`

Flash the code with `make flash` or `make flash SERIAL_DEVICE=/dev/ttyUSB0`