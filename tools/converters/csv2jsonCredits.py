#!/usr/bin/env python3
"""Convert the team credits CSV (Name,Contribution Area) into assets/db credits JSON.

Usage: csv2jsonCredits.py <credits.csv> <credits.json>

Names and roles are converted to characters the DS font can draw (see to_font_text):
any alphabet is transliterated to ASCII with anyascii, emoji and other symbols are
dropped, and ASCII the font has no glyph for is swapped for the closest one it has.
Sections appear in the order their role first appears in the CSV; names keep CSV order.
A person listed under several roles appears in each of those sections.
"""

import csv
import json
import re
import sys
import unicodedata

from anyascii import anyascii

# Characters the cosmetica font has glyphs for (ASCII 32-126 minus \ ^ ` |).
RENDERABLE = set(map(chr, range(32, 127))) - set("\\^`|")

# ASCII characters the font has no glyph for -> closest one it has ("" = drop).
FONT_GAPS = str.maketrans({"|": "/", "\\": "/", "`": "'", "^": ""})

# Scripts whose transliteration is a guess (Han has several readings, Arabic and Hebrew
# omit vowels), so the result should be checked with the person.
UNRELIABLE_SCRIPTS = ("CJK UNIFIED IDEOGRAPH", "ARABIC", "HEBREW")


def to_font_text(text: str) -> tuple[str, list[str], bool]:
    """Return (drawable text, dropped characters, whether the spelling should be checked)."""
    out, dropped, check = [], [], False
    for c in unicodedata.normalize("NFC", text):
        if unicodedata.category(c) in (
            "So",
            "Cs",
            "Co",
            "Cn",
        ):  # emoji, symbols, unassigned
            dropped.append(c)
            continue
        if not c.isascii() and unicodedata.name(c, "").startswith(UNRELIABLE_SCRIPTS):
            check = True
        converted = anyascii(c).translate(FONT_GAPS)
        if (not converted and not c.isspace()) or any(
            ch not in RENDERABLE for ch in converted
        ):
            dropped.append(c)
            continue
        out.append(converted)
    result = "".join(out)
    if dropped:  # tidy up what dropping left behind, e.g. "Zoe (🎵)" -> "Zoe"
        result = re.sub(r"\(\s*\)|\[\s*\]", "", result)
    return re.sub(r"\s+", " ", result).strip(), dropped, check


def main(src: str, dst: str) -> None:
    sections: dict[str, list[str]] = {}
    with open(src, newline="", encoding="utf-8-sig") as f:
        for line, row in enumerate(csv.DictReader(f), start=2):
            raw_name = (row.get("Name") or "").strip()
            raw_role = (row.get("Contribution Area") or "").strip()
            if not raw_name and not raw_role:
                continue  # blank line
            name, name_dropped, name_check = to_font_text(raw_name)
            role, role_dropped, role_check = to_font_text(raw_role)
            for raw, conv, dropped, check in (
                (raw_name, name, name_dropped, name_check),
                (raw_role, role, role_dropped, role_check),
            ):
                if dropped:
                    print(
                        f"warning: line {line}: dropped {' '.join(sorted(set(dropped)))} "
                        f"from '{raw}'",
                        file=sys.stderr,
                    )
                if check:
                    print(
                        f"note: line {line}: '{raw}' became '{conv}', check the spelling",
                        file=sys.stderr,
                    )
            if not name or not role:
                print(
                    f"warning: line {line}: skipped, nothing drawable left in "
                    f"'{raw_name}' / '{raw_role}'",
                    file=sys.stderr,
                )
                continue
            names = sections.setdefault(role, [])
            if name not in names:
                names.append(name)

    out = {"sections": [{"title": t, "names": n} for t, n in sections.items()]}
    with open(dst, "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=2)
        f.write("\n")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
