# Circle build configuration for raspiM8. The top-level Makefile copies
# this into circle/Config.mk so that the Circle libraries and raspiM8 are
# always built with the same settings.

# Raspberry Pi 3B+, 32-bit (AArch32) -> kernel8-32.img.
RASPPI = 3
AARCH = 32
PREFIX = arm-none-eabi-

# Emulation, scanout and USB/menu each get their own core.
DEFINE += -DARM_ALLOW_MULTI_CORE
