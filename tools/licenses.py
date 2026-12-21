"""Collect notices from the sources and locked Cargo dependencies used by each build."""

import html
import json
import os
import re
import shutil
import subprocess
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
THIRD = ROOT / "third_party"
GRANITE = THIRD / "parallel-gs/Granite"
EMSCRIPTEN = Path(os.environ.get("EMSDK", ROOT / "tools/emsdk")) / "upstream/emscripten"


def text(path):
    return path.read_text(encoding="utf-8-sig").strip()


def notice(out, name, body):
    body = body.strip()
    if not body:
        raise ValueError(f"Empty license for {name}")
    (out / f"{name}.txt").write_text(body + "\n", encoding="utf-8")


def comment(path, last=False):
    block = text(path).split("/*")[-1 if last else 1].split("*/", 1)[0]
    return "\n".join(line.lstrip(" *") for line in block.splitlines()).strip()


def crates(out, project, target):
    command = ["cargo", "metadata", "--format-version", "1", "--offline", "--locked", "--filter-platform", target]
    metadata = json.loads(subprocess.check_output(command, cwd=ROOT / project))
    nodes = {node["id"]: node for node in metadata["resolve"]["nodes"]}
    pending = list(metadata["workspace_members"])
    used = set()
    while pending:
        package = pending.pop()
        if package in used:
            continue
        used.add(package)
        for dep in nodes[package]["deps"]:
            if any(kind["kind"] is None for kind in dep["dep_kinds"]):
                pending.append(dep["pkg"])

    # Keep each distinct license text once, with the list of crates it covers.
    index = []
    notices = defaultdict(set)
    for package in metadata["packages"]:
        if not package["source"] or package["id"] not in used:
            continue
        name = package["name"]
        label = f"{name} {package['version']}"
        source = Path(package["manifest_path"]).parent
        license_id = package["license"] or package["license_file"]
        index.append(f"{label}  {license_id}  https://crates.io/crates/{name}/{package['version']}")
        paths = {p for p in source.iterdir() if re.match(r"^(licen[cs]e|copying|notice|unlicense)([._-]|$)", p.name, re.I)}
        if package["license_file"]:
            paths.add(source / package["license_file"])
        if name == "epaint_default_fonts":
            paths.update((source / "fonts").glob("*.txt"))
        if name == "libsqlite3-sys":
            notice(out, "SQLite", "SQLite is in the public domain.\nhttps://www.sqlite.org/copyright.html")
        if not paths:
            if "Apache-2.0" in license_id:
                paths.add(THIRD / "Vulkan-Headers/LICENSES/Apache-2.0.txt")
            elif license_id == "BSL-1.0":
                paths.add(ROOT / "licenses/Boost-1.0.txt")
            else:
                raise ValueError(f"No license for {label} ({license_id})")
        for path in sorted(paths):
            for entry in sorted(path.rglob("*")) if path.is_dir() else [path]:
                if entry.is_file():
                    notices[text(entry)].add(label)

    sections = ["\n".join(sorted(index))]
    for body, labels in notices.items():
        sections.append(", ".join(sorted(labels)) + "\n\n" + body)
    notice(out, f"{project}-{target}", "\n\n".join(sections))


def rust(out, project, target):
    crates(out, project, target)
    sysroot = Path(subprocess.check_output(["rustc", "--print", "sysroot"], text=True).strip())
    library = sysroot / "share/doc/rust/COPYRIGHT-library.html"
    if not library.is_file():
        raise SystemExit("Missing Rust library notices. Run rustup component add rust-docs.")
    notice(out, "Rust", html.unescape(re.sub(r"<[^>]+>", "", text(library))))
    if "-windows-" in target:
        notice(out, "LLVM", text(ROOT / "tools/toolchain/llvm-mingw/LICENSE.TXT"))


def parallel_gs(out):
    notice(out, "paraLLEl-GS", "Copyright 2024 Arntzen Software AS\nhttps://github.com/Arntzen-Software/parallel-gs\n\n" +
           text(GRANITE.parent / "COPYING.LGPLv3"))
    notice(out, "Granite", text(GRANITE / "LICENSE"))
    deps = GRANITE / "third_party"
    for name, path in {
        "Granite-volk": "volk/LICENSE.md",
        "Granite-Vulkan": "khronos/vulkan-headers/LICENSE.md",
        "Granite-RapidJSON": "rapidjson/license.txt",
        "Granite-stb": "stb/stb/LICENSE",
        "Granite-SPIRV": "spirv-headers/LICENSE",
    }.items():
        if (deps / path).is_file():
            notice(out, name, text(deps / path))
    notice(out, "RenderDoc", comment(deps / "renderdoc/renderdoc_app.h"))


def collect(folder, target=None, *, server=False, movies=False, parallel=False, android=None):
    out = folder / "licenses"
    out.mkdir(parents=True, exist_ok=True)
    notice(out, "Aura", text(ROOT / "LICENSE"))
    notice(out, "Lua", comment(THIRD / "lua/lua.h", last=True))
    notice(out, "Apache-2.0", text(THIRD / "Vulkan-Headers/LICENSES/Apache-2.0.txt"))
    if target:
        rust(out, "mmo", target)
        if not server:
            rust(out, "studio", target)
    decomp = ROOT / "IMOQ_Decomp"
    notice(out, "IMOQ_Decomp", text(decomp / "LICENSE"))
    for path in sorted((decomp / "licenses").iterdir()):
        if path.suffix == ".txt":
            notice(out, "IMOQ_Decomp-" + path.stem, text(path))
    if server:
        return
    for name, path in {
        "ImGui": "imgui/LICENSE.txt",
        "miniz": "miniz/LICENSE",
        "volk": "volk/LICENSE.md",
        "Vulkan": "Vulkan-Headers/LICENSE.md",
        "Vulkan-MIT": "Vulkan-Headers/LICENSES/MIT.txt",
        "VulkanMemoryAllocator": "VulkanMemoryAllocator/LICENSE.txt",
        "SDL": "SDL/LICENSE.txt",
        "SDL-yuv2rgb": "SDL/src/video/yuv2rgb/LICENSE",
    }.items():
        notice(out, name, text(THIRD / path))
    for path in (THIRD / "SDL/src/hidapi").glob("LICENSE*.txt"):
        notice(out, "SDL-hidapi" + path.stem.removeprefix("LICENSE"), text(path))
    stb = text(THIRD / "imgui/imstb_truetype.h").split("ALTERNATIVE A - ", 1)[1].split("ALTERNATIVE B - ", 1)[0]
    notice(out, "ImGui-stb", stb.rstrip("-\n"))
    for path in (ROOT / "licenses").glob("*.txt"):
        shutil.copyfile(path, out / path.name)
    if target:
        notice(out, "Quaternius", text(ROOT / "studio/kits/universal/License.txt"))
    elif android:
        # The NDK's C++ library and compiler runtime: the first of its notices' copies of LLVM's
        title = "The LLVM Project is under"
        notice(out, "LLVM", title + text(android / "ndk/NOTICE.toolchain").split(title)[1].rstrip("=\n"))
    else:
        notice(out, "Emscripten", text(EMSCRIPTEN / "LICENSE"))
        dawn = EMSCRIPTEN / "cache/ports/emdawnwebgpu/emdawnwebgpu_pkg"
        if dawn.is_dir():
            notice(out, "Dawn", text(dawn / "webgpu/src/LICENSE"))
            notice(out, "Dawn-Cpp", text(dawn / "webgpu_cpp/LICENSE"))
    if movies:
        notice(out, "FFmpeg", text(THIRD / "ffmpeg/LICENSE.md"))
        notice(out, "FFmpeg-LGPL-2.1", text(THIRD / "ffmpeg/COPYING.LGPLv2.1"))
    if parallel:
        parallel_gs(out)
