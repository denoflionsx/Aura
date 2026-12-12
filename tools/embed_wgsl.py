#!/usr/bin/env python3
"""Embeds a WGSL shader (slangc -target wgsl, the web build's WebGPU renderer: docs/web.md) in a C++
header as a string.

usage: embed_wgsl.py in.wgsl out.h symbol [--inputs name=location,...]

The derivative-uniformity diagnostic is turned off: Slang samples textures behind branches that the
WGSL uniformity analysis can't prove uniform, which browsers otherwise reject.

--inputs checks the vertex shader's input locations, which the WebGPU vertex layouts
(port/web/wgpu_renderer.cpp) are written for: Slang's WGSL numbers them by semantic, not in the
order SPIR-V does, so a change in Slang or in the shader fails the build here instead of drawing
garbage.
"""
import re
import sys


def main():
    args = sys.argv[1:]
    inputs = None
    if "--inputs" in args:
        i = args.index("--inputs")
        inputs = dict(kv.split("=") for kv in args[i + 1].split(","))
        del args[i:i + 2]
    src, out, symbol = args
    text = open(src, encoding="utf-8").read()

    if inputs is not None:
        m = re.search(r"struct vertexInput_0\s*\{(.*?)\};", text, re.S)
        if not m:
            sys.exit(f"{src}: no vertexInput_0 struct to check")
        found = {name: loc for loc, name in re.findall(r"@location\((\d+)\)\s+(\w+?)_\d+\s*:", m.group(1))}
        if found != inputs:
            sys.exit(f"{src}: vertex input locations {found}, the vertex layout expects {inputs}")

    text = "diagnostic(off, derivative_uniformity);\n" + text
    if ")WGSL\"" in text:
        sys.exit(f"{src}: contains the raw string's delimiter")
    with open(out, "w", encoding="utf-8") as f:
        f.write(f"// Generated from {src.replace(chr(92), '/')} by tools/embed_wgsl.py\n#pragma once\n")
        f.write(f"static const char {symbol}[] = R\"WGSL({text})WGSL\";\n")


if __name__ == "__main__":
    main()
