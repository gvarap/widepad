# WidePad

A small, fast rich text editor for Windows, in the style of WordPad.

WidePad opens quickly, lets you use as much of the window for writing as you like, and starts every new file with the font and size you chose. It is a new program written from scratch, not a copy of Microsoft's WordPad.

![WidePad with a small table and the Table menu open](WidePad-screenshot.png)

- [Download and install](#download-and-install)
- [How to use it](#how-to-use-it)
- [Keyboard shortcuts](#keyboard-shortcuts)
- [Update or uninstall](#update-or-uninstall)
- [What it doesn't do, and what isn't tested yet](#what-it-doesnt-do-and-what-isnt-tested-yet)
- [Build it from source](#build-it-from-source)
- [License](#license)

## Download and install

You need 64-bit Windows 10 or 11. You don't need administrator rights.

1. Download **[WidePad-Setup.zip](https://github.com/gvarap/widepad/raw/main/downloads/WidePad-Setup.zip)**.
2. Right-click the zip, choose **Extract all**, and open the folder it makes.
3. Double-click **WidePad-Setup.exe**.
4. Windows may say **"Windows protected your PC"** or **"Unknown publisher"**. It says this because WidePad isn't digitally signed. If you downloaded it from this page and want to go on, click **More info**, then **Run anyway**.
5. Choose whether you want a desktop shortcut, then click **Install**.

WidePad is then in your Start menu. It is installed for your Windows account only.

**Other downloads**

- **[WidePad-Setup.exe](https://github.com/gvarap/widepad/raw/main/downloads/WidePad-Setup.exe)** is the same installer without the zip. If your browser saves it with a different ending, such as `.bin`, rename it to `WidePad-Setup.exe`, or use the zip.
- **[WidePad.exe](https://github.com/gvarap/widepad/raw/main/downloads/WidePad.exe)** is the program by itself. It runs from any folder without installing.

## How to use it

### Set how wide the writing area is

Use the **Writing width** group on the **Home** tab, or any of these:

- Click **Narrow**, **Wide** or **Full width**.
- Drag the slider to anything from 30% to 100% of the window.
- Drag the left or right edge of the white page.

WidePad remembers the width for next time. It only affects the screen. Printing uses the margins in **File > Page setup**.

### Choose how new files start

Until you change it, new files start in Segoe UI, size 14. In the **Defaults for new files** group:

- **Change defaults...** lets you pick the font, size, line spacing, bold and italic.
- **Save current as default** copies what you are using at the cursor, including text colour and alignment.

Rich text files you already have keep their own fonts. Plain `.txt` files don't store a font, so they open in your default one.

### Work with tables

1. Click **Table** on the **Home** tab.
2. Move over the grid and click the size you want, up to 8 rows by 10 columns. You can add more afterwards.
3. Type in the cells. **Tab** goes to the next cell, and in the last cell it adds a row.

To change a table, click inside it, then click **Table** again or right-click and choose **Table**. You can add or delete rows and columns, make a column wider or narrower, make all columns equal, or delete the table.

A table as wide as the writing area follows it when you change the width. In print, or in another program, it takes the width of the page instead.

### Open links

Web and mail addresses turn blue and underlined when you type or paste them, and when you open a file that has them. Click one to open it in your browser or mail app. Ctrl+click works too.

- Rest the mouse on a link and the status bar shows where it goes.
- To edit a link without opening it, move the cursor into it with the arrow keys.
- WidePad opens only web and mail addresses. It never opens a link to a file or a program, because a document can come from someone you don't know.

### Open and save files

WidePad opens and saves two kinds of file:

- **Rich text (`.rtf`)** keeps fonts, colours, tables and pictures.
- **Plain text (`.txt`)** keeps only the words. WidePad asks before it drops any formatting.

The **File** menu also lists the last 9 files you used.

The installer adds WidePad to the **Open with** list for `.rtf` and `.txt` files, without changing which program opens them now. To make WidePad open them every time, right-click a file, choose **Open with > Choose another app**, and pick WidePad.

### Everything else

- **Home** has fonts, colours, highlighting, lists, indents, alignment, line spacing, pictures, the date and time, and find and replace.
- **View** has zoom, and turns the ruler and status bar on or off.
- In a narrow window, buttons that don't fit are under **»** at the right.

## Keyboard shortcuts

| Keys | What they do |
| --- | --- |
| Ctrl+N, Ctrl+O, Ctrl+S | New, open, save |
| F12 or Ctrl+Shift+S | Save as |
| Ctrl+P | Print |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+Shift+V | Paste as plain text |
| Ctrl+F, F3, Ctrl+H | Find, find next, replace |
| Ctrl+B, Ctrl+I, Ctrl+U | Bold, italic, underline |
| Ctrl+Shift+. and Ctrl+Shift+, | Larger and smaller text |
| Ctrl+L, Ctrl+E, Ctrl+R, Ctrl+J | Align left, centre, align right, justify |
| Tab | In a table, go to the next cell |
| Alt+Right, Alt+Left | In a table, make the column wider or narrower |
| Ctrl+mouse wheel | Zoom |

## Update or uninstall

**To update,** close WidePad, then download and run the newer installer. It replaces the old version and keeps your settings.

**To uninstall,** close WidePad, open Windows **Settings > Apps**, find **WidePad** in the list and choose **Uninstall**. This also removes your WidePad settings, such as the writing width and your defaults. Your documents stay where they are.

If you only used `WidePad.exe` by itself, delete that file. Its settings stay in the registry under `HKEY_CURRENT_USER\Software\WidePad`.

## What it doesn't do, and what isn't tested yet

WidePad doesn't open or save Word files (`.docx`), and it has no spelling check or print preview.

Version 1.2 was tested with Wine, a Windows stand-in, and not yet on a real Windows PC. These parts couldn't be tested there, so try them on a copy before you rely on them:

- printing, including printing tables
- inserting pictures
- undo after changing a table
- dragging a table's column borders with the mouse
- links whose text differs from their address, and mail addresses written without `mailto:`

If something goes wrong, please [open an issue](https://github.com/gvarap/widepad/issues) and say what you did and which version of Windows you have.

## Build it from source

WidePad is written in C++ and uses only the Windows API, with no other libraries. You need [mingw-w64](https://www.mingw-w64.org/) for the program and [NSIS](https://nsis.sourceforge.io/) for the installer.

On Ubuntu or Debian:

```sh
sudo apt install g++-mingw-w64-x86-64 nsis
sh build.sh                 # makes WidePad.exe
makensis installer.nsi      # makes WidePad-Setup.exe
```

On Windows, in an MSYS2 MinGW 64-bit shell with its compiler installed:

```sh
PREFIX_TOOLS= sh build.sh
```

| Path | What is in it |
| --- | --- |
| `src/main.cpp` | The window, the writing area and the commands |
| `src/ribbon.cpp` | The toolbar |
| `src/doc.cpp` | Opening, saving, pictures and printing |
| `src/table.cpp` | Tables |
| `src/link.cpp` | Clickable links |
| `src/settings.cpp` | What WidePad remembers |
| `src/selftest.cpp` | The automatic checks |
| `res/` | The program icon and toolbar icons, needed for the build |
| `tools/make_icons.py` | Draws the icons again (needs rsvg-convert and ImageMagick) |
| `installer.nsi` | The installer |
| `downloads/` | The ready-made program and installer |

To run the automatic checks, build a test version and start it on Windows or with Wine:

```sh
sh build.sh WidePadTest.exe -DSELFTEST
./WidePadTest.exe --selftest
```

The results go into `selftest.log`. The checks use the same saved settings as WidePad, so they change your defaults.

## License

WidePad is free to use, change and share under the [MIT License](LICENSE).
