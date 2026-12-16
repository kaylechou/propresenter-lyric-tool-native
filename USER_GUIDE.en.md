# User Guide — Lyric Conversion Tool, Qt edition (English)

> Status: 0.1.0 pre-release (test build). This guide covers implemented features only.
> Items marked "real-device verification pending" are verified locally and in CI,
> not yet on real hardware; real-device behaviour is not guaranteed.
> Export targets ProPresenter 21.4.2. No .pro6. ProPresenter 7.16 is not considered.
>
> Other languages: [简体中文](USER_GUIDE.md) · [繁體中文](USER_GUIDE.zh-TW.md) ·
> [日本語](USER_GUIDE.ja.md) · [한국어](USER_GUIDE.ko.md)

---

## Quick start

1. Paste lyrics on the Import page, or import a file.
2. Fill in the title and artist.
3. Click "Clean and paginate".
4. Check each page in Pagination Preview.
5. Export .txt, .pro, or .pptx.

## The nine modules

### 1. Import

- Paste lyrics, paste from the clipboard, or import a file.
- Text, subtitles, and PDF text extraction are supported.
- Image recognition keeps lyrics only. The recognition component ships in the package and is verified in CI; real sheet music is pending real-device verification.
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

- Lyric font size, based on a canvas height of 720.
- The canvas follows the output screen; font size scales proportionally.
- Pick a font from the system font list.
- Text colour as #rrggbb.
- Bold and italic switches.
- Left, right, or centre alignment.
- Line spacing multiplier.

### 5. Paragraph

- Paragraph list: rename, move up, move down, delete, add.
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
- Real-device .proTheme import is pending verification.
- Style templates: name and save, apply any time, delete when done.
- Templates survive restarts; see "Saving and persistence".

### 7. Translate · Pinyin

- Translate the current lyrics. 14 target languages (English, Japanese, Korean, Traditional Chinese and more).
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

- View page by page: previous page, next page.
- Preview font size adjustable as a percentage.
- Shows the section name and decoration information.
- Shows the whole-block-inside-canvas check result.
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

- **File**: import file, export .txt, export .pro, export .pptx, quit.
- **Lyrics**: no menu items yet; the features live on the nine module pages.
- **Edit**: no menu items yet; the features live on the nine module pages.
- **View**: switch among 5 interface themes. Appearance only; slide styles are untouched.
- **Language**: switch the interface language — Simplified Chinese, Traditional Chinese, English, Japanese, Korean.
- **Help**: check for updates and send feedback. Update checks query GitHub Releases directly, using the backup route only if the direct connection fails; a new version is only announced — download it manually from the release page, nothing downloads or installs automatically. Feedback opens a pre-filled GitHub Issue page in your browser for you to confirm and submit; the app stores no account credentials. Real-device verification pending.

## Export

- **.txt**: each page starts with a section-name line, the name only, no colon.
- Blank pages are not exported; pages without a section name get no extra line.
- When a .txt is imported again, the section name is treated as a lyric line. This is the settled format.
- **.pro**: a ProPresenter presentation with groups, transitions, and decorations.
- Pinyin, translation, and original text sit tight together, all inside the canvas.
- Text uses expand-to-fit, so descenders of p, g, and y are not cropped.
- Real-device import is pending verification.
- **.pptx**: a real PowerPoint file, 16:9.
- Each page's notes contain the section name, song title, and page number.
- Real-device opening is pending verification.
- **.proTheme**: exported from the Style page, one file per page.
- Real-device import is pending verification.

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
- Keys are never written to the settings file.

## Network tools

- Search and translation connect directly first.
- If the direct connection fails, the backup route is used.
- An explicit refusal from the service does not fall back to the backup route.
- Logs never record song titles, lyrics, or search terms.

## Unsigned app notice

- On Windows, SmartScreen may appear on first run: click "More info", then "Run anyway".
- On Mac, right-click the app and choose "Open" the first time.
- A Mac "damaged" message is usually the quarantine flag: run `xattr -cr` with the app path in Terminal, then right-click to open.
- Real-device installation and rendering on Windows and Mac are pending verification.

## New in 0.4.0

- Advanced settings (Lyrics menu): stroke, shadow, gradient, character/paragraph spacing, margins, case transform, separate title font, background shape, line-by-line reveal, next line, section label colors/hotkeys, transition, media, scrolling text, CCLI.
- Per-page theme: right-click a page in the preview list and choose its theme; saved with the song in the library.
- Import/export: import .pro, import theme styles, export .probundle from the File menu.
- Background video: pick an MP4/MOV in the View menu; it loops in preview and is bundled on export (over 100 MB it is left out of .probundle).
- Present: View menu "Present" or F5; choose the output screen, full-screen paging, Esc to exit.
- Semantic check: typo suggestions only, never auto-applied.
- Settings presets: save/apply/delete, with a new-song default.
- Pagination modes: by chars+lines / lines only / chars only, by section / continuous fill, section label as tag on/off.
- Offline: import, pagination, export, library and presenting work offline; search, translation and updates need a network.
