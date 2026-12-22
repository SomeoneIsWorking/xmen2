#!/usr/bin/env python3
"""Write the port's own UI files into one C++ source, built into the program.

    embed_ui_resources.py OUTPUT.cpp FILE...

src/ui/ui_resources.h is the table's owner. A file is served by its own name.
"""

import sys
from pathlib import Path

BYTES_PER_LINE = 64


def literal(data: bytes) -> str:
    # Octal escapes stop after three digits, so a digit may follow one.
    return "\n".join(
        '    "%s"' % "".join("\\%03o" % byte for byte in data[at:at + BYTES_PER_LINE])
        for at in range(0, len(data), BYTES_PER_LINE))


def main(argv: list[str]) -> int:
    output, files = Path(argv[0]), [Path(name) for name in argv[1:]]
    parts = ["/* Written by tools/embed_ui_resources.py. */\n"
             '#include "ui_resources_data.h"\n\n'
             "namespace x2::ui {\nnamespace {\n"]
    rows = []
    for index, path in enumerate(files):
        data = path.read_bytes()
        if not data:
            raise SystemExit(f"embed_ui_resources: {path} is empty")
        parts.append(f"const char k_{index}[] =\n{literal(data)};\n")
        rows.append(f'    {{"{path.name}", k_{index}, {len(data)}u}},\n')
    parts.append("} // namespace\n\nconst UiResourceRow kUiResources[] = {\n"
                 + "".join(rows) + "};\nconst std::size_t kUiResourceCount = "
                 f"{len(rows)};\n\n}} // namespace x2::ui\n")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("".join(parts))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
