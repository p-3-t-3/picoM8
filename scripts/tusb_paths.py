"""
Pre-build krok pro PlatformIO (earlephilhower Arduino-Pico).

Doplní do CPPPATH:
  1) adresář src/ projektu — aby TinyUSB našel picom8_tusb_config.h
     (odkazovaný přes -DCFG_TUSB_CONFIG_FILE)
  2) adresář se zdroji TinyUSB v balíčku frameworku — aby se přeložily
     soubory tinyusb_*_source.c, které #include-ují .c ze SDK
     (tusb.c, host/usbh.c, class/hid/hid_host.c, portable/raspberrypi/...).

Cestu k TinyUSB hledá nejdřív na známých místech, jinak ji dohledá
průchodem balíčku (hledá tusb.h vedle host/usbh.c).
"""
import os
from filecmp import cmp
from os.path import join, isdir, isfile
from shutil import copyfile

Import("env")

platform = env.PioPlatform()

# 1) src projektu (kvůli picom8_tusb_config.h)
proj_src = env.subst("$PROJECT_SRC_DIR")
proj_dir = env.subst("$PROJECT_DIR")
env.Append(CPPPATH=[proj_src])

# 2) zdroje TinyUSB v balíčku framework-arduinopico
fw = platform.get_package_dir("framework-arduinopico")

def looks_like_tusb_src(d):
    return isfile(join(d, "tusb.h")) and isfile(join(d, "host", "usbh.c"))

tusb_src = None
if fw:
    candidates = [
        join(fw, "pico-sdk", "lib", "tinyusb", "src"),
        join(fw, "tools", "libpico", "tinyusb", "src"),
        join(fw, "libraries", "Adafruit_TinyUSB_Arduino", "src", "tinyusb", "src"),
    ]
    for c in candidates:
        if isdir(c) and looks_like_tusb_src(c):
            tusb_src = c
            break
    if tusb_src is None:
        # fallback: dohledej průchodem balíčku
        for root, _dirs, files in os.walk(fw):
            if "tusb.h" in files and looks_like_tusb_src(root):
                tusb_src = root
                break

if tusb_src:
    env.Append(CPPPATH=[tusb_src])
    print("[picoM8] TinyUSB src: %s" % tusb_src)
else:
    print("[picoM8] VAROVANI: zdroje TinyUSB nenalezeny v balicku "
          "framework-arduinopico.")
    print("[picoM8] Doplnte cestu k .../tinyusb/src rucne do CPPPATH "
          "(build_flags = -I...), viz README.")

def apply_pio_usb_patches():
    """Keep the Pico-PIO-USB low-level fixes reproducible from the repo."""
    defines = env.ParseFlags(env.GetProjectOption("build_flags")).get("CPPDEFINES", [])
    for define in defines:
        name, value = define if isinstance(define, (tuple, list)) else (define, 1)
        if name == "PICOM8_KEYBOARD_MATRIX" and str(value) != "0":
            return
    libdeps = env.subst("$PROJECT_LIBDEPS_DIR")
    patch_src = join(proj_dir, "patches", "pio_usb")
    pioenv = env.subst("$PIOENV")
    candidates = [
        join(libdeps, "Pico PIO USB", "src"),
        join(libdeps, pioenv, "Pico PIO USB", "src"),
        join(proj_dir, ".pio", "libdeps", pioenv, "Pico PIO USB", "src"),
    ]
    pio_usb_src = next(
        (c for c in candidates if isfile(join(c, "pio_usb.c"))),
        None
    )
    if pio_usb_src is None:
        libdeps_root = join(proj_dir, ".pio", "libdeps")
        if isdir(libdeps_root):
            for root, _dirs, files in os.walk(libdeps_root):
                if root.endswith(join("Pico PIO USB", "src")) and \
                        "pio_usb.c" in files:
                    pio_usb_src = root
                    break

    if not pio_usb_src or not isdir(pio_usb_src):
        print("[picoM8] VAROVANI: Pico PIO USB libdeps zatim nenalezeny, "
              "patch nelze aplikovat.")
        return

    for name in ("pio_usb.c", "pio_usb_host.c"):
        src = join(patch_src, name)
        dst = join(pio_usb_src, name)
        if not isfile(src) or not isfile(dst):
            print("[picoM8] VAROVANI: PIO-USB patch chybi pro %s" % name)
            continue
        if cmp(src, dst, shallow=False):
            continue
        copyfile(src, dst)
        print("[picoM8] patched Pico PIO USB: %s" % name)

apply_pio_usb_patches()
