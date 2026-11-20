"""Per-CPU SRAM overlays (scripts/picom8_cpu_overlay.ld, platform/cpu_overlay.c).

Post script: the framework has already set LDSCRIPT_PATH to its generated
memmap_default.ld. This builds picom8_memmap.ld from it with the overlay
sections spliced in before .scratch_x, so their flash load addresses follow
the framework's in order and .flash_end stays last.

The overlays share addresses with each other and with the NOLOAD heap by
design, so ld's section overlap check is turned off; the overlay block's
ASSERTs check the layout instead.
"""
import os
import re

Import("env")

base = os.path.join("$BUILD_DIR", "memmap_default.ld")
block = os.path.join("$PROJECT_DIR", "scripts", "picom8_cpu_overlay.ld")
out = os.path.join("$BUILD_DIR", "picom8_memmap.ld")


def splice(target, source, env):
    with open(str(source[0])) as f:
        text = f.read()
    with open(str(source[1])) as f:
        extra = f.read()
    match = re.search(r"\n([ \t]*/\*[^\n]*\*/[ \t]*\n)?[ \t]*\.scratch_x\s*:", text)
    if not match:
        raise RuntimeError("picoM8: .scratch_x not found in memmap_default.ld")
    with open(str(target[0]), "w") as f:
        f.write(text[:match.start() + 1] + extra + text[match.start() + 1:])


env.Depends("$BUILD_DIR/${PROGNAME}.elf",
            env.Command(out, [base, block],
                        env.VerboseAction(splice, "Generating $TARGET")))
env.Replace(LDSCRIPT_PATH=out)
# The platform may already have prepended "-T memmap_default.ld".
base_path = env.subst(base)
env.Replace(LINKFLAGS=[env.subst(out) if isinstance(f, str) and env.subst(f) == base_path
                       else f for f in env["LINKFLAGS"]])
env.Append(LINKFLAGS=["-Wl,--no-check-sections"])
