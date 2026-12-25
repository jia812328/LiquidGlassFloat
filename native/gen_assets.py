#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
gen_assets.py — 把字体 / 头像打包成 C 数组头文件（仓库不分发这两个二进制文件，请自备有授权的素材）

  native/assets/fonts/app.ttf   ->  native/jni/include/fonts/font_data.h   (font_v / font_v_size)
  native/assets/avatar.png      ->  native/jni/include/picture/avatar.h     (avatar_png)
  也可以直接指定路径：
     python3 native/gen_assets.py --font /path/to/xxx.ttf --avatar /path/to/xxx.png

头像可以不给（--no-avatar），缺省时悬浮窗会自动跳过头像绘制；
字体不给也能编过，只是中文会显示成方块（退回 ImGui 默认字体）。
只依赖 Python 3 标准库。
"""
import argparse
import glob
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
JNI = os.path.join(HERE, "jni")
ASSETS = os.path.join(HERE, "assets")


def parse_args():
    p = argparse.ArgumentParser(description="打包字体/头像为 C 头文件")
    p.add_argument("--font", default=None, help="TTF/OTF 字体路径（默认找 native/assets/fonts/*.ttf|otf）")
    p.add_argument("--avatar", default=None, help="头像 PNG/JPG 路径（默认 native/assets/avatar.*）")
    p.add_argument("--no-avatar", action="store_true", help="不生成头像头文件")
    p.add_argument("--no-font", action="store_true", help="不生成字体头文件")
    return p.parse_args()


def first_existing(patterns):
    for pat in patterns:
        hit = sorted(glob.glob(pat))
        if hit:
            return hit[0]
    return None


def gen_font(src, dst):
    data = open(src, "rb").read()
    n = len(data)
    words = struct.unpack("<%dI" % (n // 4), data[: n // 4 * 4])
    pad = n % 4
    lines = [
        "// 由 native/gen_assets.py 自动生成，勿手改；来源字体文件: %s (%d 字节)" % (os.path.basename(src), n),
        "#pragma once",
        "static const unsigned int font_v_size = %d;" % n,
        "static const unsigned int font_v[%d] = {" % (len(words) + (1 if pad else 0)),
    ]
    for i in range(0, len(words), 12):
        lines.append("    " + ", ".join("0x%08x" % w for w in words[i:i + 12]) + ",")
    if pad:
        tail = data[n - pad:] + b"\0" * (4 - pad)
        lines.append("    0x%08x," % struct.unpack("<I", tail)[0])
    lines.append("};")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "w", encoding="utf-8").write("\n".join(lines) + "\n")
    print("字体  -> %s  (%d 字节)" % (os.path.relpath(dst, HERE), n))


def gen_avatar(src, dst):
    data = open(src, "rb").read()
    lines = [
        "// 由 native/gen_assets.py 自动生成，勿手改；来源图片: %s (%d 字节)" % (os.path.basename(src), len(data)),
        "#pragma once",
        "static const unsigned char avatar_png[] = {",
    ]
    for i in range(0, len(data), 20):
        lines.append("    " + ",".join("0x%02x" % b for b in data[i:i + 20]) + ",")
    lines.append("};")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "w", encoding="utf-8").write("\n".join(lines) + "\n")
    print("头像  -> %s  (%d 字节)" % (os.path.relpath(dst, HERE), len(data)))


def main():
    a = parse_args()
    did = False

    if not a.no_font:
        src = a.font or first_existing([os.path.join(ASSETS, "fonts", "*.ttf"),
                                        os.path.join(ASSETS, "fonts", "*.otf")])
        if src and os.path.exists(src):
            gen_font(src, os.path.join(JNI, "include", "fonts", "font_data.h"))
            did = True
        else:
            print("未找到字体文件（native/assets/fonts/app.ttf），跳过；中文将回退默认字体。")

    if not a.no_avatar:
        src = a.avatar or first_existing([os.path.join(ASSETS, "avatar.png"),
                                          os.path.join(ASSETS, "avatar.jpg"),
                                          os.path.join(ASSETS, "avatar.jpeg")])
        if src and os.path.exists(src):
            gen_avatar(src, os.path.join(JNI, "include", "picture", "avatar.h"))
            did = True
        else:
            print("未找到头像图片（native/assets/avatar.png），跳过；悬浮窗会自动不画头像。")

    if not did:
        print("没有生成任何素材头文件。")
    return 0


if __name__ == "__main__":
    sys.exit(main())