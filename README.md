# Owlsy for Daisy Seed GuitarPedal1590b

Fork of [antisvin/OpenWare_Owlsy](https://github.com/antisvin/OpenWare_Owlsy) `owlsy-v25.0.0` with a
`GuitarPedal1590b` target for a Daisy Seed Rev 5 in the bkshepherd GuitarPedal1590b PCB:
stereo audio + dynamically loaded OWL patches over USB MIDI. See
[GuitarPedal1590b/README.md](GuitarPedal1590b/README.md) for hardware notes, build, upload and recovery.

# OpenWare
Firmware for OWL devices

This repository contains firmware source code for several Rebel Technology devices and products, including Wizard, Alchemist and Magus.

Source libraries and drivers are contained in a git submodule. On first git checkout, do:

    git submodule init

To get the latest library version, do:

    git submodule update

To compile a project firmware, set the `TOOLROOT` in `Hardware/common.mk` and build with Gnu Make, either using the top level makefile (try `make help`) or by entering a project subdirectory.

Compiles with arm-gcc-none-eabi cross compiler. Debugging can be done with openocd.

STM32CubeMX `.ioc` files are available in the project subdirectories.
