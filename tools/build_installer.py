"""Build the standalone Windows x64 installer EXE with LZMS-compressed embedded plugin payloads."""
from pathlib import Path
import argparse
import ctypes
import ctypes.wintypes as wt
import hashlib
import math
import shutil
import struct
import subprocess
import zlib

from build import ROOT, detect_vs_generator, environment, locate_cmake, read_plugin_metadata

COMPRESS_ALGORITHM_LZMS = 5

RELEASES = [
    {"year": 2023, "group": "2023"},
    {"year": 2024, "group": "2024"},
    {"year": 2025, "group": "2025"},
    {"year": 2026, "group": "2026-2027"},
]


def built_binary_for_year(year: int) -> Path:
    if year == 2026:
        return ROOT / "build/windows2026/bin/Release/plugins/c4d_marking_menu/c4d_marking_menu.xdl64"
    return ROOT / f"build/windows{year}/sdk/plugins/c4d_marking_menu/c4d_marking_menu.xdl64"


def compress_lzms(data: bytes) -> bytes:
    """Compress bytes using Windows built-in cabinet.dll LZMS compressor."""
    cabinet = ctypes.WinDLL("cabinet.dll", use_last_error=True)

    handle = wt.HANDLE()
    if not cabinet.CreateCompressor(COMPRESS_ALGORITHM_LZMS, None, ctypes.byref(handle)):
        raise OSError(ctypes.get_last_error(), "CreateCompressor(LZMS) failed")

    try:
        src = (ctypes.c_ubyte * len(data)).from_buffer_copy(data)
        out_size = ctypes.c_size_t(0)
        ok = cabinet.Compress(handle, src, len(data), None, 0, ctypes.byref(out_size))
        if not ok:
            err = ctypes.get_last_error()
            ERROR_INSUFFICIENT_BUFFER = 122
            if err != ERROR_INSUFFICIENT_BUFFER:
                raise OSError(err, "Compress size query failed")

        dst = (ctypes.c_ubyte * out_size.value)()
        written = ctypes.c_size_t(0)
        if not cabinet.Compress(handle, src, len(data), dst, out_size.value, ctypes.byref(written)):
            raise OSError(ctypes.get_last_error(), "Compress(LZMS) failed")
        return bytes(dst[: written.value])
    finally:
        cabinet.CloseCompressor(handle)


def pack_payload_blob() -> bytes:
    """Build uncompressed CMMP archive containing all 4 C4D builds + shared res/."""
    entries = []
    for item in RELEASES:
        built = built_binary_for_year(item["year"])
        if not built.is_file():
            raise SystemExit(f"Build the {item['year']} Release plugin first (missing {built}).")
        entries.append((item["group"], "c4d_marking_menu.xdl64", built.read_bytes()))

    res_root = ROOT / "plugins/c4d_marking_menu/res"
    for path in sorted(res_root.rglob("*")):
        if path.is_file():
            rel = "res/" + path.relative_to(res_root).as_posix()
            entries.append(("common", rel, path.read_bytes()))

    chunks = [b"CMMP", struct.pack("<II", 1, len(entries))]
    for group, rel_path, data in entries:
        g_bytes = group.encode("utf-8")
        r_bytes = rel_path.encode("utf-8")
        crc = zlib.crc32(data) & 0xFFFFFFFF
        chunks.append(struct.pack("<HHII", len(g_bytes), len(r_bytes), len(data), crc))
        chunks.append(g_bytes)
        chunks.append(r_bytes)
        chunks.append(data)
    return b"".join(chunks)


def _png_chunk(chunk_type: bytes, data: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + chunk_type + data + struct.pack(">I", crc)


def _render_icon_png(size: int) -> bytes:
    """Render a crisp anti-aliased RGBA PNG of the blue radial marking-menu emblem."""
    cx = (size - 1) * 0.5
    cy = (size - 1) * 0.5
    outer_r = size * 0.46
    ring_r = size * 0.16
    ring_half = max(0.8, size * 0.036)
    tick_r1 = size * 0.24
    tick_r2 = size * 0.36
    tick_half = max(0.75, size * 0.034)

    rows = []
    for y in range(size):
        row = bytearray([0])  # PNG filter type 0
        for x in range(size):
            # 2x2 supersampling for crisp edges.
            acc_r = acc_g = acc_b = acc_a = 0.0
            for sy in (-0.25, 0.25):
                for sx in (-0.25, 0.25):
                    dx = (x + sx) - cx
                    dy = (y + sy) - cy
                    dist = math.hypot(dx, dy)
                    if dist <= outer_r:
                        t = max(0.0, min(1.0, (dx + dy) / (outer_r * 2.0) + 0.5))
                        r = 59.0 * (1.0 - t) + 29.0 * t
                        g = 130.0 * (1.0 - t) + 78.0 * t
                        b = 246.0 * (1.0 - t) + 216.0 * t
                        a = 255.0

                        on_ring = abs(dist - ring_r) <= ring_half
                        on_tick = (
                            (abs(dx) <= tick_half and tick_r1 <= abs(dy) <= tick_r2)
                            or (abs(dy) <= tick_half and tick_r1 <= abs(dx) <= tick_r2)
                        )
                        if on_ring:
                            r, g, b = 255.0, 255.0, 255.0
                        elif on_tick:
                            r, g, b = 224.0, 242.0, 254.0

                        acc_r += r
                        acc_g += g
                        acc_b += b
                        acc_a += a
            if acc_a > 0:
                row.extend((
                    int(round(acc_r / (acc_a / 255.0))),
                    int(round(acc_g / (acc_a / 255.0))),
                    int(round(acc_b / (acc_a / 255.0))),
                    int(round(acc_a / 4.0)),
                ))
            else:
                row.extend((0, 0, 0, 0))
        rows.append(bytes(row))

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    idat = zlib.compress(b"".join(rows), 9)
    return b"\x89PNG\r\n\x1a\n" + _png_chunk(b"IHDR", ihdr) + _png_chunk(b"IDAT", idat) + _png_chunk(b"IEND", b"")


def write_installer_ico(dest: Path):
    """Write a multi-resolution PNG-compressed Windows .ico file (16, 32, 48, 256)."""
    sizes = [16, 32, 48, 256]
    pngs = [_render_icon_png(s) for s in sizes]
    header = struct.pack("<HHH", 0, 1, len(sizes))
    dir_entries = []
    offset = 6 + 16 * len(sizes)
    for s, data in zip(sizes, pngs):
        dim = 0 if s >= 256 else s
        dir_entries.append(struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset))
        offset += len(data)
    dest.write_bytes(header + b"".join(dir_entries) + b"".join(pngs))


def decompress_lzms(data: bytes) -> bytes:
    """Decompress LZMS bytes using Windows built-in cabinet.dll decompressor."""
    cabinet = ctypes.WinDLL("cabinet.dll", use_last_error=True)

    handle = wt.HANDLE()
    if not cabinet.CreateDecompressor(COMPRESS_ALGORITHM_LZMS, None, ctypes.byref(handle)):
        raise OSError(ctypes.get_last_error(), "CreateDecompressor(LZMS) failed")

    try:
        src = (ctypes.c_ubyte * len(data)).from_buffer_copy(data)
        out_size = ctypes.c_size_t(0)
        ok = cabinet.Decompress(handle, src, len(data), None, 0, ctypes.byref(out_size))
        if not ok:
            err = ctypes.get_last_error()
            ERROR_INSUFFICIENT_BUFFER = 122
            if err != ERROR_INSUFFICIENT_BUFFER:
                raise OSError(err, "Decompress size query failed")

        dst = (ctypes.c_ubyte * out_size.value)()
        written = ctypes.c_size_t(0)
        if not cabinet.Decompress(handle, src, len(data), dst, out_size.value, ctypes.byref(written)):
            raise OSError(ctypes.get_last_error(), "Decompress(LZMS) failed")
        return bytes(dst[: written.value])
    finally:
        cabinet.CloseDecompressor(handle)


def _read_pe_resource(exe_path: Path, res_type: int, res_id: int) -> bytes:
    """Read an embedded Win32 PE resource from exe_path without executing it."""
    kernel32 = ctypes.WinDLL("kernel32.dll", use_last_error=True)
    kernel32.LoadLibraryExW.argtypes = [wt.LPCWSTR, wt.HANDLE, wt.DWORD]
    kernel32.LoadLibraryExW.restype = wt.HMODULE
    kernel32.FindResourceW.argtypes = [wt.HMODULE, ctypes.c_void_p, ctypes.c_void_p]
    kernel32.FindResourceW.restype = wt.HRSRC
    kernel32.SizeofResource.argtypes = [wt.HMODULE, wt.HRSRC]
    kernel32.SizeofResource.restype = wt.DWORD
    kernel32.LoadResource.argtypes = [wt.HMODULE, wt.HRSRC]
    kernel32.LoadResource.restype = wt.HGLOBAL
    kernel32.LockResource.argtypes = [wt.HGLOBAL]
    kernel32.LockResource.restype = ctypes.c_void_p
    kernel32.FreeLibrary.argtypes = [wt.HMODULE]
    kernel32.FreeLibrary.restype = wt.BOOL

    LOAD_LIBRARY_AS_DATAFILE = 0x00000002
    mod = kernel32.LoadLibraryExW(str(exe_path), None, LOAD_LIBRARY_AS_DATAFILE)
    if not mod:
        raise OSError(ctypes.get_last_error(), f"LoadLibraryExW failed for {exe_path}")
    try:
        res = kernel32.FindResourceW(mod, ctypes.c_void_p(res_id), ctypes.c_void_p(res_type))
        if not res:
            raise OSError(ctypes.get_last_error(), f"Resource type={res_type} id={res_id} not found")
        size = kernel32.SizeofResource(mod, res)
        hglob = kernel32.LoadResource(mod, res)
        ptr = kernel32.LockResource(hglob)
        if not ptr or size == 0:
            raise RuntimeError(f"Empty resource type={res_type} id={res_id}")
        return ctypes.string_at(ptr, size)
    finally:
        kernel32.FreeLibrary(mod)


def verify_installer_exe(exe_path: Path):
    """Verify embedded UAC manifest and LZMS payload integrity directly from the compiled PE."""
    RT_RCDATA = 10
    RT_MANIFEST = 24
    IDR_PAYLOAD = 201

    manifest_xml = _read_pe_resource(exe_path, RT_MANIFEST, 1).decode("utf-8", errors="strict")
    assert 'level="requireAdministrator"' in manifest_xml, "Embedded manifest must request requireAdministrator"

    comp_payload = _read_pe_resource(exe_path, RT_RCDATA, IDR_PAYLOAD)
    raw = decompress_lzms(comp_payload)
    assert raw[:4] == b"CMMP", "Invalid embedded CMMP payload magic"
    fmt_ver, count = struct.unpack_from("<II", raw, 4)
    assert fmt_ver == 1 and count > 0, f"Unexpected payload header: ver={fmt_ver}, count={count}"

    offset = 12
    extracted = {}
    for _ in range(count):
        g_len, r_len, d_len, expected_crc = struct.unpack_from("<HHII", raw, offset)
        offset += 12
        group = raw[offset : offset + g_len].decode("utf-8")
        offset += g_len
        rel_path = raw[offset : offset + r_len].decode("utf-8")
        offset += r_len
        data = raw[offset : offset + d_len]
        offset += d_len
        actual_crc = zlib.crc32(data) & 0xFFFFFFFF
        assert actual_crc == expected_crc, f"CRC32 mismatch for {group}/{rel_path}"
        assert "LICENSE" not in rel_path.upper(), f"Unexpected LICENSE entry in payload: {rel_path}"
        extracted[(group, rel_path)] = data

    assert ("common", "res/c4d_symbols.h") in extracted, "Missing res/c4d_symbols.h in embedded payload"
    for item in RELEASES:
        year = item["year"]
        group = item["group"]
        key = (group, "c4d_marking_menu.xdl64")
        assert key in extracted, f"Missing embedded binary for {group}"
        expected_hash = hashlib.sha256(built_binary_for_year(year).read_bytes()).hexdigest()
        actual_hash = hashlib.sha256(extracted[key]).hexdigest()
        assert actual_hash == expected_hash, f"SHA256 mismatch for {year}: {actual_hash} != {expected_hash}"


def build_installer(generator: str = "", verify: bool = True) -> Path:
    meta = read_plugin_metadata()
    version = meta["version"]

    stage = ROOT / "build" / "installer"
    stage.mkdir(parents=True, exist_ok=True)

    raw_blob = pack_payload_blob()
    comp_blob = compress_lzms(raw_blob)
    payload_path = stage / "payload.bin"
    payload_path.write_bytes(comp_blob)
    print(
        f"Packed installer payload: {len(raw_blob):,} bytes raw -> {len(comp_blob):,} bytes LZMS "
        f"({len(comp_blob) * 100.0 / len(raw_blob):.1f}%)"
    )

    icon_path = stage / "installer.ico"
    write_installer_ico(icon_path)

    cmake = locate_cmake()
    gen = generator or detect_vs_generator()

    # Configure and build installer EXE.
    configure_cmd = [
        cmake,
        "-S", str(ROOT / "installer"),
        "-B", str(stage),
        "-G", gen,
        "-A", "x64",
        f"-DINSTALLER_PAYLOAD_PATH={payload_path.as_posix()}",
        f"-DINSTALLER_ICON_PATH={icon_path.as_posix()}",
        f"-DVER_STRING={version}",
    ]
    subprocess.run(configure_cmd, cwd=ROOT, env=environment(), check=True)

    build_cmd = [
        cmake,
        "--build", str(stage),
        "--config", "Release",
        "--target", "C4DMarkingMenuSetup",
        "--",
        "/nodeReuse:false",
        "/verbosity:minimal",
        "/nologo",
    ]
    subprocess.run(build_cmd, cwd=ROOT, env=environment(), check=True)

    exe_path = stage / "Release" / "C4D-Marking-Menu-Setup.exe"
    if not exe_path.is_file():
        raise SystemExit(f"Installer build did not produce {exe_path}")

    if verify:
        verify_installer_exe(exe_path)
        print(f"Installer end-to-end verification PASSED: {exe_path} ({exe_path.stat().st_size:,} bytes)")
    return exe_path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--generator", default="")
    parser.add_argument("--no-verify", action="store_true")
    parser.add_argument("--copy-to", default="")
    args = parser.parse_args()

    exe_path = build_installer(generator=args.generator, verify=not args.no_verify)
    if args.copy_to:
        dest = Path(args.copy_to)
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(exe_path, dest)
        print(f"Copied installer to: {dest}")


if __name__ == "__main__":
    main()
