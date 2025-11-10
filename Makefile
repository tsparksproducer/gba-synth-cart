# GBA Chiptune Synth Cartridge
# Build with devkitPro (devkitARM + libgba)
# Install: https://devkitpro.org/wiki/Getting_Started

TARGET := gbasynth
BUILD  := build
SOURCES := src
INCLUDES := include

# Use devkitARM's gba rules
include $(DEVKITPRO)/devkitARM/gba_rules
