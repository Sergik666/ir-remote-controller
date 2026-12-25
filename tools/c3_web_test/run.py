"""Build and run the host route test with real generated web assets."""
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as build:
    class MockEnv:
        def subst(self, name):
            return {"$PROJECT_DIR": str(root), "$BUILD_DIR": build}[name]
        def Append(self, **kwargs):
            pass

    script = root / "scripts/embed_web.py"
    exec(compile(script.read_text(), str(script), "exec"),
         {"Import": lambda name: None, "env": MockEnv()})
    binary = str(Path(build) / "test")
    subprocess.run([
        "g++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
        "-DIR_REMOTE_C3_STAGE=1", "-DIR_REMOTE_C3_IR_ENABLED=1",
        "-Itools/c3_web_test/stubs", "-Itools/c3_ir_test/stubs",
        "-Iinclude", "-I" + str(Path(build) / "generated_web"),
        "src/platform/esp32c3_local_web.cpp", "src/services/ir_service.cpp",
        "tools/c3_web_test/test.cpp", "-o", binary,
    ], cwd=root, check=True)
    subprocess.run([binary], check=True)
