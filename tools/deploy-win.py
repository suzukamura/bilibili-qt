#!/usr/bin/env python3
"""把 Windows 版需要的 DLL 和 Qt 插件收集到输出目录。

用法: deploy-win.py <输出目录> <MinGW sysroot>
从 exe 和插件出发，递归解析 PE 的导入表，凡是能在 sysroot/bin 里找到的
DLL 都拷过去；系统 DLL（kernel32、mfplat 等）找不到就跳过。
"""

import os
import shutil
import subprocess
import sys

PLUGINS = [
    "platforms/qwindows.dll",
    "platforms/qminimal.dll",
    "platforms/qoffscreen.dll",
    "styles/qmodernwindowsstyle.dll",
    "imageformats/qwebp.dll",
    "imageformats/qjpeg.dll",
    "imageformats/qgif.dll",
    "imageformats/qico.dll",
    "imageformats/qsvg.dll",
    "tls/qschannelbackend.dll",
    "tls/qcertonlybackend.dll",
    "multimedia/windowsmediaplugin.dll",
    "networkinformation/qnetworklistmanager.dll",
]


OBJDUMP = "x86_64-w64-mingw32-objdump"


def imports(path: str) -> list[str]:
    try:
        out = subprocess.run(
            [OBJDUMP, "-p", path],
            capture_output=True, text=True, timeout=60,
        ).stdout
    except Exception:
        return []
    return [
        line.split("DLL Name:", 1)[1].strip()
        for line in out.splitlines()
        if "DLL Name:" in line
    ]


def main() -> int:
    out_dir, sysroot = sys.argv[1], sys.argv[2]

    # 工具链没装进 PATH，objdump 就在 sysroot 对应的 <prefix>/usr/bin 里
    global OBJDUMP
    toolchain_bin = os.path.normpath(os.path.join(sysroot, "..", "..", "..", "bin"))
    candidate = os.path.join(toolchain_bin, "x86_64-w64-mingw32-objdump")
    if os.path.exists(candidate):
        OBJDUMP = candidate

    bin_dir = os.path.join(sysroot, "bin")
    plugin_root = os.path.join(sysroot, "lib", "qt6", "plugins")

    available = {name.lower(): name for name in os.listdir(bin_dir)}

    copied: set[str] = set()
    queue: list[str] = []

    exe = os.path.join(out_dir, "bili-qt.exe")
    if not os.path.exists(exe):
        print(f"找不到 {exe}", file=sys.stderr)
        return 1
    queue.append(exe)

    for rel in PLUGINS:
        src = os.path.join(plugin_root, rel)
        if not os.path.exists(src):
            continue
        dst = os.path.join(out_dir, "plugins", rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(src, dst)
        queue.append(dst)

    while queue:
        target = queue.pop()
        for dep in imports(target):
            key = dep.lower()
            if key not in available:
                continue  # 系统 DLL，交给 Windows
            if key in copied:
                continue
            copied.add(key)
            src = os.path.join(bin_dir, available[key])
            dst = os.path.join(out_dir, available[key])
            shutil.copy2(src, dst)
            queue.append(dst)

    # 让 Qt 明确从 exe 同级的 plugins 目录加载插件
    with open(os.path.join(out_dir, "qt.conf"), "w", encoding="utf-8") as handle:
        handle.write("[Paths]\nPlugins = plugins\n")

    print(f"部署完成：{len(copied)} 个 DLL，{len(PLUGINS)} 类插件")
    return 0


if __name__ == "__main__":
    sys.exit(main())
