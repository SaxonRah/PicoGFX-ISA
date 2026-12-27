"""Static validation of Pico extension detection and build-task contracts."""
from pathlib import Path
import json
import re

root = Path(__file__).resolve().parents[2]
header = "== DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work =="
for folder, board, target in [
    (root, "pimoroni_pico_plus2_rp2350", "picogfx_vga"),
    (root / "picogfx_isa/host", "pico", "picogfx_link_bench"),
]:
    cmake = (folder / "CMakeLists.txt").read_text()
    assert header in cmake and "pico_sdk_init()" in cmake
    assert (folder / "pico_sdk_import.cmake").is_file()
    for name, value in (("sdkVersion", "2.3.0"), ("toolchainVersion", "14_2_Rel1"), ("picotoolVersion", "2.3.0")):
        assert re.search(rf"^set\({name}\s+{re.escape(value)}\)$", cmake, re.M)
    assert re.search(rf'^set\(PICO_BOARD\s+{board}\s+CACHE STRING "Board type"\)$', cmake, re.M)
    assert re.search(rf"project\({target}\s", cmake)
    v = folder / ".vscode"
    parsed = {p.stem: json.loads(p.read_text()) for p in v.glob("*.json")}
    assert "raspberry-pi.raspberry-pi-pico" in parsed["extensions"]["recommendations"]
    assert parsed["settings"]["raspberry-pi-pico.cmakeAutoConfigure"]
    assert not parsed["settings"]["raspberry-pi-pico.useCmakeTools"]
    tasks = {t["label"]: t for t in parsed["tasks"]["tasks"]}
    assert tasks["Compile Project"]["args"] == ["-C", "${workspaceFolder}/build"]
    assert tasks["Run Project"]["args"][1] == "${command:raspberry-pi-pico.launchTargetPath}"
    assert "${workspaceFolder}/build/compile_commands.json" == parsed["settings"]["C_Cpp.default.compileCommands"]
    print(f"PASS: {folder.relative_to(root)}: {board}, {target}, Pico detection + tasks")
daughter = root / "picogfx_isa/daughter"
assert 'include("${CMAKE_CURRENT_LIST_DIR}/targets.cmake")' in (daughter / "CMakeLists.txt").read_text()
assert 'include("${CMAKE_CURRENT_LIST_DIR}/picogfx_isa/daughter/targets.cmake")' in (root / "CMakeLists.txt").read_text()
for name in ["main.c", "turns.c", "video.c", "video.pio", "../common/pgfx_commands.c", "../common/pgfx_screen.c"]:
    assert (daughter / name).is_file()
assert "-DPGFX_BATCH_BUILD=ON" in (root/"picogfx_isa/build_windows.bat").read_text()
print("PASS: shared daughter target, independent project folders and CLI fallback")
