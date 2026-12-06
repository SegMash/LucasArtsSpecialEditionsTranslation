# Monkey Island 1 SE — `monkey1.hints` format & translation tools

These scripts extract the hint texts from `monkey1.hints` (Monkey Island 1
Special Edition, 2009) and inject translated strings back, rebuilding the file
so that Hebrew (or any language) strings of a **different byte length** work
correctly.

## File structure (reverse-engineered)

All integers are 32-bit little-endian.

```
offset 0x0000 : uint32  count     = 242      (number of hint triggers)
offset 0x0004 : uint32  recsize   = 12       (size of a hint record)
offset 0x0008 : header / pointer region  .... up to 0x000c250
offset 0xc250 : text pool  ....            up to EOF   (TEXT_START)
```

### Text pool (`0xc250` .. EOF)
A flat sequence of **NUL-terminated strings**. Every string starts at a
**16-byte aligned** file offset and is padded with `0x00` up to the next
16-byte boundary. The strings are stored **in file order**; the game reads
groups of them by byte offset + count, so **order must be preserved**.

There are **5 languages** (English, French, German, Italian, Spanish). The pool
stores every hint's text for all languages, grouped together per hint. In the
shipped German-inclusive file there are **2585 strings**.

### Pointers (header / pointer region)
The header region contains many 32-bit values. A value `V` that references text
satisfies:

```
file_offset = V + STR_BASE        where STR_BASE = 0xabac
```

and `file_offset` is the start of a string in the text pool. (The first string
`"You need to use the root beer…"` is at `0xc250`; its pointer is
`0xc250 - 0xabac = 0x16a4`.) Non-pointer fields (counts, hint-graph indices,
`0xffffffff` separators, etc.) simply do not satisfy the equation, so they are
left untouched.

## How the rebuild works

Because pointers store `file_offset - STR_BASE`, when the text pool is rebuilt
at a new size every pointer value is recomputed from the **old** string offset
to the **new** string offset:

1. Parse all strings `{old_offset, raw}`.
2. Apply translations (only the indices present in the translation file),
   encoding each translated string with `HEBREW_TO_CODE`.
3. Rebuild the pool, keeping the exact same order and 16-byte alignment, and
   record `old_offset -> new_offset` for every string start.
4. In the header region, rewrite every `V` for which `V + STR_BASE` is an old
   string start to `new_offset - STR_BASE`. Counts and all other bytes are
   unchanged, so the game reads the right number of strings from the right
   (moved) location.

A **no-translation round trip reproduces the original file byte-for-byte**,
which validates the model.

## Usage

### 1. Extract

```
python extract_hints.py monkey1.hints hints_strings.txt hints_german.txt
```

* `hints_strings.txt` — every string:
  `index <TAB> offset <TAB> lang <TAB> score <TAB> text`
* `hints_german.txt` — only the strings detected as German, in the form
  `index <TAB> german_text` — this is what you translate.

> Language detection is heuristic (dictionary words + accented characters).
> It is ~correct but not perfect; review `hints_strings.txt` if in doubt.

### 2. Translate

Create a UTF-8 text file with one entry per line, using **the same index**:

```
2<TAB>Hebrew text for string 2
9<TAB>Hebrew text for string 9
```

Lines starting with `#` and blank lines are ignored. Only indices you provide
are replaced; everything else is left byte-identical.

### 3. Inject

```
python inject_hints.py monkey1.hints hebrew_translations.txt monkey1.new.hints
```

* Translated text is encoded with the game's **custom single-byte Hebrew
  encoding** — the same `HEBREW_TO_CODE` table used everywhere else
  (`scripts/fonts/hebrew_mapping.py`), loaded automatically. No `--encoding`
  flag is needed.
* Per character:
  * a Hebrew letter → its `HEBREW_TO_CODE` byte,
  * an ASCII character (space, punctuation, digits) → its own byte,
  * any character with no mapping → skipped with a warning listing its code
    point (add it to `HEBREW_TO_CODE` if it should render).
* Output ends right after the last string's NUL, matching the original style.

## Notes for Hebrew

* The hint strings are encoded with `HEBREW_TO_CODE` (codes in the 0xBF–0xF4
  range, plus ASCII space/punctuation), consumed by the patched font exactly
  like the UI text (`scripts/text/inject_translation_mi1.py`). If your hint
  renderer applies a specific visual/RTL order, do that transformation on the
  strings **before** writing the translation file — the injector only maps
  characters to their glyph codes and preserves byte order as given.
* Hebrew strings may be longer than the German ones; because the file is fully
  rebuilt and pointers remapped, length differences are handled automatically.
  Just make sure the individual string still fits the on-screen hint box.
