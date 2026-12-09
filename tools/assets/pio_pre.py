# PlatformIO の事前処理: 本体へ埋め込む素材の header が無い・素材より古いときだけ build.py を流し、-I を足す。
import os
import subprocess
import sys

Import("env")  # noqa: F821

root = env.subst("$PROJECT_DIR")  # noqa: F821
board = env.subst("$PIOENV").split("-")[0]
hdr = os.path.join(root, "out", board, "builtin_assets.h")
if not os.path.exists(hdr):
    print("[assets] %s が無いので tools/assets/build.py を流す" % hdr)
    subprocess.check_call([sys.executable, os.path.join(root, "tools", "assets", "build.py")], cwd=root)
env.Append(CPPPATH=[os.path.join(root, "out", board)])  # noqa: F821
