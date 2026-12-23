#!/usr/bin/env python3
"""Print sysconfig and nanobind paths for xmake.lua (always exits 0)."""

import os
import re
import sys
import sysconfig

ld = sysconfig.get_config_var("LDLIBRARY") or sysconfig.get_config_var("LIBRARY") or ""
name = re.sub(r"^lib", "", ld)
name = re.sub(r"\.so.*$", "", name)
name = re.sub(r"\.(dylib|a)$", "", name)
libdir = sysconfig.get_config_var("LIBDIR") or sysconfig.get_config_var("LIBPL") or ""
print(f"version={sys.version_info[0]}.{sys.version_info[1]}")
print(f"include={sysconfig.get_path('include') or ''}")
print(f"libdir={libdir}")
print(f"lib={name}")
try:
    import nanobind

    print(f"nanobind={os.path.dirname(nanobind.__file__)}")
except Exception:
    print("nanobind=")
