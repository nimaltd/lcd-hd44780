# 📟 lcd-hd44780

[![CI](https://github.com/nimaltd/lcd-hd44780/actions/workflows/ci.yml/badge.svg)](https://github.com/nimaltd/lcd-hd44780/actions/workflows/ci.yml)
[![Stars](https://img.shields.io/github/stars/nimaltd/lcd-hd44780?style=social)](https://github.com/nimaltd/lcd-hd44780)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE.md)

Character LCDs with an HD44780, 16x2, 20x4 and others, written in C for the STM32 HAL.

The display goes straight to six GPIO pins of the MCU. Any pins, on any STM32 family, bare metal or with an RTOS. The functions begin with `clcd_`, for character LCD.

---

## ✨ What you get

- Text at any place with `clcd_print()`, or made the way `printf()` does with `clcd_printf()`
- Every usual size: 8x1, 16x1, 8x2, 16x2, 20x2, 24x2, 40x2, 16x4 and 20x4
- 8 characters of your own
- A cursor that stays where you put it, a line or a blinking block
- `clcd_restart()` for a display that a spike has confused
- Six pins. R/W goes to ground
- No timer and no microseconds to set up: the times hold on every clock from 1 to 600 MHz
- Interrupts may come at any time
- As many displays as you like, each with a handle of its own
- Small: about 1.4 KB of flash. `clcd_printf()` brings `vsnprintf()` with it, about 3 KB if your project has no printf yet
- Unit tested on every commit

---

## 📁 Layout

```
src/    clcd.h, clcd.c, clcd_version.h
test/   host unit tests, run on a PC
```

Installed into a project, the code keeps its `src/` folder, with the README, changelog and licence files around it. There is no `test/`: the section below about the tests refers to this repository, not to an installed copy.

`clcd_version.h` is for code that needs to know the version: `#if CLCD_VERSION >= CLCD_VERSION_OF(2, 0, 0)`, or `CLCD_VERSION_STRING` to print it.

---

## ⚙️ Installing it

[libNIMA](https://github.com/nimaltd/libNIMA) copies the library into your project and adds it to your CMake, STM32CubeIDE, Keil, IAR or Makefile project for you. Your project file is backed up first.

Get it once per machine from [its releases page](https://github.com/nimaltd/libNIMA/releases/latest): the installer for Windows, macOS or Linux, which puts the `libnima` command on your PATH as well.

Then, from the root of your STM32 project:

```bash
libnima nimaltd/lcd-hd44780
```

clcd locks through [osal](https://github.com/nimaltd/osal), so libNIMA puts that in first, and asks for its folder like any library. When it is in your project already, it is kept, and nothing is asked.

### From a downloaded zip

Downloaded this repository with **Code**, **Download ZIP**? Give libNIMA the zip in place of `nimaltd/lcd-hd44780`, with no need to unpack it:

```bash
libnima D:/Downloads/lcd-hd44780-main.zip
```

Only the files the library needs are copied into your project, and the zip is left alone. An unpacked folder works the same way. On a machine with no internet, give it osal as well, so it does not try to fetch it: `libnima D:/Downloads/lcd-hd44780-main.zip D:/Downloads/osal-main.zip`. [libNIMA's README](https://github.com/nimaltd/libNIMA#using-it) has every option, and how to install on a machine with no internet at all.

### Updating, and pinning a version

Run the same command again, and the code is replaced. osal is updated only when clcd needs a newer one, and your setting in `osal_config.h` is kept.

By default you get the newest code on `main`. To hold a project on one version, add `--ref` with a commit:

```bash
libnima nimaltd/lcd-hd44780 --ref e050fe1
```

### Or copy the files in by hand

1. Copy `src/clcd.h` and `src/clcd_version.h` into your project's `Core/Inc`
2. Copy `src/clcd.c` into your project's `Core/Src`
3. Copy every header in the `src` folder of [osal](https://github.com/nimaltd/osal) into `Core/Inc`

### Or add the whole repository to a CMake build

If you keep this repository as a submodule rather than installing it:

```cmake
add_subdirectory(osal)     # clcd needs this one, and links it for you
add_subdirectory(lcd-hd44780)
target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::clcd)
```

`target_link_libraries` has no `PRIVATE` on purpose. CubeMX links your application without one, and CMake refuses to mix the two forms on one target. The RTOS setting comes from `osal/src/osal_config.h`, beside `osal.h`.

The target is INTERFACE, the same kind `libnima` writes: the sources compile as part of your own target, so they find `main.h` and the HAL with your include paths and defines.

---

## 🔌 Wiring and CubeMX

| Display pin | Goes to |
|---|---|
| 1 VSS | Ground |
| 2 VDD | 5 V, or 3.3 V for a display made for it |
| 3 V0 | The middle of a 10k potentiometer between VDD and ground: the contrast |
| 4 RS | Any GPIO pin |
| 5 R/W | **Ground** |
| 6 E | Any GPIO pin |
| 7 to 10 D0 to D3 | Nothing |
| 11 to 14 D4 to D7 | Any GPIO pins |
| 15 A and 16 K | The backlight, as the display's datasheet has it. Many need a resistor |

In CubeMX, set the six pins to **GPIO_Output**, **Output Push Pull**, output level **Low**, **No pull**. Their speed does not matter. Give them the User Labels `LCD_RS`, `LCD_E` and `LCD_D4` to `LCD_D7`, and the code below fits as it is.

**A display on 5 V takes the 3.3 V of an STM32.** An HD44780 on 5 V reads 2.2 V and more as high. With R/W on ground it never drives the wires, so the pins need not be 5 V tolerant.

---

## 🚀 Getting started

```c
#include "clcd.h"

static const clcd_pins_t lcd_pins =
{
    .rs   = { LCD_RS_GPIO_Port, LCD_RS_Pin },
    .e    = { LCD_E_GPIO_Port, LCD_E_Pin },
    .data = { { LCD_D4_GPIO_Port, LCD_D4_Pin }, { LCD_D5_GPIO_Port, LCD_D5_Pin },
              { LCD_D6_GPIO_Port, LCD_D6_Pin }, { LCD_D7_GPIO_Port, LCD_D7_Pin } },
};

clcd_t lcd;

int main(void)
{
    uint32_t seconds = 0;

    /* ... HAL init, MX_GPIO_Init() ... */

    clcd_init(&lcd, &lcd_pins, 16, 2);          /* 16 characters, 2 rows */
    clcd_print(&lcd, 0, 0, "Hello");            /* first character, first row */

    while (1)
    {
        clcd_printf(&lcd, 0, 1, "%5lu s", (unsigned long)seconds++);
        HAL_Delay(1000);
    }
}
```

The pins are used as long as the display is, so keep them `static const`.

Every call returns `CLCD_ERR_NONE` when it worked, which is 0. So check for it by name: `if (clcd_print(...))` would mean "if it failed". The display has no wire back to the MCU, so one that is not there is no error.

### Text

The column and the row count from 0. What does not fit in the row is left out, and a `\n` is no new row: write each row with a call of its own. What a text does not reach stays as it was, so a number that gets shorter leaves an old digit behind. Give it a width: `%5d` puts it at the right of five places, and `%-5d` at the left.

Most projects print nothing for `%f`, as the small C library has it switched off. Whole numbers do it as well. For a temperature in tenths of a degree:

```c
clcd_printf(&lcd, 0, 0, "%s%d.%d\xDF" "C ", (t < 0) ? "-" : "", abs(t) / 10, abs(t) % 10);
```

`\xDF` is the degree sign of most displays. The characters from 0x20 to 0x7D are ASCII, but for `\`, which is a yen sign on most. The rest is in the display's datasheet.

### Characters of your own

Eight of them, 5 dots wide and 8 high, one byte for each line from the top. The left dot is 0x10:

```c
static const uint8_t bell[8] = { 0x04, 0x0E, 0x0E, 0x0E, 0x1F, 0x00, 0x04, 0x00 };

clcd_glyph(&lcd, 0, bell);
clcd_print(&lcd, 0, 0, "\010 Alarm");
```

In a text, character 0 is `\010`, 1 is `\011`, and so on to 7, `\017`. Draw them once after `clcd_init()`. Drawing one again changes it wherever it is shown, which makes a battery fill up.

### Cursor

```c
clcd_cursor(&lcd, 4, 1, CLCD_CURSOR_BLINK);     /* or CLCD_CURSOR_LINE, CLCD_CURSOR_OFF */
```

It stays there while texts are written elsewhere.

### A long text

To move a text that is longer than the row, print it from another place each time:

```c
clcd_print(&lcd, 0, 0, &text[i]);
```

with `i` going up by one, every 300 ms or so.

### How long a call takes

| Call | About |
|---|---|
| `clcd_init()` and `clcd_restart()` | 75 ms |
| `clcd_clear()` | 4 ms |
| One character | 65 us |
| A whole row of 16 | 1.1 ms |
| All of a 20x4 | 5.5 ms |

The CPU makes every edge itself, so it is busy with a text meanwhile. Write when there is something new to show, and not on every turn of a fast loop. And do not clear before every text, or the display flickers: write over the old one.

Interrupts may come at any time. They only make a call longer.

### A display that shows garbage

A relay or a motor nearby can put a spike on E. The display then takes the wrong halves of every byte for one, and all that follows is garbage. `clcd_restart()` sets it up again, blank. Write your texts after it, and your own characters. A display that must not stay wrong gets one every few minutes.

### With an RTOS

Set `OSAL_RTOS` in your `osal_config.h`:

| Value | For |
|---|---|
| `OSAL_RTOS_NONE` | Bare metal, no RTOS |
| `OSAL_RTOS_CMSIS_V1` | FreeRTOS through CMSIS-RTOS v1, `cmsis_os.h` |
| `OSAL_RTOS_CMSIS_V2` | FreeRTOS through CMSIS-RTOS v2, `cmsis_os2.h` |
| `OSAL_RTOS_THREADX` | ThreadX, `tx_api.h` |

Any number of threads may then write to a display, and they take turns. The waits of milliseconds, in `clcd_init()`, `clcd_restart()` and `clcd_clear()`, let the other threads run. In a text it yields after every character, so the threads of its own priority get a turn, and those of a lower one wait until it is done. So give the thread that writes a low priority when others are in a hurry.

Start the RTOS first. With one set, call every function from a thread, `clcd_init()` included, and never from `main()` before the kernel starts.

### Several displays

Each has a `clcd_t` and a `clcd_pins_t` of its own. They can share RS and the four data pins, with an E for each, as long as only one thread writes to them.

A 40x4 is two displays of 40x2 in one, with two E pins.

---

## 🧰 API

| Function | What it does |
|---|---|
| `clcd_err_t clcd_init(clcd_t *handle, const clcd_pins_t *pins, uint8_t cols, uint8_t rows)` | Set up a display, blank. Call it once for each |
| `clcd_err_t clcd_restart(clcd_t *handle)` | Set it up again after garbage or a loss of its supply |
| `clcd_err_t clcd_print(clcd_t *handle, uint8_t col, uint8_t row, const char *text)` | Show a text from a place in a row on |
| `clcd_err_t clcd_printf(clcd_t *handle, uint8_t col, uint8_t row, const char *format, ...)` | Show a text made the way `printf()` does |
| `clcd_err_t clcd_clear(clcd_t *handle)` | Make the whole display blank |
| `clcd_err_t clcd_glyph(clcd_t *handle, uint8_t index, const uint8_t lines[8])` | Draw one of the 8 characters of your own |
| `clcd_err_t clcd_cursor(clcd_t *handle, uint8_t col, uint8_t row, clcd_cursor_t cursor)` | Put the cursor at a place, and choose how it looks |
| `clcd_err_t clcd_display(clcd_t *handle, bool on)` | Turn the characters off or on again. The display keeps them |

| Error | Means |
|---|---|
| `CLCD_ERR_NONE` | Done |
| `CLCD_ERR_INVALID` | A handle that is not set up, or a size, a place or a number the display has not |
| `CLCD_ERR_MUTEX` | The RTOS could not create the mutex, usually a heap that is too small, or refused it, as from an interrupt |

The size is 1 to 40 characters in 1 or 2 rows, or up to 20 in 4.

No function may be called from an interrupt.

A `NULL` pointer is a bug in the calling code, so it is not returned as an error: `assert_param()` stops at it, the way the HAL does. That needs **Enable Full Assert** in CubeMX (Project Manager, Code Generator), which defines `USE_FULL_ASSERT`. Turn it on while developing, and a `NULL` lands in `assert_failed()` with the file and line. Without it, nothing checks.

---

## 🧪 Running the tests

The tests run on your PC, not on hardware. They have an HD44780 of their own on six wires, with the slowest oscillator the datasheet allows, and it counts every time it was not given the time it wants. They try clocks from 1 to 600 MHz, other threads that come between at any point, a reset of the MCU in the middle of every byte, and every place of every size. You need cmake and any C compiler, nothing else: [Unity](https://github.com/ThrowTheSwitch/Unity) is vendored into `test/unity/`, so there is nothing to install.

One command does everything:

```bash
python test/run_tests.py
```

It configures, builds and runs the suite, then tells you plainly whether it passed. The RTOS is osal's, which has its own tests. Add `--clean` to start from an empty build folder.

If you prefer doing it by hand:

```bash
cmake -S test -B test/build
cmake --build test/build
ctest --test-dir test/build --output-on-failure
```

---

## ⬆️ Coming from version 1

Version 1 is kept as the release [v1.1.0](https://github.com/nimaltd/lcd-hd44780/releases/tag/v1.1.0), for a project that stays on it.

| Was | Is now |
|---|---|
| `LCD.h`, `LCD.c`, `LCD_Config.h` at the top | `src/clcd.h`, `src/clcd.c`, and no configuration file |
| The pins in `LCD_Config.h` | Your own `clcd_pins_t`, given to `clcd_init()` |
| `_LCD_RW_PORT` and `_LCD_RW_PIN` | Gone. Tie R/W to ground, or keep your pin low |
| `LCD_Init()` | `clcd_init(&lcd, &pins, 16, 2)`. CubeMX sets the pins up as outputs |
| `LCD_Puts(x, y, text)` | `clcd_print(&lcd, x, y, text)`, one call for each row |
| `LCD_Clear()` | `clcd_clear(&lcd)` |
| `LCD_CursorOn()`, `LCD_BlinkOn()` and their `Off()` | `clcd_cursor(&lcd, col, row, CLCD_CURSOR_LINE)`, `_BLINK` or `_OFF` |
| `LCD_DisplayOn()`, `LCD_DisplayOff()` | `clcd_display(&lcd, true)` or `false` |
| `LCD_CreateChar(n, data)`, `LCD_PutCustom(x, y, n)` | `clcd_glyph(&lcd, n, data)`, and `\010` to `\017` in a text |
| `LCD_ScrollLeft()`, `LCD_ScrollRight()` | Gone. See [A long text](#a-long-text) |
| `LCD_Put(byte)`, `LCD_Read_str()` | Gone. Your program knows what it wrote |
| `Menu.c`, `Menu.h`, `Menu_Config.h` | Gone |

The [changelog](CHANGELOG.md) lists what is fixed.

---

## 🛠️ Troubleshooting

**Nothing at all, or one row of dark blocks.** Turn the contrast first, at V0. Dark blocks in the first row mean that the display has its supply and was not set up: look at RS, E and the data wires, their order, and R/W, which has to be on ground.

**Garbage, or the right text with wrong letters.** Two of the data wires are swapped, or a wire is loose. If it starts well and goes wrong later, it is a spike on E: see [A display that shows garbage](#a-display-that-shows-garbage).

**Every second character of a 16x1 is missing, or only the left half works.** Many 16x1 displays are an 8x2 inside, with the second row to the right of the first. Give `clcd_init()` 8 and 2, and write the right half to row 1.

**The rows of a 4 row display are mixed up.** The number of characters in `clcd_init()` is not the display's: 16x4 and 20x4 have their rows at different places.

**A display works on 5 V and stays dark on 3.3 V.** Most need 5 V, or a negative voltage at V0.

## 🤝 Contributing

Bug reports and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) for the style rules and how to run the tests. Nothing to sign, just open a pull request.

---

## 💖 Support

I write these libraries in my own time and give them away, because good tools should be easy to get. If this one saved you an afternoon, there are two things that genuinely help:

**⭐ Star the repo.** It costs you one click, it helps other engineers find the library, and it is the main reason I keep going.

**☕ [Buy me a coffee on Ko-fi](https://ko-fi.com/nimaltd).** Any amount is a real motivation to keep writing, documenting and maintaining this work.

[![GitHub](https://img.shields.io/badge/GitHub-Follow-black?style=for-the-badge&logo=github)](https://github.com/NimaLTD)
[![YouTube](https://img.shields.io/badge/YouTube-Subscribe-red?style=for-the-badge&logo=youtube)](https://youtube.com/@nimaltd)
[![Instagram](https://img.shields.io/badge/Instagram-Follow-purple?style=for-the-badge&logo=instagram)](https://instagram.com/github.nimaltd)
[![LinkedIn](https://img.shields.io/badge/LinkedIn-Connect-blue?style=for-the-badge&logo=linkedin)](https://linkedin.com/in/nimaltd)
[![Email](https://img.shields.io/badge/Email-Contact-red?style=for-the-badge&logo=gmail)](mailto:nima.askari@gmail.com)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Support-orange?style=for-the-badge&logo=ko-fi)](https://ko-fi.com/nimaltd)

---

## 📜 License

Apache License 2.0. See [LICENSE.md](LICENSE.md).

You are free to use this in commercial and closed source products. What the license asks in return is that you keep the copyright notice and pass along the [NOTICE](NOTICE) file, so the credit travels with the code.

The test folder vendors [Unity](https://github.com/ThrowTheSwitch/Unity) under its own MIT license, kept in [test/unity/LICENSE.txt](test/unity/LICENSE.txt). It is only used for testing and is not part of what you flash to a device.
