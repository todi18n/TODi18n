# Fonts for words typed in Configuration Mode

The glyph languages (Hindi, Marathi, Bengali, Telugu, Tamil, Javanese, Korean) ship their words pre-rendered in `LANG.atlas`. A word the
player types in Configuration Mode has no such glyphs, so the game shapes it at run time with HarfBuzz and these fonts
(`LANG.lang` names the file in its `shape_font` line; `src/port/text/typing_shaper.cpp` does the shaping). The fonts are copied unmodified.
The importer (`tools/import_typing_language.py`, `tools/add_typing_shape_info.py`) copies them from the installed copy that todi18n draws with.

| File | Languages | Copyright | License |
|------|-----------|-----------|---------|
| `FreeSans.ttf` | hi, mr, bn | 2002-2020 GNU FreeFont contributors | GNU GPL 3 or later with the FreeFont special font exception (`GPL-3.txt`, text of the exception below) |
| `NotoSansTamil-Regular.ttf` | ta | 2012 Google Inc. | SIL Open Font License 1.1 (`OFL-1.1.txt`) |
| `NotoSansTelugu-Regular.ttf` | te | 2013 Google Inc. | SIL Open Font License 1.1 |
| `NotoSansJavanese-Regular.ttf` | jv | 2013 Google Inc. | SIL Open Font License 1.1 |
| `NanumGothic.ttf` | ko | 2011 NHN Corporation, designed by Sandoll Communications Inc. | SIL Open Font License 1.1 |

FreeFont's special exception, as embedded in the font: "As a special exception, if you create a document which uses this font, and embed
this font or unaltered portions of this font into the document, this font does not by itself cause the resulting document to be covered
by the GNU General Public License. This exception does not however invalidate any other reasons why the document might be covered by the
GNU General Public License." The font is a separate data file that the program reads; it is not linked into any executable.

The OFL fonts carry no Reserved Font Name. Replace a font by putting another file in this directory and changing the `shape_font` line of
the language (the file must cover the script; the shipped atlas glyphs stay as they are).
