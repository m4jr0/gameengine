import argparse
import os
import shutil
import subprocess
from pathlib import Path

here = Path(__file__).resolve().parent
repo = here.parents[2]
parser = argparse.ArgumentParser()
parser.add_argument("--jobs", type=int, default=2)
parser.add_argument("--vcpkg-root", type=Path, default=repo / ".vcpkg")
args = parser.parse_args()
out = here.parent / "build" / "complex"
def run(*cmd, **kwargs):
    subprocess.run([str(x) for x in cmd], check=True, **kwargs)
run("cmake", "-S", repo, "-B", out, "-G", "Ninja",
    "-DCMAKE_BUILD_TYPE=Release", "-DCOMET_BUILD_FOUNDATION_ONLY=ON",
    "-DCOMET_BUILD_TESTS=OFF", "-DCOMET_BUILD_PRISM=ON",
    "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
    "-DCMAKE_TOOLCHAIN_FILE=" + str(args.vcpkg_root.resolve() / "scripts/buildsystems/vcpkg.cmake"),
    "-DCMAKE_PROJECT_comet_game_engine_INCLUDE=" + str(here / "hook.cmake"))
run("cmake", "--build", out, "--target", "prism_complex_probe", "-j", args.jobs)
generated = out / "complex-probe/generated"
shutil.copyfile(here / "main.rs", generated / "main.rs")
run("rustc", "--edition=2024", generated / "main.rs", "-L", out,
    "-l", "dylib=complex_probe", "-o", out / "complex-test")
env = dict(os.environ)
env["LD_LIBRARY_PATH"] = str(out) + ":" + env.get("LD_LIBRARY_PATH", "")
run(out / "complex-test", env=env)
