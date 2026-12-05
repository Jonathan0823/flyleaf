"""
CI-only PlatformIO extra script: compile through ccache when it is installed.

Loaded with PLATFORMIO_EXTRA_SCRIPTS in .github/workflows/ci.yml, never from
platformio.ini, so local builds are unchanged. ccache keys on file contents, so a
fresh checkout's new timestamps still hit the cache.
"""

import shutil

Import("env")  # noqa: F821 - SCons builtin

if shutil.which("ccache"):
    for var in ("CC", "CXX"):
        tool = env.get(var)  # noqa: F821
        if tool and not str(tool).startswith("ccache "):
            env.Replace(**{var: f"ccache {tool}"})  # noqa: F821
    print("ci_ccache: compiling through ccache")
