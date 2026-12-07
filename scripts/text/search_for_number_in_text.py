import argparse
import re
import sys

# מילה שמורכבת אך ורק מספרות
NUMBER_WORD = re.compile(r"[0-9]+")


def line_has_number_word(line):
    # מפצלים לפי רווחים, וכל "מילה" נבדקת כולה
    return any(NUMBER_WORD.fullmatch(word) for word in line.split())

def strip_first_field(line, delimiter):
    # מחזיר את השורה בלי השדה הראשון.
    # delimiter=None: השדה הראשון הוא המילה הראשונה (מופרד ברווחים/טאב)
    parts = line.split(delimiter, 1)
    return parts[1] if len(parts) > 1 else ""


def main():
    parser = argparse.ArgumentParser(
        description="מדפיס שורות שיש בהן מילה שמורכבת אך ורק מספרות."
    )
    parser.add_argument("file", help="קובץ הטקסט לסריקה")
    parser.add_argument(
        "--skip-first-field",
        action="store_true",
        help="להתעלם מהשדה הראשון בכל שורה בבדיקה",
    )
    parser.add_argument(
        "--delimiter",
        default=None,
        help="התו שמפריד בין השדות (למשל '\\t' או ','). ברירת מחדל: רווחים/טאב",
    )
    args = parser.parse_args()

    delimiter = args.delimiter
    if delimiter == "\\t":
        delimiter = "\t"

    with open(sys.argv[1], encoding="utf-8") as f:
        for line_number, line in enumerate(f, start=1):
            text = line.rstrip("\r\n")
            to_check = strip_first_field(text, delimiter) if args.skip_first_field else text
            if line_has_number_word(to_check):
                line_reversed = line.rstrip("\n")[::-1]
                print(f"{line_number}: {line_reversed}")
                


if __name__ == "__main__":
    main()