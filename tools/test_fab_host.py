"""Build and run the real FaB model and LVGL UI off-screen on Windows.

Requires PlatformIO's toolchain-gccmingw32 package; no device or SDL needed.
Screenshots are written to .pio/fab-host/ as PPM and optionally PNG.
"""
import concurrent.futures
import os
import pathlib
import subprocess
import sys
import struct
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[1]
BUILD = ROOT / ".pio/fab-host"
PIO = pathlib.Path(os.environ.get("PLATFORMIO_CORE_DIR", pathlib.Path.home() / ".platformio"))
BIN = PIO / "packages/toolchain-gccmingw32/bin"
LVGL = ROOT / ".pio/libdeps/board_1_85B/lvgl"
ENV = dict(os.environ, PATH=str(BIN) + os.pathsep + os.environ.get("PATH", ""))


def run(args):
    result = subprocess.run(list(map(str, args)), cwd=ROOT, env=ENV, capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    return result.stdout


def main():
    BUILD.mkdir(parents=True, exist_ok=True)
    model_sources = [ROOT / f for f in ("src/fab/fab_model.cpp", "src/fab/fab_catalog.cpp", "src/fab/fab_records.cpp", "tests/fab/model_test.cpp")]
    print(run([BIN / "g++.exe", "-std=c++14", "-static", "-Isrc/fab", *model_sources, "-o", BUILD / "model_test.exe"]), end="")
    print(run([BUILD / "model_test.exe"]), end="")
    config = (ROOT / "include/config/lv_conf.h").read_text(encoding="utf-8")
    config = config.replace('#define LV_ASSERT_HANDLER while(1);', '#define LV_ASSERT_HANDLER abort();')
    config = config.replace('#define LV_ASSERT_HANDLER_INCLUDE <stdint.h>', '#define LV_ASSERT_HANDLER_INCLUDE <stdlib.h>')
    (BUILD / "lv_conf.h").write_text(config, encoding="utf-8")
    flags = ["-O1", "-DFAB_HOST_TEST", "-DBOARD_1_85B", "-DLV_CONF_INCLUDE_SIMPLE", "-DLV_LVGL_H_INCLUDE_SIMPLE",
             "-I" + str(BUILD), "-I" + str(LVGL), "-I" + str(ROOT / "src/fab")]
    sources = sorted((LVGL / "src").rglob("*.c"))
    sources += [ROOT / "src/assets/fonts/lv_font_montserrat_64.c", ROOT / "src/assets/fonts/lv_font_montserrat_72.c"]
    sources += [ROOT / "src/assets/images/ravenasobi_boot.c"]
    objects = []

    def compile_source(item):
        i, source = item
        target = BUILD / f"lv_{i}.o"
        # Cache unchanged native LVGL objects; a changed config invalidates all.
        stamp = BUILD / "config.stamp"
        old_config = stamp.read_text(encoding="utf-8") if stamp.exists() else ""
        if not target.exists() or source.stat().st_mtime > target.stat().st_mtime or old_config != config:
            run([BIN / "gcc.exe", "-std=c11", *flags, "-c", source, "-o", target])
        return target

    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
        objects = list(pool.map(compile_source, enumerate(sources)))
    (BUILD / "config.stamp").write_text(config, encoding="utf-8")
    archive = BUILD / "lvgl.a"
    response = BUILD / "objects.rsp"
    response.write_text('\n'.join('"' + str(obj).replace('\\', '/') + '"' for obj in objects), encoding="utf-8")
    run([BIN / "ar.exe", "rcs", archive, "@" + str(response)])
    ui_sources = [ROOT / f for f in ("src/fab/fab_model.cpp", "src/fab/fab_catalog.cpp", "src/fab/fab_assets.cpp", "src/fab/fab_records.cpp", "src/fab/fab_app.cpp", "tests/fab/ui_test.cpp")]
    print(run([BIN / "g++.exe", "-std=c++14", "-static", *flags, *ui_sources, archive, "-o", BUILD / "ui_test.exe"]), end="")
    print(run([BUILD / "ui_test.exe"]), end="")
    for image in BUILD.glob("*.ppm"):
        pixels = image.read_bytes().split(b'\n', 3)[3]
        def chunk(kind, payload):
            return struct.pack('>I', len(payload)) + kind + payload + struct.pack('>I', zlib.crc32(kind + payload))
        rows = b''.join(b'\x00' + pixels[y * 1080:(y + 1) * 1080] for y in range(360))
        png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 360, 360, 8, 2, 0, 0, 0))
        png += chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')
        image.with_suffix('.png').write_bytes(png)
    print("Rendered PNG previews:", BUILD)


if __name__ == "__main__":
    main()
