"""Jedine misto pro nastaveni sysclk (a tedy i overclocku).

Hodnota se bere z `custom_picom8_sys_clock_khz` v platformio.ini; promenna
prostredi PICOM8_SYS_CLOCK_KHZ ji pro jednorazovy test prebije. Skript
prepise F_CPU desky i runtime define, takze `set_sys_clock_khz()` v main.cpp
a PIO delicky ve vga.c pocitaji se stejnym taktem. Stejny postup pouzivaji
projekty pico8 a picondra_vga.
"""
import os

Import("env")

clock_khz = os.environ.get(
    "PICOM8_SYS_CLOCK_KHZ",
    env.GetProjectOption("custom_picom8_sys_clock_khz", "240000"),
)
try:
    value = int(clock_khz, 10)
    if value < 80000:
        raise ValueError
except ValueError:
    raise RuntimeError(
        "PICOM8_SYS_CLOCK_KHZ musi byt cele cislo >= 80000 "
        "(configured Pico minimum; XGA PIO uses about 65 MHz)"
    )

# PIO-USB potrebuje nasobek 12 MHz. usb_keyboard_host_init() se pri jine
# hodnote jen tise nespusti, takze klavesnice prestane fungovat bez hlaseni;
# radeji to zachyt uz pri buildu.
if value % 12000:
    raise RuntimeError(
        "PICOM8_SYS_CLOCK_KHZ musi byt nasobek 12000 kHz kvuli PIO-USB "
        "(napr. 120000, 240000), zadano %d" % value
    )

# Manifest desky Pico nese vlastni F_CPU. Prepis ho drive, nez z nej
# PlatformIO vyrobi CPPDEFINES.
env.Replace(BOARD_F_CPU="%dL" % (value * 1000))
env.Append(CPPDEFINES=[("PICOM8_SYS_CLOCK_KHZ", value)])
print("[picoM8] sysclk/F_CPU: %d kHz" % value)
