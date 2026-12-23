#!/usr/bin/env python3
"""Embed web/index.html into a C source file (array in flash)."""
import sys
from pathlib import Path


def main() -> None:
    if len(sys.argv) != 4:
        sys.exit("usage: embed_html.py <input.html> <output.c> <output.h>")
    src = Path(sys.argv[1]).read_bytes()
    out_c = Path(sys.argv[2])
    out_h = Path(sys.argv[3])
    out_c.parent.mkdir(parents=True, exist_ok=True)
    out_h.parent.mkdir(parents=True, exist_ok=True)

    lines = []
    lines.append('#include "dashboard_html.h"\n')
    lines.append("const unsigned char dashboard_html[] = {\n")
    for i in range(0, len(src), 16):
        chunk = src[i:i + 16]
        lines.append("  " + ",".join(f"0x{b:02x}" for b in chunk) + ",\n")
    lines.append("};\n")
    lines.append(f"const unsigned int dashboard_html_len = {len(src)}U;\n")
    out_c.write_text("".join(lines))
    out_h.write_text(
        "#ifndef DASHBOARD_HTML_H\n"
        "#define DASHBOARD_HTML_H\n"
        "extern const unsigned char dashboard_html[];\n"
        "extern const unsigned int dashboard_html_len;\n"
        "#endif\n"
    )


if __name__ == "__main__":
    main()
