PROJECT_NAME := ble_app_car_control

ifndef SERIAL_DEVICE
SERIAL_DEVICE=/dev/tty.usbmodemD6E5A7B01
endif

export OUTPUT_FILENAME
#MAKEFILE_NAME := $(CURDIR)/$(word $(words $(MAKEFILE_LIST)),$(MAKEFILE_LIST))
MAKEFILE_NAME := $(MAKEFILE_LIST)
MAKEFILE_DIR := $(dir $(MAKEFILE_NAME) )

TEMPLATE_PATH = ../components/toolchain/gcc
ifeq ($(OS),Windows_NT)
include $(TEMPLATE_PATH)/Makefile.windows
else
include $(TEMPLATE_PATH)/Makefile.posix
endif

MK := mkdir
RM := rm -rf

#echo suspend
ifeq ("$(VERBOSE)","1")
NO_ECHO := 
else
NO_ECHO := @
endif

# Toolchain commands
CC              := '$(GNU_INSTALL_ROOT)/bin/$(GNU_PREFIX)-gcc'
AS              := '$(GNU_INSTALL_ROOT)/bin/$(GNU_PREFIX)-as'
AR              := '$(GNU_INSTALL_ROOT)/bin/$(GNU_PREFIX)-ar' -r
LD              := '$(GNU_INSTALL_ROOT)/bin/$(GNU_PREFIX)-ld'
NM              := '$(GNU_INSTALL_ROOT)/bin/$(GNU_PREFIX)-nm'
OBJDUMP         := '$(GNU_INSTALL_ROOT)/bin/$(GNU_PREFIX)-objdump'
OBJCOPY         := '$(GNU_INSTALL_ROOT)/bin/$(GNU_PREFIX)-objcopy'
SIZE            := '$(GNU_INSTALL_ROOT)/bin/$(GNU_PREFIX)-size'
GDB             := '$(GNU_INSTALL_ROOT)/bin/$(GNU_PREFIX)-gdb'

#function for removing duplicates in a list
remduplicates = $(strip $(if $1,$(firstword $1) $(call remduplicates,$(filter-out $(firstword $1),$1))))

#source common to all targets
C_SOURCE_FILES += \
$(abspath ../components/libraries/util/app_error.c) \
$(abspath ../components/libraries/timer/app_timer.c) \
$(abspath ../components/libraries/util/nrf_assert.c) \
$(abspath ../components/drivers_nrf/hal/nrf_adc.c) \
$(abspath ../components/drivers_nrf/hal/nrf_ecb.c) \
$(abspath ../components/drivers_nrf/common/nrf_drv_common.c) \
$(abspath ../components/drivers_nrf/gpiote/nrf_drv_gpiote.c) \
$(abspath tiny-AES-c/aes.c) \
$(abspath main.c) \
$(abspath ../components/ble/ble_db_discovery/ble_db_discovery.c) \
$(abspath ../components/toolchain/system_nrf51.c) \
$(abspath ../components/softdevice/common/softdevice_handler/softdevice_handler.c)
ifeq ("$(TRACE_UART)","1")
C_SOURCE_FILES += \
$(abspath ../components/libraries/uart/retarget.c) \
$(abspath ../components/libraries/fifo/app_fifo.c) \
$(abspath ../components/libraries/uart/app_uart_fifo.c) \
$(abspath ../components/drivers_nrf/uart/nrf_drv_uart.c)
endif

#assembly files common to all targets
ASM_SOURCE_FILES = $(abspath ../components/toolchain/gcc/gcc_startup_nrf51.s)

#includes common to all targets
INC_PATHS += -I$(abspath .)
INC_PATHS += -I$(abspath tiny-AES-c)
INC_PATHS += -I$(abspath ../components/drivers_nrf/config)
INC_PATHS += -I$(abspath ../components/drivers_nrf/delay)
INC_PATHS += -I$(abspath ../components/libraries/util)
INC_PATHS += -I$(abspath ../components/ble/common)
INC_PATHS += -I$(abspath ../components/device)
INC_PATHS += -I$(abspath ../components/libraries/uart)
INC_PATHS += -I$(abspath ../components/libraries/fifo)
INC_PATHS += -I$(abspath ../components/libraries/timer)
INC_PATHS += -I$(abspath ../components/libraries/trace)
INC_PATHS += -I$(abspath ../components/softdevice/s120/headers)
INC_PATHS += -I$(abspath ../components/drivers_nrf/hal)
INC_PATHS += -I$(abspath ../components/toolchain/gcc)
INC_PATHS += -I$(abspath ../components/toolchain)
INC_PATHS += -I$(abspath ../components/drivers_nrf/common)
INC_PATHS += -I$(abspath ../components/drivers_nrf/gpiote)
INC_PATHS += -I$(abspath ../components/drivers_nrf/uart)
INC_PATHS += -I$(abspath ../components/ble/ble_db_discovery)
INC_PATHS += -I$(abspath ../components/softdevice/common/softdevice_handler)

OBJECT_DIRECTORY = _build
LISTING_DIRECTORY = $(OBJECT_DIRECTORY)
OUTPUT_BINARY_DIRECTORY = $(OBJECT_DIRECTORY)

# Sorting removes duplicates
BUILD_DIRECTORIES := $(sort $(OBJECT_DIRECTORY) $(OUTPUT_BINARY_DIRECTORY) $(LISTING_DIRECTORY) )

# CFLAGS
CFLAGS += -DNRF51
# ---
ifeq ("$(TRACE_UART)","1")
CFLAGS += -DTRACE_UART -DDEBUG_NRF_USER
CFLAGS += -Wall -Werror -g -O0
else
CFLAGS += -Wall -Werror -O3
endif
# flags common to all targets
CFLAGS += -DSOFTDEVICE_PRESENT
CFLAGS += -DSWI_DISABLE0
CFLAGS += -DS120
CFLAGS += -D__HEAP_SIZE=0
CFLAGS += -DBLE_STACK_SUPPORT_REQD
CFLAGS += -mcpu=cortex-m0
CFLAGS += -mthumb -mabi=aapcs --std=gnu99
CFLAGS += -mfloat-abi=soft
# keep every function in separate section. This will allow linker to dump unused functions
CFLAGS += -ffunction-sections -fdata-sections -fno-strict-aliasing
CFLAGS += -fno-builtin --short-enums

# keep every function in separate section. This will allow linker to dump unused functions
LDFLAGS += -Xlinker -Map=$(LISTING_DIRECTORY)/$(OUTPUT_FILENAME).map
LDFLAGS += -mthumb -mabi=aapcs -L $(TEMPLATE_PATH) -T$(LINKER_SCRIPT)
LDFLAGS += -mcpu=cortex-m0
# let linker to dump unused sections
LDFLAGS += -Wl,--gc-sections
# use newlib in nano version
LDFLAGS += --specs=nano.specs -lc -lnosys

# Assembler flags
ASMFLAGS += -DNRF51
# ---
ifeq ("$(TRACE_UART)","1")
CFLAGS += -DTRACE_UART -DDEBUG_NRF_USER
endif
# Others
ASMFLAGS += -x assembler-with-cpp
ASMFLAGS += -DSOFTDEVICE_PRESENT
ASMFLAGS += -DSWI_DISABLE0
ASMFLAGS += -DS120
ASMFLAGS += -D__HEAP_SIZE=0
ASMFLAGS += -DBLE_STACK_SUPPORT_REQD
#default target - first one defined
default: clean nrf51822_xxaa_s120

#building all targets
all: clean
	$(NO_ECHO)$(MAKE) -f $(MAKEFILE_NAME) -C $(MAKEFILE_DIR) -e cleanobj
	$(NO_ECHO)$(MAKE) -f $(MAKEFILE_NAME) -C $(MAKEFILE_DIR) -e nrf51822_xxaa_s120

#target for printing all targets
help:
	@echo following targets are available:
	@echo 	nrf51822_xxaa_s120
	@echo 	flash
	@echo 	flash_softdevice


C_SOURCE_FILE_NAMES = $(notdir $(C_SOURCE_FILES))
C_PATHS = $(call remduplicates, $(dir $(C_SOURCE_FILES) ) )
C_OBJECTS = $(addprefix $(OBJECT_DIRECTORY)/, $(C_SOURCE_FILE_NAMES:.c=.o) )

ASM_SOURCE_FILE_NAMES = $(notdir $(ASM_SOURCE_FILES))
ASM_PATHS = $(call remduplicates, $(dir $(ASM_SOURCE_FILES) ))
ASM_OBJECTS = $(addprefix $(OBJECT_DIRECTORY)/, $(ASM_SOURCE_FILE_NAMES:.s=.o) )

vpath %.c $(C_PATHS)
vpath %.s $(ASM_PATHS)

OBJECTS = $(C_OBJECTS) $(ASM_OBJECTS)

OUTPUT_FILENAME := nrf51822_xxaa_s120
LINKER_SCRIPT := ../components/softdevice/s120/toolchain/armgcc/armgcc_s120_nrf51822_xxaa.ld
SOFTDEVICE_HEX := ../components/softdevice/s120/hex/s120_nrf51_2.1.0_softdevice.hex

nrf51822_xxaa_s120: $(BUILD_DIRECTORIES) $(OBJECTS)
	@echo Linking target: $(OUTPUT_FILENAME).out
	$(NO_ECHO)$(CC) $(LDFLAGS) $(OBJECTS) $(LIBS) -o $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out
	$(NO_ECHO)$(MAKE) -f $(MAKEFILE_NAME) -C $(MAKEFILE_DIR) -e finalize

## Create build directories
$(BUILD_DIRECTORIES):
	echo $(MAKEFILE_NAME)
	$(MK) $@

# Create objects from C SRC files
$(OBJECT_DIRECTORY)/%.o: %.c
	@echo Compiling file: $(notdir $<)
	$(NO_ECHO)$(CC) $(CFLAGS) $(INC_PATHS) -c -o $@ $<

# Assemble files
$(OBJECT_DIRECTORY)/%.o: %.s
	@echo Compiling file: $(notdir $<)
	$(NO_ECHO)$(CC) $(ASMFLAGS) $(INC_PATHS) -c -o $@ $<


# Link
$(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out: $(BUILD_DIRECTORIES) $(OBJECTS)
	@echo Linking target: $(OUTPUT_FILENAME).out
	$(NO_ECHO)$(CC) $(LDFLAGS) $(OBJECTS) $(LIBS) -o $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out


## Create binary .bin file from the .out file
$(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).bin: $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out
	@echo Preparing: $(OUTPUT_FILENAME).bin
	$(NO_ECHO)$(OBJCOPY) -O binary $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).bin

## Create binary .hex file from the .out file
$(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).hex: $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out
	@echo Preparing: $(OUTPUT_FILENAME).hex
	$(NO_ECHO)$(OBJCOPY) -O ihex $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).hex

finalize: genbin genhex echosize

genbin:
	@echo Preparing: $(OUTPUT_FILENAME).bin
	$(NO_ECHO)$(OBJCOPY) -O binary $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).bin

## Create binary .hex file from the .out file
genhex: 
	@echo Preparing: $(OUTPUT_FILENAME).hex
	$(NO_ECHO)$(OBJCOPY) -O ihex $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).hex

echosize:
	-@echo ''
	$(NO_ECHO)$(SIZE) $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out
	-@echo ''

clean:
	$(RM) $(BUILD_DIRECTORIES)

cleanobj:
	$(RM) $(BUILD_DIRECTORIES)/*.o

flash:
	@echo Flashing: $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out
	$(GDB) -q -ex "target extended-remote $(SERIAL_DEVICE)" -ex "monitor swdp_scan" -ex "attach 1" -ex "file $(OUTPUT_BINARY_DIRECTORY)/$(OUTPUT_FILENAME).out" -ex "load" -ex "tbreak main" -ex "run" -ex "quit"

## Flash softdevice
flash_softdevice:
	@echo Flashing: s120_nrf51_2.1.0_softdevice.hex
	$(GDB) -q -ex "target extended-remote $(SERIAL_DEVICE)" -ex "monitor swdp_scan" -ex "attach 1" -ex "monitor erase mass" -ex "load $(SOFTDEVICE_HEX)" -ex "detach" -ex "quit"
