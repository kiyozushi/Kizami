# 刻み / KIZAMI

**First Pulse · v1.0.0-alpha.1**

*A terminal with its own identity.*

Kizami is a customisable Linux terminal emulator built with C++17, Qt 6 and QTermWidget. Run your usual shell on its own or connect Kizami to Kairo Kōkei to follow your desktop colours as you switch photographic rolls.

![The white Kizami banner and Fish prompt above a monochrome Tokyo street](docs/screenshots/carbon.webp)

*Carbon · Kizami running in Kairo Kōkei with the framed Fastfetch banner.*

## Working in Kizami

- Open tabs, split a pane in either direction or launch another window in the current directory.
- Follow long command output to the next prompt. Scroll up to read earlier lines and press Enter on your next command to resume following.
- Search scrollback, right-click for terminal actions and zoom each pane independently.
- Switch to minimal mode to hide the window controls and status bar.
- Adjust fonts, spacing, background opacity, accent colours, cursor style and motion in **Appearance Studio**. Kizami saves these settings between sessions.

![Side-by-side Kizami panes showing btop system graphs and CAVA audio bars over a snowy village](docs/screenshots/thermal.webp)

*Thermal · Two live sessions share a window. btop monitors the system on the left while CAVA visualises audio on the right.*

## Installation

First Pulse is a **source release**. You need Linux, a C++17 compiler, CMake 3.18 or newer, Ninja, Qt 6 Widgets and QTermWidget 6 development files, Bash and Python 3.

On Arch Linux or EndeavourOS, install the build dependencies with

```sh
sudo pacman -S --needed base-devel cmake ninja qt6-base qtermwidget python
```

Extract the source archive and open a terminal in the extracted directory. To build and try Kizami before installing, run

```sh
bash preview.sh --standalone
```

Close the preview, then install for your user account.

```sh
bash install.sh
~/.local/bin/kizami --version
```

The installer places the executable in `~/.local/bin` and adds a desktop launcher and icons under your XDG data directory. It backs up existing installation files in `~/kizami-backup.*`. Your shell configuration and compositor bindings stay unchanged.

## Appearance Studio

Press **Ctrl + ,** or select the gear in the title bar. Changes appear in your open panes. Temporary zoom is relative to the font size you choose here.

![Appearance Studio with DotMatrix Code, font ligatures and 85% background opacity selected](docs/screenshots/sunbringer.webp)

*Sunbringer · Follow roll carries the blue accent from the terminal into Appearance Studio.*

### Programming ligatures

In **01 / Type**, choose **DotMatrix Code** or **Fira Code**, then enable **Font ligatures**. Try the following command and switch the toggle off and on to compare the same line.

```sh
echo '!= -> => === !== <= >= --> :: |> <---->'
```

Supported operators join visually. The characters you type, copy and send to the shell stay the same. **DotMatrix Mono** keeps operators separate. Choose **DotMatrix Code** for the same dotted style with programming ligatures.

Ligatures are off by default. They require Qt 6.7 or newer and a compatible installed font. The exact combinations depend on the font.

![DotMatrix Code renders comparison operators, arrows and pipe operators as joined glyphs](docs/screenshots/wanderer.webp)

*Wanderer · Programming ligatures in the integrated Fish session.*

## Launch options

Open Kizami from your application launcher or run `~/.local/bin/kizami`. Automatic mode looks for Kōkei session markers and otherwise starts your normal shell. You can also select a mode explicitly.

| Option | Behaviour |
| --- | --- |
| `--standalone` | Use normal shell startup without Kōkei integration |
| `--kokei` | Use an installed Kōkei session |
| `--shell <program>` | Choose a shell by executable name or absolute path |
| `--working-directory <directory>` | Set the starting directory |
| `-e <command> [args…]` | Run a program directly in the first pane |
| `-h`, `--help` | Show command-line help |
| `--help-all` | Include Qt options |
| `-v`, `--version` | Print the version |

Put all Kizami options before `-e`. Everything after the command name goes to that program. Subsequent panes use your selected shell.

```sh
~/.local/bin/kizami --standalone --shell bash
~/.local/bin/kizami --working-directory /tmp
~/.local/bin/kizami -e top
```

<details>
<summary>See standalone mode with a custom Bash prompt</summary>

![Kizami in standalone mode with Python code on the left and its output on the right](docs/screenshots/standalone.png)

![Appearance Studio with DotMatrix Code selected and Font ligatures enabled alongside Python and a row of programming operators](docs/screenshots/studio.png)

</details>

### Optional Kōkei integration

```sh
~/.local/bin/kizami --kokei
```

Choose **Follow roll** for the interface accent to track the active Kōkei palette. The full experience includes a dedicated Fish prompt and a framed system summary in panes with enough room.

Use a trusted Kōkei installation. Kizami runs its `rolls.py` script with Python 3. For the integrated prompt and banner, install Fish 4 and Fastfetch. A Nerd Font fallback supplies the prompt icons. Other shells can use the roll colours with their normal startup files.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Ctrl + Shift + N | Open a window in the active directory |
| Ctrl + Shift + T | Open a tab |
| Ctrl + Tab / Ctrl + Shift + Tab | Next / previous tab |
| Ctrl + Shift + D | Split side by side |
| Ctrl + Shift + E | Split top and bottom |
| Ctrl + Shift + Left / Right | Focus the previous / next pane |
| Ctrl + Shift + W | Close the focused pane or its tab if it is the last pane |
| Ctrl + Shift + C / V | Copy / paste |
| Ctrl + Shift + F | Toggle scrollback search |
| Ctrl + Plus or Ctrl + Equals | Zoom in |
| Ctrl + Minus | Zoom out |
| Ctrl + 0 | Reset zoom in the focused pane |
| Ctrl + , | Toggle Appearance Studio |
| Ctrl + Shift + M | Toggle minimal mode |

## Testing and feedback

First Pulse is an early alpha developed on EndeavourOS with Niri under Wayland. Other desktop and distribution combinations have limited testing. URL activation is still pending.

Run the shell selection and banner checks from the source directory.

```sh
bash tests/check.sh
python3 tests/geometry.py
```

The Fish checks run when Fish is available. To report a rendering issue, include your desktop, Qt and QTermWidget versions, the font, the launch mode and steps to reproduce it.

## Uninstallation

Run this from the source directory to remove the installed executable, launcher and icons. Preferences and installation backups are preserved.

```sh
bash uninstall.sh
```

## Licence and credits

Kizami is licensed under the [GNU General Public License v3.0 or later](LICENSE). See [third-party notices](THIRD_PARTY_NOTICES.md) for dependency and asset credits.

Developed by **en.** as part of the Kairo ecosystem.

*Make computing yours.*
