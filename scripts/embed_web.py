"""Embed public web assets in flash before PlatformIO compiles sources."""
from pathlib import Path

Import("env")

root = Path(env.subst("$PROJECT_DIR"))
out = Path(env.subst("$BUILD_DIR")) / "generated_web"
out.mkdir(parents=True, exist_ok=True)
lines = ["#pragma once", "#include <Arduino.h>"]
for filename, symbol in [("index.html", "WEB_INDEX"), ("style.css", "WEB_STYLE"), ("app.js", "WEB_APP")]:
    data = (root / "data" / filename).read_bytes()
    lines.append(f"static const char {symbol}[] PROGMEM =")
    # Escaped string literals preserve UTF-8 bytes and avoid narrowing conversions.
    for start in range(0, len(data), 32):
        lines.append('    "' + ''.join(f'\\x{b:02x}' for b in data[start:start+32]) + '"')
    lines.append(";")
header = out / "web_assets.generated.h"
content = "\n".join(lines) + "\n"
if not header.exists() or header.read_text(encoding="utf-8") != content:
    header.write_text(content, encoding="utf-8")
env.Append(CPPPATH=[str(out)])
