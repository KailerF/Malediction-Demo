Malediction font sources and redistribution notices
==================================================

UnifrakturCook Bold: blackletter title and large headings.
Copyright (c) 2010 j. 'mach' wust; (c) 2009 Peter Wiegel.
Primary distribution: https://github.com/google/fonts/tree/main/ofl/unifrakturcook
License: SIL Open Font License 1.1, included in UnifrakturCook/OFL.txt.

Almendra Regular and Bold: readable medieval serif for body UI and buttons.
Copyright (c) 2011-2012 Ana Sanfelippo.
Primary distribution: https://github.com/google/fonts/tree/main/ofl/almendra
License: SIL Open Font License 1.1, included in Almendra/OFL.txt.

Original source TTF files are unmodified. No Windows font installation is needed.
All downloads, UE assets, previews and reports are stored on K:.
The fonts' original family names and their copyright/license notices are retained.
Distribute BOTH complete OFL notices with the game. Packaging should copy the
two family license directories into the delivered ThirdPartyNotices/Fonts folder.

Import: Tools/Import-Fonts.ps1 runs Tools/Import-Fonts.py in a hidden D3D11
editor session, using native UE FontFileImportFactory. UE 5.8 requires Slate's
font cache for FontFace imports; a Python commandlet cannot import this type.
The automated session exits after the script completes. It creates
runtime cached Canvas-compatible UFont assets and inline UFontFace payloads:

  /Game/Fonts/UnifrakturCook_Bold_Font.UnifrakturCook_Bold_Font
  /Game/Fonts/Almendra_Regular_Font.Almendra_Regular_Font
  /Game/Fonts/Almendra_Bold_Font.Almendra_Bold_Font

DrawText, GetTextSize and all text wrapping/centering must use the SAME chosen
UFont and scale. Keep the blackletter to titles/headings; use Almendra for small
text so ability descriptions, resource values and subtitles remain readable.
Never synthesize a third resource bar or use decorative glyphs for essential UI.

Canvas legacy source sizes: 144 for title; 64 for body/button variants. Runtime
FontCacheType is Runtime; faces are Inline, AutoLight hinting, Metrics layout.
Inline data means the packaged game does not depend on source TTFs or any font
installed on the player's machine. Add /Game/Fonts to DirectoriesToAlwaysCook.

Saved/Logs/font-import.json records source SHA256, English ASCII glyph coverage,
extended punctuation coverage, import settings and actual saved package sizes.

Verify-FontGlyphs.py checks current native source string glyphs against the
actual TTF Unicode maps, records source/font hashes, and checks printable ASCII.
Run it with the bundled K: Python interpreter; no additional libraries needed.
Verify-Fonts.ps1 lists the delivered pak, checks all six font packages and both
exact OFL notices, and records the checked pak SHA256. Final reports are saved in
Saved/FontReview/runtime-string-glyph-coverage.json and
Saved/Logs/font-package-coverage.json. Rendered font/layout inspection is recorded
separately in Saved/FontReview/visual-font-review-720p.json.
The same pak verification also checks all 70 expected project asset packages
(17 textures, 47 audio clips and 6 fonts) against the final source import report,
writing Saved/Logs/project-package-coverage.json. Three historical player
atlases remain cooked; the game loads 14 active textures.
