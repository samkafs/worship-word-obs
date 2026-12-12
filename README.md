# Worship & Word for OBS

Lyrics and scripture inside OBS Studio, with no app switching. Works offline.

![Word tab with two translations side by side](docs/screenshot-word.png)

## What it does

**A "Worship and Word" dock** (Docks menu) with two tabs:

- **Worship (lyrics):** a song library with search across titles and lyrics, section chips (V1, V2, C, B…) to jump around, and slides of a whole stanza or 1 to 4 lines each. You can add, edit, delete and import songs as plain `.txt` files.
- **Word (scripture):** type a reference (`rom 8 28`, `John 3:16-17`, `1 Cor 13:4-7`, `Ps 23`) or search by words (`Jesus wept`, `in the beginning`). Pick a primary translation, and optionally a second one to show both side by side or stacked.
- **Preview before it goes live.** Selecting a slide or verse only previews it. **Enter** (or **On screen**) sends it to the program. The dock shows a PREVIEW card and an ON AIR card, and marks the live item with a red LIVE tag.
- **Keyboard:** Space = next, Backspace = back, Enter = show, B = blank, Esc = clear. In the search box, Up/Down move through the list. You can turn on "Next/Back also puts it on screen" from the gear menu for one-key operation.
- **Hotkeys** (Settings → Hotkeys, search "Worship & Word"): Next, Back, Show, Blank, Clear. These work with a Stream Deck or any keyboard shortcut.

**Two sources** (Sources → + ):

- **Lyrics Lower Third** and **Scripture Lower Third.** Each draws the live slide as a styled card, with these properties:
  - Background style: Light card (white), Dark card (black), Custom color card, Transparent (floating text), Custom background image (cover, contain or stretch)
  - Card opacity, drop shadow and shadow intensity, corner radius
  - Font, automatic or custom text color, left/center/right alignment
  - Red live dot, title/reference bar
  - Screen position (bottom center/left/right, middle, top, full screen), card width, max height, edge margin
  - Transition fade (ms), and a sample card for positioning
  - Scripture only: two-translation layout (side by side or stacked) and translation badges
  - Long text shrinks automatically to fit the card.

**Bibles:** the King James Version (KJV) and American Standard Version (ASV, 1901) are included. Both are public domain. Import more from the Word tab's gear menu as:
- **XML:** Zefania (`<XMLBIBLE><BIBLEBOOK bnumber><CHAPTER cnumber><VERS vnumber>`), OpenSong (`<bible><b n><c n><v n>`), Beblia (`<bible><testament><book number><chapter number><verse number>`)
- **JSON:** `[{name, chapters: [["v1", "v2"]]}]`, `{books: [{name, chapters: [{chapter, verses: [{verse, text}]}]}]}`, flat `[{book_name, chapter, verse, text}]`, or scrollmapper `resultset.row[].field`
- **TSV:** `Book<TAB>Chapter<TAB>Verse<TAB>Text`, one verse per line

Only display translations you are licensed to use. NIV, ESV, NKJV and similar need permission from the publisher or a license such as CCLI.

## Install

### Windows / macOS
Needs **OBS Studio 31 or newer**. Download the build for your OS from the GitHub Release or Actions run, then close OBS.
- **Windows:** the download is a zip that contains another zip. Unzip both. You get a folder named `worship-word` with `bin` and `data` inside. Copy that whole folder into `C:\ProgramData\obs-studio\plugins\` (create `plugins` if it doesn't exist; paste the path into File Explorer's address bar because ProgramData is hidden). You should end up with `C:\ProgramData\obs-studio\plugins\worship-word\bin\64bit\worship-word.dll`.
- **macOS:** unzip the download and double-click the `.pkg`. If macOS blocks it, right-click it and choose Open.
- Start OBS, then open **Docks → Worship and Word**.

### Linux (Ubuntu 24.04, OBS 30.x)
A prebuilt `worship-word.so` is in `linux-x86_64/`:
```bash
mkdir -p ~/.config/obs-studio/plugins/worship-word/bin/64bit
cp linux-x86_64/worship-word.so ~/.config/obs-studio/plugins/worship-word/bin/64bit/
cp -r data ~/.config/obs-studio/plugins/worship-word/
```

## First service setup
1. Open **Docks → Worship and Word**.
2. In the Worship tab, use the gear menu and pick **Add Lyrics Lower Third to current scene**. In the Word tab, pick **Add Scripture Lower Third to current scene**. Or add them from the Sources **+** menu.
3. Double-click each source to choose its style.
4. Put each source in the scenes where you want it, for example lyrics in "Worship" and scripture in "Sermon + Scripture".

Your songs and Bibles are kept in the plugin's config folder. Use the gear menu, then **Open songs folder** or **Open Bibles folder**, to see them:
- Windows: `%APPDATA%\obs-studio\plugin_config\worship-word\`
- macOS: `~/Library/Application Support/obs-studio/plugin_config/worship-word/`
- Linux: `~/.config/obs-studio/plugin_config/worship-word/`

## Song format
```
Title: Amazing Grace
Author: John Newton

[Verse 1]
Amazing grace! How sweet the sound
That saved a wretch like me!

[Chorus]
...
```
A blank line or a `[Label]` starts a new section. Sections without a label are named Verse 1, Verse 2 and so on.

## Getting Windows and macOS builds

This project uses the official [OBS plugin template](https://github.com/obsproject/obs-plugintemplate), so GitHub Actions can build it for you:

1. Create a GitHub repository and push this folder to its `main` branch.
2. GitHub Actions builds Windows, macOS and Ubuntu packages automatically. Download them from the run's **Artifacts**.
3. Push a tag such as `1.0.0` to get a draft GitHub Release with all three packages attached.

To build on your own computer instead:

| OS | Needs | Commands |
|---|---|---|
| Windows | Visual Studio 2022, CMake 3.28+ | `cmake --preset windows-x64` then `cmake --build --preset windows-x64` |
| macOS | Xcode 16, CMake 3.28+ | `cmake --preset macos` then `cmake --build --preset macos` |
| Ubuntu | `libobs-dev`, `qt6-base-dev`, CMake | `cmake --preset ubuntu-x86_64` then `cmake --build --preset ubuntu-x86_64` |

The Windows and macOS presets download the matching OBS sources, dependencies and Qt automatically (see `buildspec.json`).

## Tests
The Bible and song parsers have offline tests (Qt Core only, no OBS needed):
```bash
cmake -S tests -B build_tests && cmake --build build_tests && ./build_tests/ww-tests
```

## Not included yet
- Voice input (offline speech recognition that listens for references and song titles). The video shows this as a secondary input built on Whisper. It needs a speech model and a much larger build, so it's a good next step rather than part of this version.
- A ready-made scene collection (pre-service, worship, sermon, sermon + scripture, closing, standby). The sources work in any scenes you already have.

## License
GPL-2.0-or-later, the same as OBS Studio. KJV and ASV texts are public domain.
