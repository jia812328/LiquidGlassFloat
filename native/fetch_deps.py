#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
fetch_deps.py — 拉取本仓库未直接分发的第三方源码（全部钉死在固定版本，可复现）

  1. Dear ImGui v1.91.4                      (MIT)        -> native/jni/{include,src}/ImGui/
  2. AFan4724/AndroidSurfaceImgui-Enhanced   (MIT)        -> 公共模板文件（触摸/字体扩展/stb_image/窗口创建器）
  3. SilentEaves/LiquidGlass-Cpp             (Apache-2.0) -> native/jni/src/ytbl/（液态玻璃组件库）
  4. 对 2、3 中本项目改过的文件打 native/patches/*.patch

用法：  python3 native/fetch_deps.py            # 已有文件跳过
        python3 native/fetch_deps.py --force  # 全部重下
只依赖 Python 3 标准库 + 网络。
"""
import io
import os
import shutil
import sys
import tarfile
import tempfile
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
JNI = os.path.join(HERE, "jni")
PATCHES = os.path.join(HERE, "patches")
FORCE = "--force" in sys.argv

IMGUI_TAG = "v1.91.4"
AFAN_SHA = "3ba27a694d428b053a4c3c0d7e6859b6a42e670f"   # AFan4724/AndroidSurfaceImgui-Enhanced
GLASS_SHA = "b7df81d8f8ed9eec718427afb46a6ed51c7ba46d"   # SilentEaves/LiquidGlass-Cpp

SOURCES = {
    "imgui": f"https://codeload.github.com/ocornut/imgui/tar.gz/refs/tags/{IMGUI_TAG}",
    "afan": f"https://codeload.github.com/AFan4724/AndroidSurfaceImgui-Enhanced/tar.gz/{AFAN_SHA}",
    "glass": f"https://codeload.github.com/SilentEaves/LiquidGlass-Cpp/tar.gz/{GLASS_SHA}",
}

# 上游包内相对路径 -> 本项目 jni/ 下相对路径
MAP_IMGUI = {
    "imgui.h": "include/ImGui/imgui.h",
    "imgui_internal.h": "include/ImGui/imgui_internal.h",
    "imconfig.h": "include/ImGui/imconfig.h",
    "imstb_rectpack.h": "include/ImGui/imstb_rectpack.h",
    "imstb_textedit.h": "include/ImGui/imstb_textedit.h",
    "imstb_truetype.h": "include/ImGui/imstb_truetype.h",
    "backends/imgui_impl_android.h": "include/ImGui/backends/imgui_impl_android.h",
    "backends/imgui_impl_opengl3.h": "include/ImGui/backends/imgui_impl_opengl3.h",
    "backends/imgui_impl_opengl3_loader.h": "include/ImGui/backends/imgui_impl_opengl3_loader.h",
    "imgui.cpp": "src/ImGui/imgui.cpp",
    "imgui_draw.cpp": "src/ImGui/imgui_draw.cpp",
    "imgui_widgets.cpp": "src/ImGui/imgui_widgets.cpp",
    "imgui_tables.cpp": "src/ImGui/imgui_tables.cpp",
    "imgui_demo.cpp": "src/ImGui/imgui_demo.cpp",
    "backends/imgui_impl_android.cpp": "src/ImGui/imgui_impl_android.cpp",
    "backends/imgui_impl_opengl3.cpp": "src/ImGui/imgui_impl_opengl3.cpp",
}

# AFan 模板仓库只有这几处与本项目一致（原样取用）；其余文件本项目已改动，直接放在仓库里
MAP_AFAN = {
    "jni/include/Android_touch/Utils.h": "include/Android_touch/Utils.h",
    "jni/include/Android_touch/VectorStruct.h": "include/Android_touch/VectorStruct.h",
    "jni/include/Android_touch/spinlock.h": "include/Android_touch/spinlock.h",
    "jni/include/Android_my_imgui/my_imgui.h": "include/ImGui/my_imgui.h",
    "jni/include/Android_my_imgui/my_imgui_impl_android.h": "include/ImGui/my_imgui_impl_android.h",
    "jni/include/Android_my_imgui/AndroidImgui.h": "include/ImGui/AndroidImgui.h",
    "jni/src/Android_my_imgui/my_imgui.cpp": "src/ImGui/my_imgui.cpp",
    "jni/src/Android_my_imgui/my_imgui_impl_android.cpp": "src/ImGui/my_imgui_impl_android.cpp",
    "jni/include/My_Utils/stb_image.h": "include/stb_image/stb_image.h",
    "jni/src/My_Utils/stb_image.cpp": "src/ImGui/stb_image.cpp",
    "jni/include/native_surface/ANativeWindowCreator.h": "include/native_surface/ANativeWindowCreator.h",
}

# LiquidGlass-Cpp 仓库根目录下的文件全部平铺到 jni/src/ytbl/
GLASS_EXTS = (".cpp", ".h")
GLASS_EXTRA = {"LICENSE", "NOTICE", "README.md"}


def download(url, dst):
    print("  ↓", url)
    req = urllib.request.Request(url, headers={"User-Agent": "LiquidGlassFloat-fetch"})
    with urllib.request.urlopen(req, timeout=120) as r, open(dst, "wb") as f:
        shutil.copyfileobj(r, f)


def open_tar(url, tmp):
    name = os.path.join(tmp, "pkg.tar.gz")
    download(url, name)
    return tarfile.open(name, "r:gz")


def strip_root(name):
    """去掉 tar 包的第一层目录，返回剩余相对路径"""
    parts = name.split("/", 1)
    return parts[1] if len(parts) > 1 else ""


def extract_mapped(tar, mapping):
    root = tar.getnames()[0].split("/")[0] + "/"
    done = 0
    for m in tar.getmembers():
        if not m.isfile():
            continue
        rel = m.name[len(root):] if m.name.startswith(root) else m.name
        if rel not in mapping:
            continue
        dst = os.path.join(JNI, mapping[rel])
        if os.path.exists(dst) and not FORCE:
            continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst, "wb") as f:
            f.write(tar.extractfile(m).read())
        done += 1
    return done


def extract_glass(tar):
    dst_dir = os.path.join(JNI, "src", "ytbl")
    os.makedirs(dst_dir, exist_ok=True)
    root = tar.getnames()[0].split("/")[0] + "/"
    done = 0
    for m in tar.getmembers():
        if not m.isfile() or "/" in m.name[len(root):]:
            continue
        fn = os.path.basename(m.name)
        if not (fn.endswith(GLASS_EXTS) or fn in GLASS_EXTRA):
            continue
        dst = os.path.join(dst_dir, fn)
        if os.path.exists(dst) and not FORCE:
            continue
        with open(dst, "wb") as f:
            f.write(tar.extractfile(m).read())
        done += 1
    return done


# ---------------- 极简 unified diff applier（不依赖 patch / git）----------------
def apply_patch(patch_path, base_dir):
    text = open(patch_path, "rb").read().decode("utf-8", "surrogateescape")
    lines = text.split("\n")
    i, changed = 0, 0
    while i < len(lines):
        if not lines[i].startswith("--- "):
            i += 1
            continue
        old_name = lines[i][4:].split("\t")[0].strip()
        new_name = lines[i + 1][4:].split("\t")[0].strip()
        target = os.path.join(base_dir, new_name[2:] if new_name.startswith("b/") else new_name)
        i += 2
        hunks = []
        while i < len(lines) and lines[i].startswith("@@ "):
            head = lines[i]
            i += 1
            body = []
            while i < len(lines) and not lines[i].startswith("@@ ") and not lines[i].startswith("--- "):
                if lines[i][:1] in (" ", "+", "-"):
                    body.append(lines[i])
                i += 1
            hunks.append((head, body))
        if not os.path.exists(target):
            raise RuntimeError("补丁目标不存在: " + target)
        src = open(target, "rb").read().decode("utf-8", "surrogateescape").split("\n")
        for head, body in hunks:
            try:
                old_start = int(head.split(" ")[1].split(",")[0].lstrip("-")) - 1
            except Exception:
                old_start = 0
            old_block = [b[1:] for b in body if b[:1] in (" ", "-")]
            new_block = [b[1:] for b in body if b[:1] in (" ", "+")]
            # 在 expected 位置附近找匹配（容忍少量偏移）
            pos = None
            for off in range(0, len(src)):
                for cand in (old_start + off, old_start - off):
                    if cand >= 0 and src[cand:cand + len(old_block)] == old_block:
                        pos = cand
                        break
                if pos is not None:
                    break
            if pos is None:
                # 找不到旧内容：若新内容已经在了，说明这个补丁之前打过，跳过即可（保证可重复执行）
                if any(src[c:c + len(new_block)] == new_block for c in range(0, max(1, len(src) - len(new_block) + 1))):
                    continue
                raise RuntimeError("补丁上下文不匹配: %s (%s)" % (patch_path, head))
            src[pos:pos + len(old_block)] = new_block
            changed += 1
        open(target, "wb").write("\n".join(src).encode("utf-8", "surrogateescape"))
    return changed


def main():
    with tempfile.TemporaryDirectory() as tmp:
        print("[1/4] Dear ImGui %s" % IMGUI_TAG)
        with open_tar(SOURCES["imgui"], tmp) as t:
            print("  写入 %d 个文件" % extract_mapped(t, MAP_IMGUI))

        print("[2/4] AndroidSurfaceImgui-Enhanced @ %s" % AFAN_SHA[:7])
        with open_tar(SOURCES["afan"], tmp) as t:
            print("  写入 %d 个文件" % extract_mapped(t, MAP_AFAN))

        print("[3/4] LiquidGlass-Cpp @ %s" % GLASS_SHA[:7])
        with open_tar(SOURCES["glass"], tmp) as t:
            print("  写入 %d 个文件" % extract_glass(t))

    print("[4/4] 应用补丁")
    for fn in sorted(os.listdir(PATCHES)):
        if fn.endswith(".patch"):
            n = apply_patch(os.path.join(PATCHES, fn), JNI)
            print("  %s: %d 处" % (fn, n))
    print("依赖就绪。接着执行:  python3 native/gen_assets.py  然后  ./native/build.sh")


if __name__ == "__main__":
    main()