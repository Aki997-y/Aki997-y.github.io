#!/usr/bin/env python3
"""把 app/ 里的网页、图标、manifest 打包成固件用的 webui.h。
修改 app/index.html 之后运行：python3 tools/build_webui.py"""
from pathlib import Path

root = Path(__file__).resolve().parent.parent
app = root / "app"
out = root / "firmware" / "IrLightRemote" / "webui.h"

html = (app / "index.html").read_text(encoding="utf-8")
manifest = (app / "manifest.json").read_text(encoding="utf-8")
png = (app / "icon.png").read_bytes()
for name, s in (("index.html", html), ("manifest.json", manifest)):
    assert ")rawliteral\"" not in s, f"{name} 里不能出现 )rawliteral\""

lines = [",".join(f"0x{b:02x}" for b in png[i:i + 16]) + "," for i in range(0, len(png), 16)]
out.write_text(
    "// 自动生成，请勿手改：修改 app/ 下的文件后运行 tools/build_webui.py\n"
    "#pragma once\n#include <Arduino.h>\n\n"
    f'const char INDEX_HTML[] PROGMEM = R"rawliteral({html})rawliteral";\n\n'
    f'const char MANIFEST_JSON[] PROGMEM = R"rawliteral({manifest})rawliteral";\n\n'
    f"const uint8_t ICON_PNG[] PROGMEM = {{\n" + "\n".join(lines) + "\n};\n",
    encoding="utf-8",
)
print(f"wrote {out} ({len(html)} B html, {len(png)} B icon)")
