#!/usr/bin/env python3
"""
Deterministic Agent Harness for Wii U 3D Engine C++20.
Reduces token overhead by replacing verbose shell/build/doc reads with compact,
structured summaries.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TEXT_EXTS = {".cpp", ".hpp", ".h", ".c", ".py", ".sh", ".md", ".txt", ".cmake", ".vert", ".frag", ".json", ".lang", ".cfg", ".yml", ".yaml", ".css"}
TEXT_NAMES = {"CMakeLists.txt", "Doxyfile"}


def run_cmd(cmd: list[str], cwd: Path = ROOT) -> tuple[int, str, str]:
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    return proc.returncode, proc.stdout, proc.stderr


def cmd_context(_: argparse.Namespace) -> int:
    _, branch, _ = run_cmd(["git", "rev-parse", "--abbrev-ref", "HEAD"])
    _, log_out, _ = run_cmd(["git", "log", "-n", "5", "--oneline"])
    _, status_out, _ = run_cmd(["git", "status", "--porcelain"])

    modified = 0
    added = 0
    deleted = 0
    untracked = 0
    for line in status_out.splitlines():
        if not line:
            continue
        code = line[:2]
        if code == "??":
            untracked += 1
        elif "D" in code:
            deleted += 1
        elif "A" in code:
            added += 1
        else:
            modified += 1

    print(f"BRANCH: {branch.strip()}")
    print(f"GIT_STATUS: modified={modified} added={added} deleted={deleted} untracked={untracked}")
    print("RECENT_COMMITS:")
    for line in log_out.splitlines():
        print(f"  {line}")

    state_file = ROOT / "docs" / "CURRENT_STATE.md"
    if state_file.exists():
        print("--- CURRENT_STATE.md ---")
        print(state_file.read_text(encoding="utf-8", errors="replace").strip())
    else:
        print("CURRENT_STATE.md: MISSING")
    return 0


def is_text_source(path: Path) -> bool:
    return path.suffix.lower() in TEXT_EXTS or path.name in TEXT_NAMES


def check_crlf(fix: bool) -> list[str]:
    _, diff_out, _ = run_cmd(["git", "diff", "--name-only"])
    _, cached_out, _ = run_cmd(["git", "diff", "--cached", "--name-only"])
    _, untracked_out, _ = run_cmd(["git", "ls-files", "--others", "--exclude-standard"])

    candidates = set()
    for block in (diff_out, cached_out, untracked_out):
        for rel in block.splitlines():
            rel = rel.strip()
            if rel:
                candidates.add(rel)

    # Also always audit .agents/, .github/, scripts/, docs/ and root config files
    for extra_dir in (ROOT / ".agents", ROOT / ".github", ROOT / "scripts", ROOT / "docs"):
        if extra_dir.exists():
            for p in extra_dir.rglob("*"):
                if p.is_file() and is_text_source(p):
                    candidates.add(str(p.relative_to(ROOT)).replace("\\", "/"))
    for extra_file in ("mkdocs.yml", "Doxyfile", "AGENTS.md", "README.md", "CONTRIBUTING.md"):
        if (ROOT / extra_file).is_file():
            candidates.add(extra_file)

    crlf_files: list[str] = []
    for rel in sorted(candidates):
        p = ROOT / rel
        if not p.is_file() or not is_text_source(p):
            continue
        data = p.read_bytes()
        if b"\r\n" in data:
            if fix:
                p.write_bytes(data.replace(b"\r\n", b"\n"))
            else:
                crlf_files.append(rel)
    return crlf_files


def check_core_leaks() -> list[str]:
    core_dir = ROOT / "include" / "Core"
    leaks: list[str] = []
    pattern = re.compile(r'#\s*include\s*[<"](?:gx2|gx2r|SDL2|GL)/|#\s*include\s*[<"](?:windows|winsock2)\.h[>"]')
    if not core_dir.exists():
        return leaks
    for p in core_dir.rglob("*.hpp"):
        text = p.read_text(encoding="utf-8", errors="replace")
        for idx, line in enumerate(text.splitlines(), start=1):
            if pattern.search(line):
                leaks.append(f"{p.relative_to(ROOT)}:{idx}: {line.strip()}")
    return leaks


def check_gl_invariants() -> list[str]:
    issues: list[str] = []
    inc_dir = ROOT / "include"
    hdr_leak_pat = re.compile(r'#\s*include\s*[<"](?:windows\.h|winsock2\.h|GL/)')
    if inc_dir.exists():
        for p in inc_dir.rglob("*"):
            if not p.is_file() or p.suffix.lower() not in {".hpp", ".h"}:
                continue
            text = p.read_text(encoding="utf-8", errors="replace")
            for idx, line in enumerate(text.splitlines(), start=1):
                if hdr_leak_pat.search(line):
                    issues.append(f"{p.relative_to(ROOT)}:{idx}: public header leaks OS/GL include '{line.strip()}'")

    fwd_gl = ROOT / "src" / "Graphics" / "GL" / "ForwardRendererGL.cpp"
    if fwd_gl.exists():
        ftext = fwd_gl.read_text(encoding="utf-8", errors="replace")
        for sym in ("GL_TEXTURE2_VAL", "GL_TEXTURE1_VAL", "GL_TEXTURE0_VAL"):
            if sym not in ftext:
                issues.append(f"src/Graphics/GL/ForwardRendererGL.cpp: missing texture unit cleanup '{sym}'")

    for fbo_file in (
        "src/Graphics/GL/RenderTargetGL.cpp",
        "src/Graphics/GL/ShadowMapRendererGL.cpp",
        "src/Graphics/GL/RHIFullscreenShaderGL.cpp",
    ):
        p = ROOT / fbo_file
        if p.exists():
            text = p.read_text(encoding="utf-8", errors="replace")
            if "GL_VIEWPORT_VAL" not in text:
                issues.append(f"{fbo_file}: missing GL_VIEWPORT_VAL save/restore guard for 16:9 letterbox")

    post_gl = ROOT / "src" / "Graphics" / "GL" / "PostProcessHDRGL.cpp"
    if post_gl.exists():
        ptext = post_gl.read_text(encoding="utf-8", errors="replace")
        if "GL_VIEWPORT_VAL" not in ptext and "m_hdrRT.EndPass(" not in ptext:
            issues.append("src/Graphics/GL/PostProcessHDRGL.cpp: missing viewport restore (GL_VIEWPORT_VAL or m_hdrRT.EndPass)")

    if fwd_gl.exists() and "(shadingMode == 6u) ? false : mat.backfaceCull" not in ftext:
        issues.append("src/Graphics/GL/ForwardRendererGL.cpp: skybox mode 6u must disable backface culling")

    if fwd_gl.exists():
        inv_count = ftext.count("invariant gl_Position;")
        if inv_count < 3:
            issues.append(f"src/Graphics/GL/ForwardRendererGL.cpp: expected >=3 'invariant gl_Position;' qualifiers (found {inv_count})")
        depth_vs_match = re.search(r'kDepthVS\s*=\s*R"\((.*?)\)"', ftext, re.DOTALL)
        if not depth_vs_match or "uModel" not in depth_vs_match.group(1) or "uViewProj" not in depth_vs_match.group(1):
            issues.append("src/Graphics/GL/ForwardRendererGL.cpp: kDepthVS must match kMeshVS uModel/uViewProj order for Z-prepass invariance")

    water_qa_cpp = ROOT / "src" / "Scene" / "SceneQA_EnvironmentWater.cpp"
    if water_qa_cpp.exists():
        wtext = water_qa_cpp.read_text(encoding="utf-8", errors="replace")
        if "skyMat.backfaceCull = false;" not in wtext:
            issues.append("src/Scene/SceneQA_EnvironmentWater.cpp: skyMat must set backfaceCull = false for OpenGL 3.3")
    return issues


def check_win_dlls() -> tuple[str, list[str]]:
    exe = ROOT / "build-win" / "wiiu_demos.exe"
    if not exe.exists():
        return "SKIP (no build-win/wiiu_demos.exe)", []

    objdump_bin: str | None = None
    win_bin = find_win_toolchain_bin()
    if win_bin and (win_bin / "objdump.exe").exists():
        objdump_bin = str(win_bin / "objdump.exe")
    else:
        found = shutil.which("objdump")
        if found:
            objdump_bin = found

    if not objdump_bin:
        return "SKIP (objdump not found)", []

    code, out, _ = run_cmd([objdump_bin, "-p", str(exe)])
    if code != 0:
        return "ERROR (objdump failed)", ["objdump failed"]

    allowed_exact = {
        "kernel32.dll",
        "user32.dll",
        "gdi32.dll",
        "opengl32.dll",
        "winmm.dll",
        "ws2_32.dll",
        "advapi32.dll",
        "shell32.dll",
        "ntdll.dll",
        "ucrtbase.dll",
    }
    allowed_prefixes = ("api-ms-win-crt-", "xinput")

    unexpected: list[str] = []
    for line in out.splitlines():
        m = re.search(r"DLL Name:\s*(\S+)", line, re.IGNORECASE)
        if not m:
            continue
        dll = m.group(1).strip()
        low = dll.lower()
        if low in allowed_exact or low.startswith(allowed_prefixes):
            continue
        unexpected.append(dll)

    return ("PASS" if not unexpected else "FAIL"), unexpected


def check_sdl_symbols() -> tuple[str, int]:
    elf = ROOT / "build" / "wiiu_demos.elf"
    if not elf.exists():
        return "SKIP (no build/wiiu_demos.elf)", 0

    nm_candidates = [
        shutil.which("powerpc-eabi-nm"),
        r"C:\devkitPro\devkitPPC\bin\powerpc-eabi-nm.exe",
    ]
    nm_bin = None
    for cand in nm_candidates:
        if cand and Path(cand).exists():
            nm_bin = cand
            break

    if not nm_bin:
        return "SKIP (powerpc-eabi-nm not found)", 0

    code, out, _ = run_cmd([nm_bin, str(elf)])
    if code != 0:
        return "ERROR (nm failed)", -1

    sdl_syms = [line for line in out.splitlines() if " SDL_" in line or "\tSDL_" in line]
    return ("PASS" if not sdl_syms else "FAIL"), len(sdl_syms)


def check_localization_parity() -> tuple[int, list[str]]:
    lang_dir = ROOT / "assets" / "lang"
    manifest = lang_dir / "languages.cfg"
    issues: list[str] = []
    if not manifest.exists():
        return 0, ["assets/lang/languages.cfg missing"]

    lang_files: list[tuple[str, Path]] = []
    for raw in manifest.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if not line or line.startswith(("#", ";")):
            continue
        parts = [p.strip() for p in line.split("|")]
        if len(parts) != 3:
            issues.append(f"languages.cfg: invalid entry '{line}'")
            continue
        code, _, vfs_path = parts
        rel = vfs_path.removeprefix("content:/")
        lang_files.append((code, ROOT / "assets" / rel))

    if len(lang_files) < 2:
        issues.append(f"languages.cfg: expected >= 2 languages, found {len(lang_files)}")

    fmt_re = re.compile(r"%(?:%|[-+0 #]*\d*(?:\.\d+)?(?:zu|llu|ld|lu|[sdifuxX]))")
    catalogs: dict[str, dict[str, str]] = {}
    for code, path in lang_files:
        if not path.exists():
            issues.append(f"{code}: missing file {path.relative_to(ROOT)}")
            continue
        entries: dict[str, str] = {}
        for idx, raw in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), start=1):
            line = raw.strip()
            if not line or line.startswith(("#", ";")):
                continue
            if "=" not in line:
                issues.append(f"{path.name}:{idx}: missing '='")
                continue
            k, v = line.split("=", 1)
            k = k.strip()
            if not k:
                issues.append(f"{path.name}:{idx}: empty key")
                continue
            if k in entries:
                issues.append(f"{path.name}:{idx}: duplicate key '{k}'")
            entries[k] = v
            if any(ord(ch) > 127 for ch in v):
                issues.append(f"{path.name}:{idx}: non-ASCII char in '{k}' (Render2D 5x7 requires ASCII)")
        catalogs[code] = entries
        if len(entries) > 768:
            issues.append(f"{path.name}: {len(entries)} keys exceed LocalizationTable max load (768)")
        val_bytes = sum(len(v) + 1 for v in entries.values())
        if val_bytes > 32768:
            issues.append(f"{path.name}: {val_bytes} value bytes exceed TEXT_BUFFER_CAPACITY (32768)")

    if "es" in catalogs:
        base_entries = catalogs["es"]
        base_keys = set(base_entries.keys())
        for code, entries in catalogs.items():
            if code == "es":
                continue
            keys = set(entries.keys())
            missing = sorted(base_keys - keys)
            extra = sorted(keys - base_keys)
            for mk in missing[:10]:
                issues.append(f"{code}.lang missing key '{mk}' present in es.lang")
            for ek in extra[:10]:
                issues.append(f"{code}.lang has extra key '{ek}' not in es.lang")
            for common_key in sorted(base_keys & keys):
                base_fmts = [m for m in fmt_re.findall(base_entries[common_key]) if m != "%%"]
                lang_fmts = [m for m in fmt_re.findall(entries[common_key]) if m != "%%"]
                if base_fmts != lang_fmts:
                    issues.append(f"{code}.lang key '{common_key}': printf specs {lang_fmts} != es.lang {base_fmts}")
    return len(catalogs), issues


def report_binaries() -> None:
    for rel in ("build/wiiu_demos.rpx", "build/wiiu_demos.wuhb", "build-win/wiiu_demos.exe"):
        p = ROOT / rel
        if p.exists():
            size = p.stat().st_size
            print(f"BINARY {rel}: {size:,} B ({size / (1024 * 1024):.2f} MB)")
        else:
            print(f"BINARY {rel}: MISSING")


def check_zero_sdl_source_refs() -> list[str]:
    hits: list[str] = []
    pattern = re.compile(r"#\s*include\s*[<\"][^>\"]*SDL|\bSDL_[A-Za-z0-9_]+")
    for scan_dir in (ROOT / "include", ROOT / "src"):
        if not scan_dir.exists():
            continue
        for p in scan_dir.rglob("*"):
            if not p.is_file() or p.suffix.lower() not in {".hpp", ".h", ".cpp", ".c"}:
                continue
            text = p.read_text(encoding="utf-8", errors="replace")
            for idx, line in enumerate(text.splitlines(), start=1):
                if pattern.search(line):
                    hits.append(f"{p.relative_to(ROOT)}:{idx}: {line.strip()}")
    return hits


def check_gx2_invariants() -> list[str]:
    issues: list[str] = []
    win_cpp = ROOT / "src" / "Platform" / "WiiU" / "WindowWiiU.cpp"
    if not win_cpp.exists():
        win_cpp = ROOT / "src" / "Core" / "Window.cpp"
    if win_cpp.exists():
        text = win_cpp.read_text(encoding="utf-8", errors="replace")
        for sym in ("GX2SetColorBuffer", "GX2SetDepthBuffer", "GX2ClearDepthStencilEx", "GX2InitDepthBufferRegs"):
            if sym not in text:
                issues.append(f"{win_cpp.relative_to(ROOT)}: missing required GX2 invariant '{sym}'")
        idx_regs = text.find("GX2InitDepthBufferRegs")
        idx_hiz = text.find("GX2InitDepthBufferHiZEnable")
        if idx_regs != -1 and idx_hiz != -1 and idx_hiz < idx_regs:
            issues.append(f"{win_cpp.relative_to(ROOT)}: GX2InitDepthBufferHiZEnable must appear AFTER GX2InitDepthBufferRegs")

    shadow_cpp = ROOT / "src" / "Graphics" / "ShadowMapRendererGX2.cpp"
    if shadow_cpp.exists():
        stext = shadow_cpp.read_text(encoding="utf-8", errors="replace")
        if "GX2SetPixelShader(nullptr)" in stext:
            issues.append("src/Graphics/ShadowMapRendererGX2.cpp: GX2SetPixelShader(nullptr) crashes Cemu 2.6 HLE (0xc0000005)")

    fwd_cpp = ROOT / "src" / "Graphics" / "ForwardRendererGX2.cpp"
    if fwd_cpp.exists():
        ftext = fwd_cpp.read_text(encoding="utf-8", errors="replace")
        for sym in ("m_meshNoMipSampler", "BindMeshTextureAndSampler"):
            if sym not in ftext:
                issues.append(f"src/Graphics/ForwardRendererGX2.cpp: missing single-mip sampler guard '{sym}'")
        if "GX2SetPixelShader(nullptr)" in ftext:
            issues.append("src/Graphics/ForwardRendererGX2.cpp: GX2SetPixelShader(nullptr) crashes Cemu 2.6 HLE (0xc0000005)")

    for scan_dir in (ROOT / "src" / "Scene", ROOT / "src" / "Graphics"):
        if scan_dir.exists():
            for p in scan_dir.rglob("*.cpp"):
                text = p.read_text(encoding="utf-8", errors="replace")
                if ("GX2DrawDone()" in text and
                    "HasForeground" not in text and
                    "ProcUIInForeground" not in text and
                    "WaitForGpuIdleSafe" not in text):
                    issues.append(f"{p.relative_to(ROOT)}: unguarded GX2DrawDone() without foreground check")

    # CafeGLSL VS<->PS varying linkage contract: if pbr_mesh_gx2.vert omits layout(location) on out,
    # paired PBR/water fragment shaders must also omit layout(location) on in so SPI_PS_INPUT_CNTL links by name.
    pbr_vs = ROOT / "assets" / "shaders" / "pbr_mesh_gx2.vert"
    if pbr_vs.exists():
        vs_text = pbr_vs.read_text(encoding="utf-8", errors="replace")
        vs_has_loc_out = bool(re.search(r"layout\s*\(\s*location\s*=\s*\d+\s*\)\s*out\b", vs_text))
        loc_in_pat = re.compile(r"layout\s*\(\s*location\s*=\s*\d+\s*\)\s*in\b")
        for vs_name, frags in (
            ("pbr_mesh_gx2.vert", (
                "pbr_template_gx2.frag",
                "pbr_mesh_gx2.frag",
                "pbr_lite_gx2.frag",
                "pbr_shadow_gx2.frag",
                "water_glass_gx2.frag",
                "hdr_fog_gx2.frag",
                "npr_proc_gx2.frag",
                "soft_particle_gx2.frag",
            )),
            ("pbr_shadow_csm_gx2.vert", ("pbr_template_gx2.frag",)),
            ("pbr_lightmap_gx2.vert", ("pbr_lightmap_gx2.frag",)),
            ("skydome_atmo_gx2.vert", ("skydome_atmo_gx2.frag",)),
            ("morph_pbr_gx2.vert", ("morph_pbr_gx2.frag",)),
            ("decal_gx2.vert", ("decal_gx2.frag",)),
            ("pbr_clustered_gx2.vert", ("pbr_clustered_gx2.frag",)),
            ("object_id_gx2.vert", ("object_id_gx2.frag",)),
            ("ui2d_gx2.vert", ("ui2d_gx2.frag", "ui2d_sdf_gx2.frag")),
            ("postprocess_hdr_gx2.vert", (
                "postprocess_hdr_gx2.frag",
                "postprocess_dof_gx2.frag",
                "postprocess_mblur_gx2.frag",
                "postprocess_godrays_gx2.frag",
                "postprocess_sobel_gx2.frag",
            )),
        ):
            vp = ROOT / "assets" / "shaders" / vs_name
            if not vp.exists():
                continue
            v_loc = bool(re.search(r"layout\s*\(\s*location\s*=\s*\d+\s*\)\s*out\b", vp.read_text(encoding="utf-8", errors="replace")))
            for frag_name in frags:
                fp = ROOT / "assets" / "shaders" / frag_name
                if not fp.exists():
                    continue
                ftext = fp.read_text(encoding="utf-8", errors="replace")
                fs_has_loc_in = bool(loc_in_pat.search(ftext))
                if fs_has_loc_in != v_loc:
                    issues.append(
                        f"assets/shaders/{frag_name}: varying layout(location) mismatch with {vs_name} "
                        f"(VS={v_loc}, PS={fs_has_loc_in}) — corrupts SPI_PS_INPUT_CNTL in CafeGLSL"
                    )
    return issues


def check_cooked_wmesh() -> tuple[int, list[str]]:
    issues: list[str] = []
    models_dir = ROOT / "assets" / "models"
    if not models_dir.exists():
        return 0, issues

    wmesh_files = sorted(models_dir.glob("*.wmesh"))
    for p in wmesh_files:
        rel = p.relative_to(ROOT)
        data = p.read_bytes()
        if len(data) < 96:
            issues.append(f"{rel}: file smaller than 96B MeshHeader ({len(data)} B)")
            continue
        magic, ver, _flags, vcnt, icnt, stride, ifmt, voff, vsz, ioff, isz = struct.unpack(">IHHIIIIIIII", data[:40])
        if magic != 0x574D5348:
            issues.append(f"{rel}: invalid magic 0x{magic:08X} (expected Big-Endian 0x574D5348)")
            continue
        if ver not in (1, 2):
            issues.append(f"{rel}: unsupported version {ver} (expected 1 or 2)")
            continue
        if (ver == 1 and stride not in (48, 80)) or (ver == 2 and stride != 24):
            issues.append(f"{rel}: unexpected vertexStride {stride} for v{ver}")
            continue
        if ifmt not in (0, 1):
            issues.append(f"{rel}: invalid indexFormat {ifmt} (expected 0=U16 or 1=U32)")
            continue
        if voff < 96 or ioff < 96 or (voff % 256) != 0 or (ioff % 32) != 0:
            issues.append(f"{rel}: misaligned offsets voff={voff} (256B), ioff={ioff} (32B)")
            continue
        if voff + vsz > len(data) or ioff + isz > len(data):
            issues.append(f"{rel}: buffer bounds overflow (vbo/ibo exceeds {len(data)} B)")
            continue
        if vsz != vcnt * stride:
            issues.append(f"{rel}: vboSize {vsz} != vertexCount*stride ({vcnt * stride})")
            continue
        idx_elem = 4 if ifmt == 1 else 2
        if isz < icnt * idx_elem:
            issues.append(f"{rel}: iboSize {isz} < indexCount*{idx_elem} ({icnt * idx_elem})")
            continue

        if icnt > 0 and vcnt > 0:
            idx_fmt_char = "I" if ifmt == 1 else "H"
            idxs = struct.unpack(">" + idx_fmt_char * icnt, data[ioff:ioff + icnt * idx_elem])
            if max(idxs) >= vcnt:
                issues.append(f"{rel}: IBO index {max(idxs)} >= vertexCount ({vcnt})")
                continue

        if stride == 80:
            for vi in range(vcnt):
                base = voff + vi * 80
                bi = struct.unpack("4B", data[base + 48:base + 52])
                bw = struct.unpack(">4f", data[base + 52:base + 68])
                if any(b >= 24 for b in bi):
                    issues.append(f"{rel}: vertex {vi} boneIndex >= 24 ({bi})")
                    break
                if any(math.isnan(w) or math.isinf(w) for w in bw):
                    issues.append(f"{rel}: vertex {vi} NaN/Inf boneWeight ({bw})")
                    break

    return len(wmesh_files), issues


def check_wtex_mipmap_integrity() -> tuple[int, list[str]]:
    issues: list[str] = []
    models_dir = ROOT / "assets" / "models"
    if not models_dir.exists():
        return 0, issues

    wtex_files = sorted(models_dir.rglob("*.wtex"))
    zero8 = b"\x00" * 8
    for p in wtex_files:
        rel = p.relative_to(ROOT)
        data = p.read_bytes()
        if len(data) < 16:
            issues.append(f"{rel}: file smaller than 16B WTEX header ({len(data)} B)")
            continue
        magic, width, height, packed_mf = struct.unpack(">4I", data[:16])
        if magic != 0x57544558:
            issues.append(f"{rel}: invalid magic 0x{magic:08X} (expected 0x57544558)")
            continue
        fmt_code = (packed_mf >> 16) & 0xFFFF
        mip_count = packed_mf & 0xFFFF
        if width == 0 or width > 2048 or height == 0 or height > 2048:
            issues.append(f"{rel}: invalid dimensions {width}x{height}")
            continue
        if fmt_code > 4 or mip_count < 1:
            issues.append(f"{rel}: invalid fmtCode={fmt_code} or mipCount={mip_count}")
            continue

        eff_fmt = 1 if fmt_code == 0 else fmt_code
        is_bc = eff_fmt in (2, 3, 4)
        blk_bytes = 8 if eff_fmt == 2 else (16 if eff_fmt in (3, 4) else 4)

        cursor = 16
        mw, mh = width, height
        levels: list[tuple[int, int, int, int, int]] = []
        truncated = False
        for m in range(mip_count):
            bw = ((mw + 3) >> 2) if is_bc else mw
            bh = ((mh + 3) >> 2) if is_bc else mh
            lvl_bytes = bw * bh * blk_bytes
            if cursor + lvl_bytes > len(data):
                issues.append(f"{rel}: truncated mip {m} ({mw}x{mh}, needs {cursor + lvl_bytes} B, has {len(data)} B)")
                truncated = True
                break
            levels.append((m, mw, mh, cursor, lvl_bytes))
            cursor += lvl_bytes
            if mw == 1 and mh == 1:
                break
            mw = max(1, mw >> 1)
            mh = max(1, mh >> 1)
        if truncated or not levels:
            continue
        if len(levels) != mip_count:
            issues.append(f"{rel}: declared mipCount={mip_count} exceeds max chain length {len(levels)}")
            continue

        if eff_fmt in (2, 3) and len(levels) > 1:
            mv = memoryview(data)
            color_off = 0 if eff_fmt == 2 else 8
            step = blk_bytes
            _m0, _w0, _h0, off0, sz0 = levels[0]
            tot0 = sz0 // step
            nz0 = sum(
                1 for pos in range(off0, off0 + sz0, step)
                if mv[pos + color_off:pos + color_off + 8] != zero8
            )
            frac0 = (nz0 / tot0) if tot0 > 0 else 0.0

            if eff_fmt == 3 and frac0 >= 0.5 and tot0 > 0:
                zero_alpha0 = sum(
                    1 for pos in range(off0, off0 + sz0, step)
                    if mv[pos] == 0 and mv[pos + 1] == 0
                )
                if (zero_alpha0 / tot0) > 0.90:
                    issues.append(f"{rel}: BC3 mip 0 has {100.0 * zero_alpha0 / tot0:.1f}% zeroed alpha blocks")

            if frac0 >= 0.5:
                for m, mw_l, mh_l, off_l, sz_l in levels[1:]:
                    if mw_l < 8 or mh_l < 8:
                        continue
                    tot_l = sz_l // step
                    nz_l = sum(
                        1 for pos in range(off_l, off_l + sz_l, step)
                        if mv[pos + color_off:pos + color_off + 8] != zero8
                    )
                    frac_l = (nz_l / tot_l) if tot_l > 0 else 0.0
                    if frac_l < 0.20:
                        issues.append(
                            f"{rel}: corrupt/zeroed mip {m} ({mw_l}x{mh_l}, color={100.0 * frac_l:.1f}% vs mip0={100.0 * frac0:.1f}%)"
                        )
                        break
                    if eff_fmt == 3 and frac_l >= 0.5 and tot_l > 0:
                        zero_alpha_l = sum(
                            1 for pos in range(off_l, off_l + sz_l, step)
                            if mv[pos] == 0 and mv[pos + 1] == 0
                        )
                        if (zero_alpha_l / tot_l) > 0.90:
                            issues.append(f"{rel}: BC3 mip {m} has {100.0 * zero_alpha_l / tot_l:.1f}% zeroed alpha blocks")
                            break

    return len(wtex_files), issues


def parse_gsh_metrics(path: Path) -> tuple[int, int | None, int | None, int]:
    """Parse GFD/GX2 header blocks to extract (file_size, vs_gprs, ps_gprs, ps_prog_bytes)."""
    data = path.read_bytes()
    if len(data) < 32 or data[:4] != b"Gfx2":
        return len(data), None, None, 0
    off = struct.unpack(">I", data[4:8])[0]
    vs_gprs: int | None = None
    ps_gprs: int | None = None
    ps_prog = 0
    while off + 32 <= len(data):
        magic, hsz, _maj, _minv, btype, bsz, _bidx, _resv = struct.unpack(">4sIIIIIII", data[off:off + 32])
        if magic != b"BLK{" or hsz < 32:
            break
        body_start = off + hsz
        body_end = body_start + bsz
        if body_end > len(data):
            break
        if btype == 3 and bsz >= 4:  # GX2_BLOCK_TYPE_VERTEX_SHADER_HEADER
            vs_gprs = struct.unpack(">I", data[body_start:body_start + 4])[0] & 0xFF
        elif btype == 6 and bsz >= 4:  # GX2_BLOCK_TYPE_PIXEL_SHADER_HEADER
            ps_gprs = struct.unpack(">I", data[body_start:body_start + 4])[0] & 0xFF
        elif btype == 7:  # GX2_BLOCK_TYPE_PIXEL_SHADER_PROGRAM
            ps_prog = bsz
        off = body_end
    return len(data), vs_gprs, ps_gprs, ps_prog


def check_shader_budgets() -> tuple[int, list[str]]:
    shader_dir = ROOT / "assets" / "shaders"
    manifest_path = shader_dir / "shader_budgets.json"
    if not manifest_path.exists():
        return 0, ["assets/shaders/shader_budgets.json: missing shader budget manifest"]

    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except Exception as exc:
        return 0, [f"assets/shaders/shader_budgets.json: invalid JSON ({exc})"]

    default_max_bytes = int(manifest.get("default_max_bytes", 16384))
    default_max_ps_gprs = int(manifest.get("default_max_ps_gprs", 24))
    overrides = manifest.get("shaders", {})

    gsh_files = sorted(shader_dir.glob("*.gsh"))
    seen_names: set[str] = set()
    issues: list[str] = []

    for gsh in gsh_files:
        name = gsh.name
        seen_names.add(name)
        size, _vs_gprs, ps_gprs, _ps_prog = parse_gsh_metrics(gsh)
        rule = overrides.get(name, {})
        max_bytes = int(rule.get("max_bytes", default_max_bytes))
        max_ps_gprs = int(rule.get("max_ps_gprs", default_max_ps_gprs))

        if size > max_bytes:
            issues.append(f"{name}: size {size} B > budget {max_bytes} B")
        if ps_gprs is not None and ps_gprs > max_ps_gprs:
            issues.append(f"{name}: PS_GPR {ps_gprs} > budget {max_ps_gprs}")

    for listed_name in sorted(overrides.keys()):
        if listed_name not in seen_names:
            issues.append(f"{listed_name}: listed in shader_budgets.json but missing on disk")

    return len(gsh_files), issues


def _check_no_hot_allocs(path: Path, label: str, forbid_mutex: bool = False) -> list[str]:
    issues: list[str] = []
    txt = path.read_text(encoding="utf-8", errors="replace")
    forbidden = ["new ", "malloc(", "std::vector"]
    if forbid_mutex:
        forbidden.append("std::mutex")
    for pat in forbidden:
        if pat in txt:
            issues.append(f"{label}: forbidden pattern '{pat.strip()}'")
    if re.search(r"\bstd::string\b", txt):
        issues.append(f"{label}: forbidden pattern 'std::string'")
    return issues


def check_debug_tools_guards() -> list[str]:
    issues: list[str] = []
    cap_cpp = ROOT / "src" / "Framework" / "Debug" / "ScreenshotCaptureGX2.cpp"
    cap_hpp = ROOT / "include" / "Framework" / "Debug" / "ScreenshotCapture.hpp"
    con_cpp = ROOT / "src" / "Framework" / "Debug" / "DebugConsole.cpp"
    for p in (cap_cpp, cap_hpp, con_cpp):
        if not p.exists():
            issues.append(f"{p.relative_to(ROOT)}: missing file")
            return issues
    sc_txt = cap_cpp.read_text(encoding="utf-8", errors="replace")
    for req in ("HasForeground", "IsExitingProcUI", "GX2DrawDone", "DCInvalidateRange"):
        if req not in sc_txt:
            issues.append(f"ScreenshotCaptureGX2.cpp: missing '{req}'")
    if "TGA_HEADER_BYTES = 18" not in cap_hpp.read_text(encoding="utf-8", errors="replace"):
        issues.append("ScreenshotCapture.hpp: missing 'TGA_HEADER_BYTES = 18'")
    issues.extend(_check_no_hot_allocs(con_cpp, "DebugConsole.cpp"))
    return issues


def check_world_chunk_guards() -> list[str]:
    issues: list[str] = []
    wc_hpp = ROOT / "include" / "Core" / "ECS" / "WorldChunkManager.hpp"
    wc_cpp = ROOT / "src" / "Core" / "ECS" / "WorldChunkManager.cpp"
    if not wc_hpp.exists() or not wc_cpp.exists():
        issues.append("WorldChunkManager.{hpp,cpp}: missing file(s)")
        return issues
    htext = wc_hpp.read_text(encoding="utf-8", errors="replace")
    ctext = wc_cpp.read_text(encoding="utf-8", errors="replace")
    for req in ("sizeof(WorldChunkHeader) == 256", "WCHUNK_ALIGNMENT = 256"):
        if req not in htext:
            issues.append(f"WorldChunkManager.hpp: missing '{req}'")
    for req in ("ReadFileAsync", "FreeAlignedBuffer", "ReleaseRequest"):
        if req not in ctext:
            issues.append(f"WorldChunkManager.cpp: missing '{req}'")
    issues.extend(_check_no_hot_allocs(wc_cpp, "WorldChunkManager.cpp"))
    return issues


def check_simd_containers_guards() -> list[str]:
    issues: list[str] = []
    simd_hpp = ROOT / "include" / "Core" / "Math" / "SimdMath.hpp"
    if not simd_hpp.exists():
        issues.append("include/Core/Math/SimdMath.hpp: missing file")
    else:
        stext = simd_hpp.read_text(encoding="utf-8", errors="replace")
        for req in ("NELEO_SIMD_PAIRED_SINGLES", "psq_l", "ps_madd", "ps_rsqrte"):
            if req not in stext:
                issues.append(f"SimdMath.hpp: missing '{req}'")
        issues.extend(_check_no_hot_allocs(simd_hpp, "SimdMath.hpp"))

    for cname in ("FixedVector.hpp", "RingBuffer.hpp", "FlatHashMap.hpp"):
        cp = ROOT / "include" / "Core" / "Containers" / cname
        if not cp.exists():
            issues.append(f"include/Core/Containers/{cname}: missing file")
            continue
        ctxt = cp.read_text(encoding="utf-8", errors="replace")
        if "Alignment = 32" not in ctxt or "alignas(Alignment)" not in ctxt:
            issues.append(f"{cname}: missing Alignment = 32 / alignas(Alignment)")
        issues.extend(_check_no_hot_allocs(cp, cname))
    return issues


def check_animation_4th_ed_guards() -> list[str]:
    issues: list[str] = []
    clip_hpp = ROOT / "include" / "Graphics" / "Animation" / "AnimationClip.hpp"
    anim_hpp = ROOT / "include" / "Core" / "ECS" / "Components" / "AnimatorComponent.hpp"
    anim_cpp = ROOT / "src" / "Core" / "ECS" / "Systems" / "AnimationSystem.cpp"
    for p in (clip_hpp, anim_hpp, anim_cpp):
        if not p.exists():
            issues.append(f"{p.relative_to(ROOT)}: missing file")
            return issues
    ctext = clip_hpp.read_text(encoding="utf-8", errors="replace")
    for req in ("CompressedAnimationClip", "PackSmallestThreeQuat", "sizeof(CompressedJointKeyframe) == 20"):
        if req not in ctext:
            issues.append(f"AnimationClip.hpp: missing '{req}'")
    atext = anim_hpp.read_text(encoding="utf-8", errors="replace")
    for req in ("BlendSpace2D", "AnimationStateMachine", "MAX_STATES = 16"):
        if req not in atext:
            issues.append(f"AnimatorComponent.hpp: missing '{req}'")
    stext = anim_cpp.read_text(encoding="utf-8", errors="replace")
    for req in ("stateMachine", "blendSpace2D"):
        if req not in stext:
            issues.append(f"AnimationSystem.cpp: missing '{req}'")
    issues.extend(_check_no_hot_allocs(anim_cpp, "AnimationSystem.cpp"))
    return issues


def check_phase3_motion_ecs_guards() -> list[str]:
    issues: list[str] = []
    mm_hpp = ROOT / "include" / "Core" / "ECS" / "Components" / "MotionMatchingComponent.hpp"
    mm_cpp = ROOT / "src" / "Core" / "ECS" / "Systems" / "MotionMatchingSystem.cpp"
    sched_hpp = ROOT / "include" / "Core" / "ECS" / "ECSConcurrentScheduler.hpp"
    sched_cpp = ROOT / "src" / "Core" / "ECS" / "ECSConcurrentScheduler.cpp"
    for p in (mm_hpp, mm_cpp, sched_hpp, sched_cpp):
        if not p.exists():
            issues.append(f"{p.relative_to(ROOT)}: missing file")
            return issues
    mht = mm_hpp.read_text(encoding="utf-8", errors="replace")
    for req in ("sizeof(MotionFeatureVector) == 64", "alignof(MotionFeatureVector) == 32", "SimdVec4"):
        if req not in mht:
            issues.append(f"MotionMatchingComponent.hpp: missing '{req}'")
    if "std::isfinite(dt)" not in mm_cpp.read_text(encoding="utf-8", errors="replace"):
        issues.append("MotionMatchingSystem.cpp: missing 'std::isfinite(dt)'")
    sht = sched_hpp.read_text(encoding="utf-8", errors="replace")
    sct = sched_cpp.read_text(encoding="utf-8", errors="replace")
    if "HasDataHazard" not in sht or "alignas(32)" not in sht:
        issues.append("ECSConcurrentScheduler.hpp: missing HasDataHazard / alignas(32)")
    if "JobSystem::Instance()" not in sct:
        issues.append("ECSConcurrentScheduler.cpp: missing JobSystem::Instance()")
    issues.extend(_check_no_hot_allocs(sched_cpp, "ECSConcurrentScheduler.cpp"))
    return issues


def check_phase5_physics_audio_guards() -> list[str]:
    issues: list[str] = []
    rb_hpp = ROOT / "include" / "Core" / "ECS" / "Components" / "RigidBodyComponent.hpp"
    col_hpp = ROOT / "include" / "Core" / "ECS" / "Systems" / "CollisionSystem.hpp"
    rb_sys = ROOT / "src" / "Core" / "ECS" / "Systems" / "RigidBodyPhysicsSystem.cpp"
    cloth_hpp = ROOT / "include" / "Core" / "ECS" / "Components" / "ClothComponent.hpp"
    cloth_cpp = ROOT / "src" / "Core" / "ECS" / "Systems" / "ClothSimulationSystem.cpp"
    mix_hpp = ROOT / "include" / "Audio" / "AdaptiveMusicMixer.hpp"
    mix_cpp = ROOT / "src" / "Audio" / "AdaptiveMusicMixer.cpp"
    aud_mgr = ROOT / "src" / "Audio" / "AudioManager.cpp"
    aud_test = ROOT / "src" / "Audio" / "AudioSelfTest.cpp"
    for p in (rb_hpp, col_hpp, rb_sys, cloth_hpp, cloth_cpp, mix_hpp, mix_cpp, aud_mgr, aud_test):
        if not p.exists():
            issues.append(f"{p.relative_to(ROOT)}: missing file")
            return issues

    if "enableCCD" not in rb_hpp.read_text(encoding="utf-8", errors="replace"):
        issues.append("RigidBodyComponent.hpp: missing enableCCD")
    col_t = col_hpp.read_text(encoding="utf-8", errors="replace")
    if "SweepSphereAABB" not in col_t or "SweepSphereOBB" not in col_t:
        issues.append("CollisionSystem.hpp: missing SweepSphereAABB / SweepSphereOBB")
    if "ResolveProxyOrientation" not in rb_sys.read_text(encoding="utf-8", errors="replace"):
        issues.append("RigidBodyPhysicsSystem.cpp: missing ResolveProxyOrientation")

    ch_t = cloth_hpp.read_text(encoding="utf-8", errors="replace")
    cc_t = cloth_cpp.read_text(encoding="utf-8", errors="replace")
    if "MAX_PARTICLES = 64" not in ch_t or "MAX_CONSTRAINTS = 256" not in ch_t:
        issues.append("ClothComponent.hpp: missing MAX_PARTICLES=64 / MAX_CONSTRAINTS=256")
    if "std::isfinite(dt)" not in cc_t:
        issues.append("ClothSimulationSystem.cpp: missing std::isfinite(dt)")
    if "kSubsteps" not in cc_t or "itersPerSubstep" not in cc_t:
        issues.append("ClothSimulationSystem.cpp: missing bounded XPBD substepping")
    issues.extend(_check_no_hot_allocs(cloth_hpp, "ClothComponent.hpp"))
    issues.extend(_check_no_hot_allocs(cloth_cpp, "ClothSimulationSystem.cpp"))

    mh_t = mix_hpp.read_text(encoding="utf-8", errors="replace")
    for req in ("alignas(32)", "MixAdditive", "QueueStemGainOnNextBeat"):
        if req not in mh_t:
            issues.append(f"AdaptiveMusicMixer.hpp: missing '{req}'")
    if "std::atomic<uint64_t>" in mh_t or "std::atomic<int64_t>" in mh_t:
        issues.append("AdaptiveMusicMixer.hpp: forbidden 64-bit atomic for PPC32")
    issues.extend(_check_no_hot_allocs(mix_hpp, "AdaptiveMusicMixer.hpp", forbid_mutex=True))
    issues.extend(_check_no_hot_allocs(mix_cpp, "AdaptiveMusicMixer.cpp", forbid_mutex=True))
    if "CloseWin32AudioDevice" not in aud_mgr.read_text(encoding="utf-8", errors="replace"):
        issues.append("AudioManager.cpp: missing CloseWin32AudioDevice")
    if "AUDIO_STEM_SYNC" not in aud_test.read_text(encoding="utf-8", errors="replace"):
        issues.append("AudioSelfTest.cpp: missing AUDIO_STEM_SYNC")
    return issues


def check_phase6_light_probe_guards() -> list[str]:
    issues: list[str] = []
    lp_hdr = ROOT / "include" / "Graphics" / "LightProbeGrid.hpp"
    lp_cpp = ROOT / "src" / "Graphics" / "LightProbeGrid.cpp"
    if not lp_hdr.exists() or not lp_cpp.exists():
        issues.append("include/Graphics/LightProbeGrid.{hpp,cpp}: missing file(s)")
        return issues

    htext = lp_hdr.read_text(encoding="utf-8", errors="replace")
    ctext = lp_cpp.read_text(encoding="utf-8", errors="replace")
    for req in ("alignas(256)", "sizeof(SHProbeUniformBlock) == 256", "MAX_PROBES = 64", "StepStochasticBake"):
        if req not in htext:
            issues.append(f"LightProbeGrid.hpp: missing '{req}'")
    for req in ("TraceRayBVH", "NextPointOnSphere", "SampleTrilinearBlock"):
        if req not in ctext:
            issues.append(f"LightProbeGrid.cpp: missing '{req}'")
    issues.extend(_check_no_hot_allocs(lp_hdr, "LightProbeGrid.hpp"))
    issues.extend(_check_no_hot_allocs(lp_cpp, "LightProbeGrid.cpp"))

    pbr_frag = ROOT / "assets" / "shaders" / "pbr_template_gx2.frag"
    gl_fwd = ROOT / "src" / "Graphics" / "GL" / "ForwardRendererGL.cpp"
    gfx_test = ROOT / "src" / "Graphics" / "GraphicsSelfTest.cpp"
    fwd_hpp = ROOT / "include" / "Graphics" / "ForwardRendererGX2.hpp"
    fwd_cpp = ROOT / "src" / "Graphics" / "ForwardRendererGX2.cpp"
    for path, symbol in (
        (pbr_frag, "EvalSHIrradianceL2"),
        (gl_fwd, "EvalSHIrradianceL2"),
        (gfx_test, "SH_LIGHT_PROBE_EVAL"),
        (fwd_hpp, "SetActiveSHProbe"),
        (fwd_cpp, "copySHProbe"),
    ):
        if not path.exists():
            issues.append(f"{path.relative_to(ROOT)}: missing file")
        elif symbol not in path.read_text(encoding="utf-8", errors="replace"):
            issues.append(f"{path.relative_to(ROOT)}: missing '{symbol}'")
    return issues


def check_rtr4_wave4_guards() -> list[str]:
    issues: list[str] = []
    checks = (
        (ROOT / "include" / "Graphics" / "Mesh" / "MeshBinaryFormat.hpp",
         ("sizeof(CompactMeshVertex) == 24", "WMESH_VERSION_V2", "MESH_FLAG_COMPACT_V2"), False),
        (ROOT / "include" / "Graphics" / "Mesh" / "MorphTargetMesh.hpp",
         ("sizeof(MorphDeltaVertex) == 96u", "MAX_MORPH_TARGETS = 4u"), False),
        (ROOT / "include" / "Core" / "Math" / "SplineCurve.hpp",
         ("MAX_CONTROL_POINTS = 32u", "TransportParallelFrame"), True),
        (ROOT / "include" / "Graphics" / "DecalSystem.hpp",
         ("alignas(32)", "MAX_DECALS = 64u"), True),
        (ROOT / "src" / "Graphics" / "DecalSystem.cpp",
         ("InvertMatrix4x4",), True),
        (ROOT / "src" / "Graphics" / "ForwardRendererGX2.cpp",
         ("RHI_COMPARE_GEQUAL", "RHI_FRONT_FACE_CW"), False),
        (ROOT / "src" / "Graphics" / "GL" / "ForwardRendererGL.cpp",
         ("RHI_COMPARE_GEQUAL",), False),
        (ROOT / "src" / "Core" / "Diagnostics" / "CoreSelfTest.cpp",
         ("SPLINE_CURVE_BEZIER_CATMULL",), False),
        (ROOT / "src" / "Graphics" / "GraphicsSelfTest.cpp",
         ("RTR4_WMESH_V2_COMPACT_PTVC", "RTR4_MORPH_TARGET_PIPELINE",
          "RTR4_SPLINE_MESH_EXTRUSION", "RTR4_PROJECTED_BOX_DECALS"), False),
    )
    for path, symbols, no_alloc in checks:
        if not path.exists():
            issues.append(f"{path.relative_to(ROOT)}: missing file")
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for sym in symbols:
            if sym not in text:
                issues.append(f"{path.relative_to(ROOT)}: missing '{sym}'")
        if no_alloc:
            issues.extend(_check_no_hot_allocs(path, str(path.relative_to(ROOT))))
    return issues


def check_rtr4_wave5_guards() -> list[str]:
    issues: list[str] = []
    checks = (
        (ROOT / "include" / "Core" / "Spatial" / "SceneBVH.hpp",
         ("alignas(32)", "MAX_OBJECTS = 256u", "MAX_NODES = 511u"), True),
        (ROOT / "src" / "Core" / "Spatial" / "SceneBVH.cpp",
         ("QueryFrustum", "QueryRay"), True),
        (ROOT / "include" / "Core" / "Spatial" / "PortalCuller.hpp",
         ("alignas(32)", "MAX_CELLS = 16u", "MAX_PORTALS = 32u"), True),
        (ROOT / "src" / "Core" / "Spatial" / "PortalCuller.cpp",
         ("ComputeVisibleCells", "ProjectPortalToRect"), True),
        (ROOT / "include" / "Graphics" / "ClusteredLightCuller.hpp",
         ("alignas(32)", "TOTAL_CLUSTERS = CLUSTER_X * CLUSTER_Y * CLUSTER_Z", "MAX_LIGHTS = 64u"), True),
        (ROOT / "src" / "Graphics" / "ClusteredLightCuller.cpp",
         ("ParallelFor", "BuildClusters"), True),
        (ROOT / "src" / "Graphics" / "OcclusionQueryPoolGX2.cpp",
         ("Window::HasForeground()", "Window::IsExitingProcUI()", "SubmitOccluderBox"), False),
        (ROOT / "src" / "Graphics" / "GPUTimestampProfilerGX2.cpp",
         ("Window::HasForeground()", "Window::IsExitingProcUI()", "GX2GetRetiredTimeStamp", "GX2GetLastSubmittedTimeStamp"), False),
        (ROOT / "src" / "Graphics" / "ObjectIdPickerGX2.cpp",
         ("Window::HasForeground()", "Window::IsExitingProcUI()", "GX2CopySurface"), False),
        (ROOT / "assets" / "shaders" / "shader_budgets.json",
         ("pbr_clustered_gx2.gsh", "object_id_gx2.gsh"), False),
        (ROOT / "include" / "Scene" / "GraphicsQAModal.hpp",
         ("SUITE_COUNT = 15u",), False),
        (ROOT / "src" / "Scene" / "GraphicsQAModal.cpp",
         ("SceneQA_RTR4_ClusteredDecals", "qa.suite.g15"), False),
        (ROOT / "src" / "Core" / "Diagnostics" / "CoreSelfTest.cpp",
         ("SCENE_BVH_AND_PORTAL_CULLING",), False),
        (ROOT / "src" / "Graphics" / "GraphicsSelfTest.cpp",
         ("RTR4_CLUSTERED_LIGHT_CULLER", "RTR4_OCCLUSION_QUERY_POOL",
          "RTR4_GPU_TIMESTAMP_PROFILER", "RTR4_OBJECT_ID_PICKING"), False),
    )
    for path, symbols, no_alloc in checks:
        if not path.exists():
            issues.append(f"{path.relative_to(ROOT)}: missing file")
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for sym in symbols:
            if sym not in text:
                issues.append(f"{path.relative_to(ROOT)}: missing '{sym}'")
        if no_alloc:
            issues.extend(_check_no_hot_allocs(path, str(path.relative_to(ROOT))))
    return issues


def check_docs_api_hygiene() -> list[str]:
    issues: list[str] = []
    if not (ROOT / "Doxyfile").is_file():
        issues.append("Missing Doxyfile in repo root")
    if not (ROOT / "docs" / "capacidades.md").is_file():
        issues.append("Missing docs/capacidades.md")

    mkdocs_path = ROOT / "mkdocs.yml"
    if not mkdocs_path.is_file():
        issues.append("Missing mkdocs.yml")
    else:
        mk_txt = mkdocs_path.read_text(encoding="utf-8", errors="ignore")
        if "doxygen/**" not in mk_txt:
            issues.append("mkdocs.yml missing 'doxygen/**' in exclude_docs")
        for line in mk_txt.splitlines():
            m = re.match(r'^\s*-\s+[^:]+:\s*([A-Za-z0-9_./-]+\.md)\s*$', line)
            if m:
                doc_rel = m.group(1)
                if not (ROOT / "docs" / doc_rel).is_file():
                    issues.append(f"mkdocs.yml nav target missing: docs/{doc_rel}")

    inc_dir = ROOT / "include"
    if not (inc_dir / "NeleoEngine.hpp").is_file():
        issues.append("Missing include/NeleoEngine.hpp")
    else:
        excluded_names = {"SceneMenu.hpp", "SceneOptions.hpp", "NetTestModal.hpp", "Starfield3D.hpp"}
        for hdr in sorted(inc_dir.rglob("*.hpp")):
            name = hdr.name
            if name in excluded_names or name.startswith(("SceneModel", "SceneQA_", "GraphicsQA")):
                continue
            txt = hdr.read_text(encoding="utf-8", errors="ignore")
            if "@file" not in txt or "@ingroup" not in txt:
                rel = str(hdr.relative_to(ROOT)).replace("\\", "/")
                issues.append(f"Header missing @file/@ingroup: {rel}")
    return issues


def cmd_docs(args: argparse.Namespace) -> int:
    doxy = shutil.which("doxygen")
    if not doxy:
        print("DOCS: doxygen not found in PATH")
        return 1
    res = subprocess.run([doxy, "Doxyfile"], cwd=str(ROOT), capture_output=True, text=True)
    if res.returncode != 0:
        print(res.stdout)
        print(res.stderr)
        return res.returncode

    warn_log = ROOT / "build-docs" / "doxygen_warnings.log"
    warn_lines = warn_log.read_text(encoding="utf-8", errors="ignore").splitlines() if warn_log.is_file() else []
    print(f"DOXYGEN: OK -> build-docs/api/index.html (warnings: {len(warn_lines)})")

    top_n = getattr(args, "top", 10)
    if top_n > 0 and warn_lines:
        counts: dict[str, int] = {}
        root_str = str(ROOT).replace("\\", "/").lower()
        for wl in warn_lines:
            m = re.match(r'^(.+?):\d+:\s+warning:', wl)
            if m:
                fpath = m.group(1).replace("\\", "/")
                if fpath.lower().startswith(root_str + "/"):
                    fpath = fpath[len(root_str) + 1:]
                counts[fpath] = counts.get(fpath, 0) + 1
        if counts:
            print(f"TOP {min(top_n, len(counts))} HEADERS BY DOXYGEN WARNINGS:")
            for fpath, cnt in sorted(counts.items(), key=lambda x: (-x[1], x[0]))[:top_n]:
                print(f"  {cnt:4d}  {fpath}")

    _, st_out, _ = run_cmd(["git", "status", "--porcelain"])
    inc_changed = [l[3:].strip() for l in st_out.splitlines() if l.strip().endswith(".hpp") and "include/" in l]
    doc_changed = [l[3:].strip() for l in st_out.splitlines() if "docs/" in l or "README.md" in l]
    if inc_changed and not doc_changed:
        print(f"DOC_DRIFT_HINT: {len(inc_changed)} header(s) modified in include/ with 0 changes in docs/")

    mkdocs = shutil.which("mkdocs")
    if mkdocs:
        mres = subprocess.run([mkdocs, "build", "--strict"], cwd=str(ROOT), capture_output=True, text=True)
        if mres.returncode != 0:
            print(mres.stdout)
            print(mres.stderr)
            return mres.returncode
        print("MKDOCS: OK -> site/index.html")
    return 0


def cmd_check(args: argparse.Namespace) -> int:
    crlf = check_crlf(fix=args.fix_lf)
    leaks = check_core_leaks()
    zero_sdl_src = check_zero_sdl_source_refs()
    gx2_issues = check_gx2_invariants()
    gl_issues = check_gl_invariants()
    wmesh_count, wmesh_issues = check_cooked_wmesh()
    wtex_count, wtex_issues = check_wtex_mipmap_integrity()
    shader_count, shader_budget_issues = check_shader_budgets()
    sdl_status, sdl_count = check_sdl_symbols()
    dll_status, dll_unexpected = check_win_dlls()
    lang_count, loc_issues = check_localization_parity()
    debug_tools_issues = check_debug_tools_guards()
    world_chunk_issues = check_world_chunk_guards()
    simd_containers_issues = check_simd_containers_guards()
    anim_4th_ed_issues = check_animation_4th_ed_guards()
    phase3_issues = check_phase3_motion_ecs_guards()
    phase5_issues = check_phase5_physics_audio_guards()
    phase6_issues = check_phase6_light_probe_guards()
    wave4_issues = check_rtr4_wave4_guards()
    wave5_issues = check_rtr4_wave5_guards()
    docs_issues = check_docs_api_hygiene()

    print(f"CRLF_CHECK: {'PASS (0)' if not crlf else f'FAIL ({len(crlf)})'}")
    for f in crlf[:15]:
        print(f"  CRLF: {f}")

    print(f"CORE_HEADER_LEAKS: {'PASS (0)' if not leaks else f'FAIL ({len(leaks)})'}")
    for l in leaks[:15]:
        print(f"  LEAK: {l}")

    print(f"ZERO_SDL_SOURCE_REFS: {'PASS (0)' if not zero_sdl_src else f'FAIL ({len(zero_sdl_src)})'}")
    for zs in zero_sdl_src[:15]:
        print(f"  SDL: {zs}")

    print(f"GX2_INVARIANTS: {'PASS (0)' if not gx2_issues else f'FAIL ({len(gx2_issues)})'}")
    for gi in gx2_issues[:15]:
        print(f"  GX2: {gi}")

    print(f"GL_INVARIANTS: {'PASS (0)' if not gl_issues else f'FAIL ({len(gl_issues)})'}")
    for gl_i in gl_issues[:15]:
        print(f"  GL:  {gl_i}")

    print(f"COOKED_WMESH_CHECK: {'PASS' if not wmesh_issues else 'FAIL'} ({wmesh_count} files, {len(wmesh_issues)} issues)")
    for wi in wmesh_issues[:15]:
        print(f"  WMESH: {wi}")

    print(f"WTEX_MIPMAP_INTEGRITY: {'PASS' if not wtex_issues else 'FAIL'} ({wtex_count} files, {len(wtex_issues)} issues)")
    for wti in wtex_issues[:15]:
        print(f"  WTEX:  {wti}")

    print(f"SHADER_BUDGET_CHECK: {'PASS' if not shader_budget_issues else 'FAIL'} ({shader_count} shaders, {len(shader_budget_issues)} issues)")
    for sbi in shader_budget_issues[:15]:
        print(f"  SHADER: {sbi}")

    print(f"LOCALIZATION_PARITY_CHECK: {'PASS' if not loc_issues else 'FAIL'} ({lang_count} langs, {len(loc_issues)} issues)")
    for li in loc_issues[:15]:
        print(f"  LOC: {li}")

    print(f"DEBUG_TOOLS_GUARDS: {'PASS (0)' if not debug_tools_issues else f'FAIL ({len(debug_tools_issues)})'}")
    for dti in debug_tools_issues[:15]:
        print(f"  DBG: {dti}")

    print(f"WORLD_CHUNK_GUARDS: {'PASS (0)' if not world_chunk_issues else f'FAIL ({len(world_chunk_issues)})'}")
    for wci in world_chunk_issues[:15]:
        print(f"  WCHUNK: {wci}")

    print(f"SIMD_CONTAINERS_GUARDS: {'PASS (0)' if not simd_containers_issues else f'FAIL ({len(simd_containers_issues)})'}")
    for sci in simd_containers_issues[:15]:
        print(f"  SIMD/CONT: {sci}")

    print(f"ANIMATION_4TH_ED_GUARDS: {'PASS (0)' if not anim_4th_ed_issues else f'FAIL ({len(anim_4th_ed_issues)})'}")
    for ai in anim_4th_ed_issues[:15]:
        print(f"  ANIM: {ai}")

    print(f"PHASE3_MOTION_ECS_GUARDS: {'PASS (0)' if not phase3_issues else f'FAIL ({len(phase3_issues)})'}")
    for pi in phase3_issues[:15]:
        print(f"  PH3:  {pi}")

    print(f"PHASE5_PHYSICS_AUDIO_GUARDS: {'PASS (0)' if not phase5_issues else f'FAIL ({len(phase5_issues)})'}")
    for p5i in phase5_issues[:15]:
        print(f"  PH5:  {p5i}")

    print(f"PHASE6_LIGHT_PROBE_GUARDS: {'PASS (0)' if not phase6_issues else f'FAIL ({len(phase6_issues)})'}")
    for p6i in phase6_issues[:15]:
        print(f"  PH6:  {p6i}")

    print(f"RTR4_WAVE4_GUARDS: {'PASS (0)' if not wave4_issues else f'FAIL ({len(wave4_issues)})'}")
    for w4i in wave4_issues[:15]:
        print(f"  RTR4W4: {w4i}")

    print(f"RTR4_WAVE5_GUARDS: {'PASS (0)' if not wave5_issues else f'FAIL ({len(wave5_issues)})'}")
    for w5i in wave5_issues[:15]:
        print(f"  RTR4W5: {w5i}")

    print(f"DOCS_API_HYGIENE: {'PASS (0)' if not docs_issues else f'FAIL ({len(docs_issues)})'}")
    for di in docs_issues[:15]:
        print(f"  DOCS: {di}")

    print(f"ELF_SDL_SYMBOLS: {sdl_status} ({sdl_count})")
    print(f"WIN_DLL_CHECK: {dll_status} ({len(dll_unexpected)})")
    for du in dll_unexpected[:15]:
        print(f"  DLL: {du}")

    report_binaries()

    failed = (
        bool(crlf)
        or bool(leaks)
        or bool(zero_sdl_src)
        or bool(gx2_issues)
        or bool(gl_issues)
        or bool(wmesh_issues)
        or bool(wtex_issues)
        or bool(shader_budget_issues)
        or bool(loc_issues)
        or bool(debug_tools_issues)
        or bool(world_chunk_issues)
        or bool(simd_containers_issues)
        or bool(anim_4th_ed_issues)
        or bool(phase3_issues)
        or bool(phase5_issues)
        or bool(phase6_issues)
        or bool(wave4_issues)
        or bool(wave5_issues)
        or bool(docs_issues)
        or (sdl_count > 0)
        or bool(dll_unexpected)
        or dll_status.startswith("ERROR")
    )
    return 1 if failed else 0


def run_filtered_build(build_dir: str, target: str | None) -> int:
    cmd = ["cmake", "--build", build_dir, "-j4"]
    if target:
        cmd.extend(["--target", target])

    code, out, err = run_cmd(cmd)
    combined = (out + "\n" + err).splitlines()

    noise_prefixes = (
        "Writing /",
        "Calculating metadata",
        "Updating sibling",
        "Populating data",
        "Writing header",
        "Writing dir_",
        "Writing file_",
    )
    warnings: list[str] = []
    errors: list[str] = []
    milestones: list[str] = []

    for line in combined:
        s = line.strip()
        if not s or s.startswith(noise_prefixes):
            continue
        low = s.lower()
        if "error:" in low or "fatal error:" in low or "undefined reference" in low:
            errors.append(s)
        elif "warning:" in low:
            warnings.append(s)
        elif s.startswith("[100%]") or "Built target wiiu_demos" in s or "Built target engine_" in s:
            milestones.append(s)

    print(f"BUILD {build_dir} ({target or 'all'}): {'OK' if code == 0 else f'FAIL (exit {code})'}")
    print(f"  WARNINGS: {len(warnings)} | ERRORS: {len(errors)}")
    for w in warnings[:20]:
        print(f"  WARN: {w}")
    for e in errors[:25]:
        print(f"  ERR:  {e}")
    if code == 0 and milestones:
        print(f"  LAST: {milestones[-1]}")
    return code


def find_win_toolchain_bin() -> Path | None:
    winget_root = Path(os.environ.get("LOCALAPPDATA", "")) / "Microsoft" / "WinGet" / "Packages"
    if winget_root.exists():
        for match in sorted(winget_root.glob("BrechtSanders.WinLibs*/mingw64/bin/g++.exe")):
            return match.parent
    for cand in (Path(r"C:\devkitPro\msys2\ucrt64\bin"), Path(r"C:\msys64\ucrt64\bin")):
        if (cand / "g++.exe").exists():
            return cand
    gpp = shutil.which("g++")
    if gpp:
        return Path(gpp).parent
    return None


def _build_win(target: str | None) -> int:
    win_bin = find_win_toolchain_bin()
    if not win_bin:
        print("BUILD build-win: ERROR (Windows MinGW-w64 UCRT64 g++.exe not found)")
        return 1
    cmake_bin = str(win_bin / "cmake.exe") if (win_bin / "cmake.exe").exists() else (shutil.which("cmake") or "cmake")
    build_win = ROOT / "build-win"
    if not (build_win / "CMakeCache.txt").exists():
        cfg_cmd = [
            cmake_bin,
            "-S", str(ROOT),
            "-B", str(build_win),
            "-DCMAKE_C_COMPILER=" + str(win_bin / "gcc.exe"),
            "-DCMAKE_CXX_COMPILER=" + str(win_bin / "g++.exe"),
        ]
        if (win_bin / "ninja.exe").exists():
            cfg_cmd.extend(["-G", "Ninja", "-DCMAKE_MAKE_PROGRAM=" + str(win_bin / "ninja.exe")])
        else:
            cfg_cmd.extend(["-G", "MinGW Makefiles", "-DCMAKE_MAKE_PROGRAM=" + str(win_bin / "mingw32-make.exe")])
        rc_cfg, out_cfg, err_cfg = run_cmd(cfg_cmd)
        if rc_cfg != 0:
            print("CMAKE CONFIGURE build-win FAILED:")
            print(out_cfg)
            print(err_cfg)
            return rc_cfg
    win_target = None if target == "wiiu_demos_wuhb" else target
    old_path = os.environ.get("PATH", "")
    os.environ["PATH"] = str(win_bin) + os.pathsep + old_path
    try:
        rc = run_filtered_build("build-win", win_target)
        if rc != 0 and (build_win / "build.ninja").exists():
            # Recover from Ninja manifest dirty loop on synced filesystems (e.g. Google Drive)
            cfg_cmd = [cmake_bin, "-S", str(ROOT), "-B", str(build_win)]
            rc_cfg, _, _ = run_cmd(cfg_cmd)
            if rc_cfg == 0:
                rc = run_filtered_build("build-win", win_target)
        return rc
    finally:
        os.environ["PATH"] = old_path


def cmd_build(args: argparse.Namespace) -> int:
    if args.all:
        rc_wiiu = run_filtered_build("build", args.target)
        if rc_wiiu == 0 and args.lib:
            if (ROOT / "build_lib").exists():
                rc_wiiu = run_filtered_build("build_lib", None)
            else:
                print("BUILD build_lib: SKIP (directory not configured)")
        rc_win = _build_win(args.target) if rc_wiiu == 0 else rc_wiiu
        if rc_wiiu == 0 and rc_win == 0:
            report_binaries()
        return rc_wiiu if rc_wiiu != 0 else rc_win

    if args.win:
        rc = _build_win(args.target)
        if rc == 0:
            report_binaries()
        return rc

    rc = run_filtered_build("build", args.target)
    if rc == 0 and args.lib:
        if (ROOT / "build_lib").exists():
            rc = run_filtered_build("build_lib", None)
        else:
            print("BUILD build_lib: SKIP (directory not configured)")
    if rc == 0:
        report_binaries()
    return rc


def cmd_test(args: argparse.Namespace) -> int:
    exe = ROOT / "build-win" / "wiiu_demos.exe"
    if not exe.exists():
        print("SELF-TEST: ERROR (build-win/wiiu_demos.exe not found; run 'build --win' first)")
        return 1
    flag = "--selftest-verbose" if args.verbose else "--selftest"
    proc = subprocess.run(
        [str(exe), flag],
        cwd=ROOT / "build-win",
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=60,
    )
    if proc.stdout:
        print(proc.stdout.rstrip())
    if proc.stderr:
        print(proc.stderr.rstrip(), file=sys.stderr)
    return proc.returncode


def cmd_opt(args: argparse.Namespace) -> int:
    anexo = ROOT / "ANEXO_OPTIMIZACIONES_PENDIENTES.md"
    if not anexo.exists():
        print("ANEXO_OPTIMIZACIONES_PENDIENTES.md not found")
        return 1

    lines = anexo.read_text(encoding="utf-8", errors="replace").splitlines()
    query = args.query.strip().upper()

    if query == "TAIL":
        opt_re = re.compile(r"^\|\s*\*\*OPT-(\d+)\*\*\s*\|")
        numbered: list[tuple[int, int, str]] = []
        protocol_line = -1
        for idx, l in enumerate(lines, start=1):
            m = opt_re.match(l)
            if m:
                numbered.append((int(m.group(1)), idx, l))
            if protocol_line == -1 and l.startswith("## ") and "PROTOCOLO DE MANTENIMIENTO" in l:
                protocol_line = idx
        last_table_line = max((line_no for _, line_no, _ in numbered), default=-1)
        numbered.sort(key=lambda item: item[0])
        print(f"TOTAL_OPT_ROWS: {len(numbered)}")
        print(f"LAST_TABLE_LINE: {last_table_line}")
        print(f"PROTOCOL_HEADER_LINE: {protocol_line}")
        print("LAST_5_OPT_ROWS:")
        for _, _, row in numbered[-5:]:
            print(f"  {row}")
        return 0

    if not query.startswith("OPT-"):
        query = f"OPT-{query}"

    # Print table row
    for idx, line in enumerate(lines, start=1):
        if f"| **{query}** |" in line:
            print(f"TABLE L{idx}: {line}")
            break

    # Print detailed section
    header_token = f"[{query}]"
    start = -1
    for idx, line in enumerate(lines):
        if line.startswith("### ") and header_token in line:
            start = idx
            break
    if start == -1:
        print(f"DETAIL: {query} not found")
        return 1

    end = len(lines)
    for idx in range(start + 1, len(lines)):
        if lines[idx].startswith("### ") or lines[idx].startswith("## "):
            end = idx
            break

    print(f"DETAIL L{start + 1}-L{end}:")
    for line in lines[start:end]:
        print(line)
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Wii U Engine Agent Harness")
    sub = parser.add_subparsers(dest="command", required=True)

    p_ctx = sub.add_parser("context", help="Compact repo status + CURRENT_STATE.md")
    p_ctx.set_defaults(func=cmd_context)

    p_chk = sub.add_parser("check", help="Static hygiene checks (LF, Core leaks, ELF SDL symbols)")
    p_chk.add_argument("--fix-lf", action="store_true", help="Automatically normalize CRLF to LF")
    p_chk.set_defaults(func=cmd_check)

    p_bld = sub.add_parser("build", help="Filtered CMake build output")
    p_bld.add_argument("--target", default="wiiu_demos_wuhb", help="CMake target for build/")
    p_bld.add_argument("--lib", action="store_true", help="Also build build_lib/")
    p_bld.add_argument("--win", action="store_true", help="Configure and build Windows native target in build-win/")
    p_bld.add_argument("--all", action="store_true", help="Build both Wii U (build/) and Windows native (build-win/)")
    p_bld.set_defaults(func=cmd_build)

    p_opt = sub.add_parser("opt", help="Query OPT-XXX or 'tail' in ANEXO without reading full file")
    p_opt.add_argument("query", help="OPT-442, 442, or tail")
    p_opt.set_defaults(func=cmd_opt)

    p_tst = sub.add_parser("test", help="Run EngineSelfTestSuite via build-win/wiiu_demos.exe --selftest")
    p_tst.add_argument("-v", "--verbose", action="store_true", help="Print every individual self-test item")
    p_tst.set_defaults(func=cmd_test)

    p_doc = sub.add_parser("docs", help="Build Doxygen API reference (and MkDocs if installed)")
    p_doc.add_argument("--top", type=int, default=10, help="Show top N headers with Doxygen warnings (0 to disable)")
    p_doc.set_defaults(func=cmd_docs)

    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
