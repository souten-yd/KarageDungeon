# PlatformIO の事前処理: 毎回 build.py を流し（変わった物だけ作り直すので速い）、-I を足す。
# 以前は header が無いときだけ流していて、sizes.json や素材を変えても古い header のまま像が作られた（2026-12-10: StopWatch が 4.1MB になった）。
import os
import subprocess
import sys

Import("env")  # noqa: F821

root = env.subst("$PROJECT_DIR")  # noqa: F821
board = env.subst("$PIOENV").split("-")[0]
hdr = os.path.join(root, "out", board, "builtin_assets.h")
subprocess.check_call([sys.executable, os.path.join(root, "tools", "assets", "build.py")], cwd=root)
env.Append(CPPPATH=[os.path.join(root, "out", board)])  # noqa: F821
