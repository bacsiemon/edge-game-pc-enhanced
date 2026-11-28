#!/usr/bin/env python3
"""Extract and patch the 15 old J2ME levels (level101-level115) for PC EDGE."""

from __future__ import annotations

import argparse
import dataclasses
import pathlib
import struct
import subprocess
import sys
import zipfile

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from tools.build_preview_level import parse_level_bin
from tools.common import DEFAULT_GAME_DIR, to_host_path

DEFAULT_JAR_PATH = pathlib.Path(r"D:\Games\Mods\EDGE mod\java\Edge_J2ME_EN_v114.jar")
DEFAULT_EDGETOOL_PATH = pathlib.Path(r"D:\Games\Mods\EDGE mod\EdgeTool\EdgeTool.exe")
POWERSHELL_X86 = pathlib.Path(r"C:\Windows\SysWOW64\WindowsPowerShell\v1.0\powershell.exe")


@dataclasses.dataclass(frozen=True)
class LevelSpec:
    filename: str
    level_id: int
    expected_name: str
    name_sfx: str
    ranks: tuple[int, int, int, int, int]
    java_music_idx: int
    pc_music_id: int
    java_stem: str


OLD_JAVA_LEVELS: tuple[LevelSpec, ...] = (
    LevelSpec("level101.bin", 101, "1st contact",   "1st_contact",   (8, 12, 20, 35, 60),   5,  1,  "105_test"),
    LevelSpec("level102.bin", 102, "higher",        "higher",        (10, 15, 25, 45, 75),  11, 15, "111_planant"),
    LevelSpec("level103.bin", 103, "playground",    "playground",    (20, 26, 40, 65, 110), 11, 12, "111_planant"),
    LevelSpec("level104.bin", 104, "try again",     "try_again",     (25, 32, 50, 80, 130), 11, 18, "111_planant"),
    LevelSpec("level105.bin", 105, "milky way",     "milky_way",     (24, 30, 48, 75, 125), 10, 1,  "110_oldschool_simon"),
    LevelSpec("level106.bin", 106, "star castle",   "star_castle",   (26, 33, 52, 85, 140), 5,  11, "105_test"),
    LevelSpec("level107.bin", 107, "equalizer",     "equalizer",     (28, 35, 55, 90, 150), 5,  17, "105_test"),
    LevelSpec("level108.bin", 108, "metronome",     "metronome",     (28, 36, 56, 90, 150), 11, 16, "111_planant"),
    LevelSpec("level109.bin", 109, "edge time",     "edge_time",     (10, 15, 25, 45, 75),  3,  2,  "103_essai_2"),
    LevelSpec("level110.bin", 110, "vertex",        "vertex",        (24, 30, 48, 80, 130), 8,  8,  "108_jungle"),
    LevelSpec("level111.bin", 111, "orion",         "orion",         (24, 30, 48, 80, 130), 1,  2,  "101_braintonik"),
    LevelSpec("level112.bin", 112, "edge master",   "edge_master",   (26, 33, 52, 85, 140), 11, 1,  "111_planant"),
    LevelSpec("level113.bin", 113, "sync the wall", "sync_the_wall", (30, 38, 60, 95, 160), 3,  10, "103_essai_2"),
    LevelSpec("level114.bin", 114, "mecanic",       "mecanic",       (24, 30, 50, 80, 135), 9,  17, "109_RetardTonic"),
    LevelSpec("level115.bin", 115, "extra cube",    "extra_cube",    (18, 24, 38, 65, 110), 11, 12, "111_planant"),
)


def patch_level_bytes(raw: bytes, spec: LevelSpec) -> bytes:
    """Patch level_id, rankTimes[5], and tail music bytes while preserving level geometry."""
    buf = bytearray(raw)
    if len(buf) < 22:
        raise ValueError(f"{spec.filename}: unexpected small file ({len(buf)} bytes)")

    name_len = struct.unpack_from("<I", buf, 4)[0]
    actual_name = buf[8 : 8 + name_len].decode("utf-8", errors="replace")
    if actual_name != spec.expected_name:
        raise ValueError(
            f"{spec.filename}: expected name {spec.expected_name!r}, got {actual_name!r}"
        )

    struct.pack_into("<I", buf, 0, spec.level_id)
    struct.pack_into("<5H", buf, 8 + name_len, *spec.ranks)
    buf[-2] = spec.java_music_idx
    buf[-1] = spec.pc_music_id

    patched = bytes(buf)
    info = parse_level_bin(patched)
    if info["remaining"] != 0:
        raise AssertionError(f"{spec.filename}: parse_level_bin remaining={info['remaining']}")
    if info["level_id"] != spec.level_id:
        raise AssertionError(
            f"{spec.filename}: parsed level_id={info['level_id']} != {spec.level_id}"
        )
    return patched


def port_levels(jar_path: pathlib.Path, out_dir: pathlib.Path) -> None:
    if not jar_path.is_file():
        raise FileNotFoundError(f"Source JAR not found: {jar_path}")
    out_dir.mkdir(parents=True, exist_ok=True)

    with zipfile.ZipFile(jar_path, "r") as zf:
        for spec in OLD_JAVA_LEVELS:
            raw = zf.read(spec.filename)
            patched = patch_level_bytes(raw, spec)
            dst = out_dir / spec.filename
            dst.write_bytes(patched)
            info = parse_level_bin(patched)
            print(
                f"[ok] {spec.filename} -> id={info['level_id']} "
                f"name={info['name']!r} {info['size_x']}x{info['size_z']}x{info['height_tiles']} "
                f"theme={info['theme']} music={info['music_id']} "
                f"ranks={list(spec.ranks)} ({len(patched)} B)"
            )


def generate_eso_models(
    levels_dir: pathlib.Path,
    models_dir: pathlib.Path,
    edgetool_path: pathlib.Path,
) -> None:
    """Compile pre-baked PC .eso terrain models for level101-level115 using EdgeTool.exe."""
    if not edgetool_path.is_file():
        raise FileNotFoundError(f"EdgeTool.exe not found: {edgetool_path}")
    if not POWERSHELL_X86.is_file():
        raise FileNotFoundError(f"32-bit PowerShell not found: {POWERSHELL_X86}")

    models_dir.mkdir(parents=True, exist_ok=True)
    lib_dir = edgetool_path.parent / "Resources" / "Libraries"

    def ps_quote(p: pathlib.Path) -> str:
        return "'" + str(p).replace("'", "''") + "'"

    level_names = ",".join(
        "'" + pathlib.Path(spec.filename).stem + "'" for spec in OLD_JAVA_LEVELS
    )
    ps_script = "\n".join([
        "$ErrorActionPreference = 'Stop'",
        "$seen = @{}",
        f"$libDir = {ps_quote(lib_dir)}",
        "[System.AppDomain]::CurrentDomain.add_AssemblyResolve({",
        "    param($s, $e)",
        "    $name = ($e.Name -split ',')[0]",
        "    if ($seen.ContainsKey($name)) { return $null }",
        "    $seen[$name] = $true",
        "    $p = Join-Path $libDir \"$name.dll\"",
        "    if (Test-Path $p) { return [System.Reflection.Assembly]::LoadFrom($p) }",
        "    return $null",
        "})",
        f"[void][System.Reflection.Assembly]::LoadFrom({ps_quote(edgetool_path)})",
        f"$levelsDir = {ps_quote(levels_dir)}",
        f"$modelsDir = {ps_quote(models_dir)}",
        f"foreach ($stem in @({level_names})) {{",
        "    $binPath = Join-Path $levelsDir \"$stem.bin\"",
        "    $lvl = [Mygod.Edge.Tool.Level]::CreateFromCompiled($binPath)",
        "    $gen = New-Object Mygod.Edge.Tool.ModelGenerator($lvl, [byte]$lvl.Theme)",
        "    $dummyEso = Join-Path $modelsDir \"$stem.eso\"",
        "    $outRel = $gen.Generate($dummyEso)",
        "    $hash = [Mygod.Edge.Tool.LibTwoTribes.Util.AssetUtil]::CrcFullName($stem, 'models', $false)",
        "    $esoPath = Join-Path $modelsDir \"$hash.eso\"",
        "    if (-not (Test-Path $esoPath)) { throw \"Expected output missing: $esoPath\" }",
        "    $sz = (Get-Item $esoPath).Length",
        "    Write-Output \"[eso] $stem -> $esoPath ($sz B, rel=$outRel)\"",
        "}",
    ])

    proc = subprocess.run(
        [str(POWERSHELL_X86), "-NoProfile", "-Command", ps_script],
        capture_output=True,
        text=True,
    )
    if proc.stdout:
        print(proc.stdout.rstrip())
    if proc.returncode != 0:
        if proc.stderr:
            print(proc.stderr.rstrip(), file=sys.stderr)
        raise RuntimeError(f"EdgeTool ESO generation failed with exit code {proc.returncode}")


def main() -> int:
    default_game = pathlib.Path(to_host_path(DEFAULT_GAME_DIR))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jar", type=pathlib.Path, default=DEFAULT_JAR_PATH)
    parser.add_argument("--out-dir", type=pathlib.Path, default=default_game / "levels")
    parser.add_argument("--models-dir", type=pathlib.Path, default=default_game / "models")
    parser.add_argument("--edgetool", type=pathlib.Path, default=DEFAULT_EDGETOOL_PATH)
    parser.add_argument("--skip-models", action="store_true")
    args = parser.parse_args()

    port_levels(args.jar, args.out_dir)
    if not args.skip_models:
        generate_eso_models(args.out_dir, args.models_dir, args.edgetool)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
