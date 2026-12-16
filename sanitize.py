Import("env")
from pathlib import Path

for directory in ("PROJECT_DIR", "PROJECT_PACKAGES_DIR", "PROJECT_CORE_DIR"):
    path = env.subst("$" + directory)
    if path:
        env.Append(CCFLAGS=["-ffile-prefix-map=" + Path(path).as_posix() + "=."])
