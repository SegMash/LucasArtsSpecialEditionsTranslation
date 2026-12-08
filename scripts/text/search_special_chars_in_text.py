#!/usr/bin/env python3
"""מדפיס את מספרי השורות (מ-1) שמכילות לפחות אחד מהתווים:
U+05BE (מקף עברי) ו-U+05D0 עד U+05EA (האותיות א' עד ת').

שימוש:
    python find_hebrew_lines.py קובץ.txt
    python find_hebrew_lines.py קובץ.txt --show     # מדפיס גם את תוכן השורות
    cat קובץ.txt | python find_hebrew_lines.py      # קריאה מ-stdin
"""

import argparse
import re
import sys

# U+05BE ואחריו הטווח U+05D0..U+05EA
HEBREW_PATTERN = re.compile("[\u05BE-\u05BE]")


def find_lines(lines):
    """מחזיר רשימת (מספר_שורה, טקסט) לכל שורה שמכילה תו מהקבוצה."""
    return [
        (num, line.rstrip("\n"))
        for num, line in enumerate(lines, start=1)
        if HEBREW_PATTERN.search(line)
    ]


def main():
    parser = argparse.ArgumentParser(description="מצא שורות שמכילות תווים עבריים.")
    parser.add_argument("path", nargs="?", help="נתיב לקובץ (ברירת מחדל: stdin)")
    parser.add_argument("--show", action="store_true", help="הצג גם את תוכן השורות")
    parser.add_argument("--encoding", default="utf-8", help="קידוד הקובץ (ברירת מחדל: utf-8)")
    args = parser.parse_args()

    if args.path:
        with open(args.path, encoding=args.encoding, errors="replace") as f:
            matches = find_lines(f)
    else:
        sys.stdin.reconfigure(encoding=args.encoding, errors="replace")
        matches = find_lines(sys.stdin)

    for num, text in matches:
        print(f"{num}: {text}" if args.show else num)


if __name__ == "__main__":
    main()