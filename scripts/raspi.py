"""Raspberry Pi port (ports/raspi) jako vlastni cile PlatformIO.

    pio run -t raspi          -> ports/raspi/kernel8-32.img
    pio run -t raspi_sdcard   -> ports/raspi/sdcard-out/ (strom pro SD kartu)
    pio run -t raspi_clean

V IDE jsou pod Project Tasks -> <env> -> Custom. Pi nema v PlatformIO
platformu, takze se preklada Makefilem portu (Circle ma vlastni build).
PlatformIO si na zacatek PATH dava svuj RP2040 toolchain; make ho dostane
bez adresaru ~/.platformio/packages, aby se vzal Arm GNU toolchain z PATH
shellu (jen ten ma knihovny pro Cortex-A53).
"""
import os
import subprocess

Import("env")

port_dir = os.path.join(env.subst("$PROJECT_DIR"), "ports", "raspi")


packages_dir = env.subst("$PROJECT_PACKAGES_DIR")


def shell_env():
    path = [d for d in os.environ.get("PATH", "").split(os.pathsep)
            if not d.startswith(packages_dir)]
    return dict(os.environ, PATH=os.pathsep.join(path))


def make(*goals):
    def action(target, source, env):
        cmd = ["make", "-C", port_dir, "-j%d" % (os.cpu_count() or 1)]
        return subprocess.call(cmd + list(goals), env=shell_env())
    return action


env.AddCustomTarget("raspi", None, make(), title="Build Raspberry Pi",
                    description="kernel8-32.img pro Pi 3B+ (Circle)")
env.AddCustomTarget("raspi_sdcard", None, make("sdcard"),
                    title="Raspberry Pi SD card",
                    description="ports/raspi/sdcard-out/")
env.AddCustomTarget("raspi_clean", None, make("clean"),
                    title="Clean Raspberry Pi",
                    description="Smaze objekty portu (Circle zustava)")
