PROJECT = GuitarPedal1590b
BUILDROOT = .
OPENWARE ?= $(BUILDROOT)/..

OPENOCD ?= openocd -f $(OPENWARE)/Hardware/openocd_h7.cfg

LDSCRIPT = $(OPENWARE)/Hardware/daisy.ld

include $(OPENWARE)/Hardware/daisy.mk

C_SRC = $(wildcard Src/*.c)
CPP_SRC = $(wildcard Src/*.cpp)
C_SRC += $(OPENWARE)/Source/usbd_audio.c
C_SRC += $(OPENWARE)/Source/sdram_daisy.c
C_SRC += $(OPENWARE)/Source/wm8731_daisy.c
CPP_SRC += $(OPENWARE)/Source/FirmwareHeader.cpp
CPP_SRC += $(OPENWARE)/Source/MidiStreamReader.cpp

CPPFLAGS += -DDAISY -DGUITARPEDAL1590B

include $(OPENWARE)/Hardware/sources.mk

C_SRC += $(C_SRC_DAC)
C_SRC += $(C_SRC_SDRAM)
C_SRC += $(C_SRC_SAI)
C_SRC += $(C_SRC_DSP)
C_SRC += $(C_SRC_OS)
C_SRC += $(C_SRC_USBD)
C_SRC += $(C_SRC_IWDG)
C_SRC += $(C_SRC_QSPI)
C_SRC += $(C_SRC_I2C)

include $(OPENWARE)/Hardware/h7.mk

.PHONY: upload dfu

# `make sysex` (common.mk) builds $(SYX); package it with the FirmwareSender-compatible
# Python packager instead of the external FirmwareSender/crc32 tools.
$(SYX): $(BIN)
	python3 -I $(OPENWARE)/Tools/owl_sysex.py -in $< -save $@

upload:
	$(OPENOCD) -c "program Build/$(PROJECT).elf verify reset exit"

dfu:
	sudo dfu-util -a 0 -s 0x08000000:leave -D Build/$(PROJECT).bin -d 0483:df11
