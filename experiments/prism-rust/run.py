# Linux-only experiment. Reuse an existing Comet build's vcpkg headers.
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
repo = here.parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--build", required=True, type=Path)
parser.add_argument("--glm-include", type=Path)
args = parser.parse_args()
build = args.build.resolve()
out = here / "build"
out.mkdir(exist_ok=True)
for tool in ("rustc", os.environ.get("CXX", "c++")):
    if not shutil.which(tool):
        sys.exit("Missing compiler: " + tool)
glm = args.glm_include or build / "vcpkg_installed/x64-linux/include"
if not (glm / "glm/glm.hpp").is_file():
    sys.exit("Pass --glm-include with the directory containing glm/glm.hpp")
subprocess.run([sys.executable, str(here / "generate.py"), str(build / "prismc"), str(out)], check=True)
subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-fPIC", "-shared",
                "-DCOMET_NAME=\"comet\"", "-DCOMET_VERSION_MAJOR=0",
                "-DCOMET_VERSION_MINOR=1", "-DCOMET_VERSION_PATCH=0",
                "-I", str(repo / "src/comet/core/include"),
                "-I", str(repo / "src/comet/build/include"),
                "-I", str(glm.resolve()), str(out / "bridge.cc"),
                "-o", str(out / "libprobe.so")], check=True)
shutil.copyfile(here / "main.rs", out / "main.rs")
subprocess.run(["rustc", "--edition=2024", str(out / "main.rs"), "-L", str(out),
                "-l", "dylib=probe", "-o", str(out / "probe")], check=True)
env = dict(os.environ)
env["LD_LIBRARY_PATH"] = str(out) + ":" + env.get("LD_LIBRARY_PATH", "")
subprocess.run([str(out / "probe")], env=env, check=True)
