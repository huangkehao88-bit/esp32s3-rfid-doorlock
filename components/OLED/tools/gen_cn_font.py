# -*- coding: utf-8 -*-
"""
SSD1306 16x16 中文字模生成器
用法：python gen_cn_font.py
输出：oledfont_cn.h
新增汉字：把字加进下面 CHARS，重新运行本脚本即可。
"""
from PIL import Image, ImageFont, ImageDraw

FONT_PATH = r"C:\Windows\Fonts\simhei.ttf"
FONT_SIZE = 16
OUT_HEADER = "oledfont_cn.h"

# 初始字库：门禁场景常用字。后续要显示别的汉字，往这里加，重新生成。
CHARS = "门禁刷卡开锁拒绝录卡删卡等待时长亮度成功失败欢迎无效卡片钥匙确认已满暂无贴近验证提示请号已存在找到模式名序授权单未"

W = 16
H = 16


def render_bitmap(ch):
    img = Image.new("1", (W, H), 0)
    font = ImageFont.truetype(FONT_PATH, FONT_SIZE)
    draw = ImageDraw.Draw(img)
    bbox = draw.textbbox((0, 0), ch, font=font)
    w = bbox[2] - bbox[0]
    h = bbox[3] - bbox[1]
    x = (W - w) // 2 - bbox[0]
    y = (H - h) // 2 - bbox[1]
    draw.text((x, y), ch, font=font, fill=1)
    px = img.load()

    # SSD1306 列模：每个字节一列 8 个点，bit0=最上行；共 2 页 x 16 列 = 32 字节
    glyph = []
    for page in range(2):
        for col in range(W):
            byte = 0
            for row in range(8):
                y = page * 8 + row
                if px[col, y]:
                    byte |= 1 << row
            glyph.append(byte)
    return glyph


def main():
    items = []
    for ch in CHARS:
        if ch.isspace():
            continue
        code = ord(ch)
        glyph = render_bitmap(ch)
        items.append((ch, code, glyph))

    lines = []
    lines.append("#ifndef __OLED_FONT_CN_H_")
    lines.append("#define __OLED_FONT_CN_H_")
    lines.append("")
    lines.append("#include <stdint.h>")
    lines.append("")
    lines.append("/* 16x16 中文字库：列模，每字 32 字节（2 页 x 16 列），bit0=最上行 */")
    lines.append("typedef struct {")
    lines.append("    uint32_t code;")
    lines.append("    uint8_t  glyph[32];")
    lines.append("} oled_cn_font_t;")
    lines.append("")
    lines.append("static const oled_cn_font_t oled_cn_font_table[] = {")
    for ch, code, glyph in items:
        g = ", ".join("0x%02X" % b for b in glyph)
        lines.append('    { 0x%04X, { %s } },   /* %s */' % (code, g, ch))
    lines.append("};")
    lines.append("")
    lines.append("#define OLED_CN_FONT_COUNT  (sizeof(oled_cn_font_table) / sizeof(oled_cn_font_table[0]))")
    lines.append("")
    lines.append("#endif")
    lines.append("")

    with open(OUT_HEADER, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("generated %d chinese glyphs -> %s" % (len(items), OUT_HEADER))


if __name__ == "__main__":
    main()
