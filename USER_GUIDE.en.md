# User Guide — Lyric Conversion Tool, Qt edition (English)

> Status: 1.2.0-beta.9 acceptance build (pre-release) is out, including 1.1.1 and the UI rebuild (batches 1-4); real-device acceptance is still pending. This guide covers implemented features only.
> New in beta.9: startup splash shows a progress percentage; scrolling can be set per page and scrolling-text pages can be added (title and lyrics do not scroll, only the added page does); update checks include beta pre-releases; the preview edit box is larger with selectable font and size; default sizes are lyrics 100, title 120 (115 with an artist line); pinyin/English stroke is optional and off by default; group names match ProPresenter samples (主歌1/2/3); case transform fixed; empty lyrics / too-small text warn explicitly on export; bad PDFs report a clear error instead of going to OCR; Mac minimum is macOS 12. See the body sections for details.
> New in beta.8: every colour is selectable from a palette (preset palette + custom picker + hex kept); font size via dropdown + slider; title font via dropdown with each font previewing itself; Google captcha popup, section-end custom next-line input, and preview entry overflow fixed; advanced settings grouped; scrolling text object selectable (lyrics/title/next line/section label/custom notice) with speed/direction/repeat/fade; next-line stroke follow switch; export sanitisation and ProPresenter 21.4.2 alignment.
> New in beta.7: section labels are color-coded by type (per-type palette dropdown / custom color on the Sections page; group hotkeys via dropdown); next-line bottom clipping fixed; all text boxes expand with font size without clipping, and preview/export explicitly warn when auto-shrinking hurts readability (repaginate / split long lines); PDFs with subset fonts lacking ToUnicode fall back to OCR instead of garbled text; Google captcha can be solved in the system browser, then retry or skip. Section-end next line can show the next section, hide, or use custom text; stroke/shadow/gradient toggles default off; menu actions also appear at the top of each module; the font dropdown shows all fonts on first open; long operations (update/search/import/OCR/export/translate/sync/feedback) show a progress/result popup.
> Proofreading note: the five language versions were proofread for consistent terminology, not by native speakers. The tool connects to nine AI providers, but no usable credentials were available on this machine, so no AI proofreading was used this time.
> Items marked "real-device verification pending" are verified locally and in CI,
> not yet on real hardware; real-device behaviour is not guaranteed.
> Export targets ProPresenter 21.4.2. No .pro6. ProPresenter 7.16 is not considered.
>
> Other languages: [简体中文](USER_GUIDE.md) · [繁體中文](USER_GUIDE.zh-TW.md) ·
> [日本語](USER_GUIDE.ja.md) · [한국어](USER_GUIDE.ko.md)

---

## Quick start

On launch a splash screen shows the current stage plus a progress percentage (it only moves forward, reaching 100% before the main window opens), so a slow machine still shows that the app is starting.

1. Paste lyrics on the Import page, or import a file.
2. Fill in the title and artist.
3. Click "Clean and paginate".
4. Check each page in Pagination Preview.
5. Export .txt, .pro, or .pptx.

## The nine modules

### 1. Import

- Paste lyrics, paste from the clipboard, or import a file.
- Text, subtitles, and PDF text extraction are supported. Two-column text PDFs are ordered by column: the left column first, then the right, with spanning titles first and footers last.
- Image recognition keeps lyrics only. Fast recognition (tesseract, bundled Simplified Chinese + English, runs locally) is the default; real sheet music is pending real-device verification.
- Help → "OCR engine settings" can select Enhanced recognition (PaddleOCR, local; from 1.1.0 the program and models are bundled, or you can supply your own) or Cloud recognition (bring your own API endpoint and key; the image is uploaded only when you select it). If the selected engine is missing or unconfigured, fast recognition is used instead and you are told.
- Help → "OCR language packs" lists 29 packs: Simplified Chinese and English are bundled, the other 27 are optional downloads. After downloading, set the recognition language in engine settings, e.g. chi_tra+eng.
- Scanned PDFs (no text layer), and PDFs whose subset fonts lack ToUnicode (garbled text layer), are rendered to page images and recognised automatically: the pdftoppm renderer bundled with the app is used first, a system-installed one second; if neither exists you are told to install Poppler or export pages as images.
- Bad PDFs are not sent to OCR; they report a clear error instead: damaged/truncated (missing end marker), over 128 MB, or encrypted. Re-export or re-download, compress or split, or remove the password first.
- Search lyrics across the web. Direct connection first; if that fails, the backup route is used.
- Results from multiple sources are compared, and a recommended text is highlighted. Recommendation only — nothing is overwritten automatically.
- The real search service is pending real-device verification.
- The per-character pinyin and tone-mark switches are on this page.
- The switch for the title page following the longest-line rule of the whole song is on this page.
- The .txt, .pro, and .pptx export buttons are on this page.

### 2. Proofread

- Six cleanup switches; turn on what you need.
- Remove numbered-notation digit lines. Remove chord lines and sheet header information.
- Strip digits and symbols at line starts and ends. Remove spaces between Chinese characters only.
- Remove punctuation. Remove bracketed pinyin.
- Three tidy-up entries: sheet filtering + grouping, smart structure tidy-up, and smart cleanup.
- Convert to Simplified or Traditional Chinese, including phrase and Taiwan-usage word lists.
- 祢 is the same in Simplified and Traditional; it is never converted to 禰.

### 3. Split

- Maximum characters per page. Default 24.
- Maximum lines per page.
- Switch for generating a title page.
- Whole lines are placed on pages; lines are never split.

### 4. Font

- Lyric font size, based on a canvas height of 720, default 100; title default 120, or 115 with an artist line (matching the ProPresenter samples). Size is selectable: preset dropdown plus slider, or type a value; all three stay in sync.
- The canvas follows the output screen; font size scales proportionally.
- Pick a font from the system font list (each dropdown item previews in its own font, all fonts show on first open, and newly installed fonts are re-enumerated when you enter the Font/Style pages — no restart needed).
- Text colour via palette: preset palette, custom picker, or #rrggbb, all kept in sync; after applying a theme the palette shows the theme colour, not the old one. A hand-picked colour and a gradient override each other by whichever you set last, never silently.
- Stroke, shadow, and gradient switches default off and can be turned on on the Font page; pinyin and English stroke is a separate option, off by default (Advanced settings).
- Bold and italic switches.
- Left, right, or centre alignment.
- Line spacing multiplier.

### 5. Paragraph

- Paragraph list: rename, move up, move down, delete, add.
- Section recognition covers Intro, Verse, Pre-Chorus, Chorus, Post-Chorus, Bridge, Rap, Interlude, and Outro; a Rap section (1.1.0) forms its own group, with group hotkey R.
- Per-paragraph alignment and line spacing.
- Per-sentence formatting, one value for the whole line.
- Per-character formatting: pick line number, start character, end character, and colour.
- Per-character formatting for the title and for the artist.
- Per character you can set colour, bold/italic, size multiplier, and font.
- With a gradient, per-character colour gives way to the gradient; bold/italic, size, and font still apply.
- Real-device rendering is pending verification.

### 6. Style

- 34 slide themes. Select one, then click "Apply selected theme".
- Five decoration choices: none, top and bottom rules, left vertical rule, corner brackets 「」, border.
- Decorations scale with font size: arm length, line width, and spacing change together.
- Decorations follow the longest line of the whole song, so every page matches and nothing jumps between pages.
- Decorations expand automatically to enclose the text; if they still cannot fit, the font size shrinks automatically.
- Text never overflows the decoration or the canvas.
- Export .proTheme as one separate file per page, not a single bundle.
- The .proTheme has 15 example slides: title page, pinyin, translation, decorations, and every section (Verse/Chorus/Bridge/Rap and more) have example lines and styles (detailed in 1.1.0).
- Real-device .proTheme import is pending verification.
- Style templates: name and save, apply any time, delete when done.
- Templates survive restarts; see "Saving and persistence".

### 7. Translate · Pinyin

- Translate the current lyrics. 14 target languages: English, Japanese, Korean, Traditional Chinese, Simplified Chinese, Spanish, French, German, Russian, Portuguese, Italian, Arabic, Hebrew, and Greek.
- Nine AI providers to choose from (Gemini, Zhipu, Qwen, SiliconFlow, DeepSeek, Kimi, Doubao, OpenAI, Claude) and their models, endpoint editable; with no key, machine translation is used automatically.
- Direct connection first; if that fails, the backup route is used.
- When the service explicitly refuses (for example a wrong key), the backup route is not used.
- The real translation service is pending real-device verification.
- Pinyin is per-character, one syllable centred above each character.
- Long syllables shrink automatically so they do not overlap neighbours.
- Tone marks are optional and on by default. 祢 is read nǐ.
- 一 and 不 follow their tone-change readings.
- The Traditional-character pinyin table covers 15,440 characters.
- Pinyin and translation sit tight against the original text; the whole block stays inside the canvas.
- If it does not fit, the font size shrinks automatically. Nothing is cropped or overlapped.

### 8. Pagination Preview

- Page list on the left, WYSIWYG canvas on the right. Previous/next page, double-click to enlarge.
- Preview zoom adjustable as a percentage. Background image/video can be set.
- Shows the section name and decoration information.
- Shows the whole-block-inside-canvas check result. Right-click a page to set its theme.
- The edit panel on the right is larger: canvas and editor split with a draggable divider, and the text edit box is taller with larger type; on a small window (1024×640) the page scrolls instead of entries overflowing or overlapping. In per-character / per-sentence editing, font is a dropdown (self-previewing) and size is an absolute value from a dropdown plus slider — no typing font names or multipliers.
- Right-click a page to set its scrolling (follow song / this page scrolls / this page does not scroll) or to add a scrolling-text page after it; applying a theme or adding a scrolling page keeps you on the current page instead of jumping back to page one.
- Preview and export share the same geometry. Real-device rendering is pending verification.

### 9. Library

- Save the current song, load a selected song, delete a selected song.
- Category tree with multiple levels: add, rename, and delete categories.
- Search by title, artist, category, and lyrics.
- Search includes Simplified/Traditional variants: Simplified queries find Traditional songs, and vice versa.
- Export and import the library as .json.
- Interoperable with the Electron edition's library.
- Export to a folder, creating directories by category level.
- Folder export asks for copyright confirmation first; files are written only after you confirm.
- The library survives restarts; see "Saving and persistence".

## Menus

Menu order follows the app itself: File, Lyrics, Edit, View, Language, Help.

- ❓ hints in the interface (1.1.0): open one to see a short explanation of that setting or feature, without affecting your current editing.

- **File**: import file, recent files, export .txt/.pro/.pptx/.proTheme, import .pro, import theme style, export .probundle, print lyrics, quit.
- **Lyrics**: clean and paginate, the three tidy-up entries, copy paginated text, save to library, suspected-typo check, advanced settings, settings presets, load example.
- **Edit**: undo, redo, cut, copy, paste, select all, find, find and replace.
- **View**: switch among 5 interface themes (appearance only), preview zoom, present (output screen), preview background video, full screen.
- **Language**: switch the interface language — Simplified Chinese, Traditional Chinese, English, Japanese, Korean.
- **Help**: user guide, run log, check for updates, download update (verified automatically), feedback, my feedback/receipts, OCR language packs, OCR engine settings, GitHub library sync, central shared library, about. Update checks include beta pre-releases (a beta build can find a newer beta; a release outranks the same-number beta), connect directly first, and use the backup route only if that fails. Real-device verification pending.

## Export

- **.txt**: each page starts with a section-name line, the name only, no colon.
- Blank pages are not exported; pages without a section name get no extra line.
- When a .txt is imported again, the section name is treated as a lyric line. This is the settled format.
- **.pro**: a ProPresenter presentation with groups, transitions, and decorations.
- Pinyin, translation, and original text sit tight together, all inside the canvas.
- Text uses expand-to-fit, so descenders of p, g, and y are not cropped.
- Real-device import is pending verification.
- **.pptx**: a real PowerPoint file. The canvas ratio follows the selected output screen.
- Each page's notes contain the section name, song title, and page number.
- Real-device opening is pending verification.
- **.proTheme**: exported from the Style page, one file per page. The 15 slides include title page, pinyin, translation, decoration, and section examples (1.1.0), including the theme gradient.
- Group names match the ProPresenter samples: 主歌一/二/三 export as 主歌1/2/3 with the samples' shared group IDs and hotkeys (Verse A, Chorus C, and so on; your own colours/hotkeys win), and import normalises them back instead of creating duplicate groups.
- Case transform (upper / lower / capitalise) applies literally and no longer splits lyrics into one word or one character per line.
- Empty lyrics are not exported: with no valid lyric page (including control characters only) export fails with a clear message, creates no shell file, and never overwrites or deletes an existing file.
- Too-small text warns first: when a long line auto-shrinks to small/unreadable, preview and export say so and ask you to confirm; cancel to repaginate, split long lines, or reduce the base size instead of exporting silently.
- Real-device import is pending verification.

## Advanced settings and scrolling

- Advanced settings are organised into 8 groups: font effects; paragraphs and margins; title page; shape and next line; section labels; transitions and scrolling; CCLI; arrangements and timeline. After saving, related controls such as the Font page reflect the values back.
- The scrolling-text object is selectable — lyrics, title, next line, section label, custom notice — each with its own switch; speed, direction, repeat, repeat distance, left/right fade, and start-off-screen are all selectable.
- Per-page scrolling: right-click three modes (follow song / this page scrolls even if song-wide scrolling is off / this page does not scroll even if it is on; word-by-word reveal does not override an explicit no-scroll), or write e.g. 2,4-6 / !3 in Advanced settings (page numbers include the title page).
- Scrolling-text pages: add one after a page from the right-click menu, or write one "page|text" line each in Advanced settings. Title and lyrics do not scroll; only the added page does, without turning on song-wide scrolling. Long text keeps its size and scrolls instead of shrinking; in .pptx it becomes a static page; the next-line hint never points at a scrolling page.

## Title page, two modes

- Default mode: the title page follows the longest-line rule of the whole song.
- Its decoration size matches the lyric pages; the whole song is consistent.
- Non-following mode: the title page computes decoration size from its own text.
- Both modes prevent overflow and use expand-to-fit text.
- In both modes, style attributes stay in sync with the lyric pages: font, colour, gradient, stroke, shadow.
- The switch is on the Import page.

## Saving and persistence

- Settings save automatically and survive restarts.
- Style templates save automatically and survive restarts.
- The library saves automatically and survives restarts.
- Settings presets can be saved and applied.
- Keys are stored separately on this device, never enter settings presets or the library, and are never shown back or logged.

## Network tools

- Search, translation, and cloud recognition connect directly first. Cloud recognition uploads images only when you select it; fast and enhanced recognition run locally and never upload.
- If the direct connection fails, the backup route is used.
- An explicit refusal from the service does not fall back to the backup route.
- Logs never record song titles, lyrics, or search terms.

## Unsigned app notice (1.1.0)

- On Windows, SmartScreen may appear on first run: click "More info", then "Run anyway".
- On Mac the minimum is macOS 12 (packaged that way from the unreleased build on; the beta.8 Mac package in practice requires macOS 15, so systems below 15 cannot open beta.8 — please wait for the next build). Drag the app to Applications, then right-click it and choose "Open" the first time (double-clicking is blocked by Gatekeeper).
- A Mac "damaged" message is usually the quarantine flag: run `xattr -cr "/Applications/Pro Pages tool.app"` in Terminal, then right-click to open.
- Real-device installation and rendering on Windows and Mac are pending verification.

## New in 0.2.0 / 0.3.0

- WYSIWYG preview, completed menus, autosave, drag-and-drop import, recent files, window memory, find and replace.
- Search body fetching with multi-source comparison, multi-provider AI translation, GitHub library sync, central shared library, verified update downloads, feedback receipts, OCR language packs, draft recovery, printing.

## New in 0.4.0

- Advanced settings (Lyrics menu): stroke, shadow, gradient, character/paragraph spacing, margins, case transform, separate title font, background shape, line-by-line reveal, next line, section label colors/hotkeys, transition, media, scrolling text, CCLI, arrangements (one per line: Name=Group1,Group2; empty = default Master) and timeline (duration/loop/timecode/cues, one per line: seconds,page,name). Importing a .pro with arrangements/timeline fills these back in.
- Per-page theme: right-click a page in the preview list and choose its theme; saved with the song in the library.
- Import/export: import .pro, import theme styles, export .probundle from the File menu.
- Background video: pick an MP4/MOV in the View menu; it loops in preview and is bundled on export (over 100 MB it is left out of .probundle).
- Present: View menu "Present" or F5; choose the output screen, full-screen paging, Esc to exit.
- Semantic check: typo suggestions only, never auto-applied.
- Settings presets: save/apply/delete, with a new-song default.
- Pagination modes: by chars+lines / lines only / chars only, by section / continuous fill, section label as tag on/off.
- Offline: import, pagination, export, library and presenting work offline; search, translation and updates need a network.

## New in 1.1.0

- Enhanced recognition (PaddleOCR) bundled: program and models ship with the installer and run locally, never uploading images; supplying your own program and models still works.
- Cloud recognition with your own API: enter your own service's API endpoint and key; images upload only when you manually select cloud recognition, and the key stays on this device.
- ❓ hints: open a ❓ in the interface for a short explanation.
- Rap sections: Rap is recognised as its own section and group, with group hotkey R; the full section list covers Intro, Verse, Pre-Chorus, Chorus, Post-Chorus, Bridge, Interlude, and Outro.
- Detailed .proTheme: the 15 example slides now cover the title page, pinyin, translation, decorations, and example lines and styles for every section.

## New in 1.1.1

- Search: irrelevant results are filtered, query variants retry automatically, and relevant candidates fetch body text for comparison; each source shows its failure reason and next step live.
- Long operations: stage, progress, elapsed time and download speed show at the bottom; green on success, red on failure.
- Menus are grouped into submenus.
- Central shared library: upload the current song after ticking sharing consent; sync state shows synced/pending/conflict. Uploaded entries cannot be updated in place or deleted.
- Font page has a color swatch and live preview; style themes have thumbnails with selection preview; split changes preview paging live, and font size is set on the Font page.
