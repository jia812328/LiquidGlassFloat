# assets —— 自备素材放这里（不入库）

| 放什么 | 路径 | 说明 |
|---|---|---|
| 中文字体 | `native/assets/fonts/app.ttf`（或 `.otf`） | 必须是你拥有合法授权的字体；不提供时中文会回退成方块 |
| 头像 | `native/assets/avatar.png`（或 `.jpg`） | 建议 256×256 圆形透明 PNG；不提供时悬浮窗不画头像 |

放好后执行：

```bash
python3 native/gen_assets.py
# 或者显式指定：python3 native/gen_assets.py --font xxx.ttf --avatar yyy.png
```

脚本会生成 `native/jni/include/fonts/font_data.h` 和 `native/jni/include/picture/avatar.h`。
