# init_h.py FILE: the two places in the PC's metalslugxx_init.h (translated on Windows, not in the patch) that have to be different on
# the Mac, as in resources/templates/codegen/init_h.inja. Changes nothing when they are there already, and stops when it doesn't know the file.
import os, re, sys

path = sys.argv[1]
if not os.path.exists(path):  # (build.sh configures before it translates: the header comes later)
    sys.exit()
text = before = open(path, encoding="utf-8", newline="").read().replace("\r\n", "\n")
if "clang::musttail" not in text:
    text, found = re.subn(r"(#define DEFINE_REX_FUNC\(name\) .*\\\n.*alias.*\\\n.*\n)", lambda m: """#if REX_PLATFORM_MAC
// Apple's object files have no aliases. The name that our own code may replace is a weak function that jumps to the
// translated one; it is hidden, or the system would look up all 46,000 at every start.
#define DEFINE_REX_FUNC(name)                                                    \\
  REX_EXTERN(__imp__##name);                                                     \\
  extern "C" __attribute__((visibility("hidden"))) REX_WEAK_FUNC(name) {         \\
    [[clang::musttail]] return __imp__##name(ctx, base);                         \\
  }                                                                              \\
  REX_EXTERN(__imp__##name)
#else
""" + m.group(1) + "#endif\n", text)
    if found != 1:
        sys.exit("init_h.py: DEFINE_REX_FUNC isn't where it was in " + path)
wide = "#if REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)\n#define REX_PHYS_HOST_OFFSET"
if wide not in text:
    narrow = "#if REX_PLATFORM_WIN32\n#define REX_PHYS_HOST_OFFSET"
    if text.count(narrow) != 1:
        sys.exit("init_h.py: REX_PHYS_HOST_OFFSET isn't where it was in " + path)
    text = text.replace(narrow, wide)
if text != before:
    open(path, "w", encoding="utf-8", newline="").write(text)
