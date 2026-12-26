# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project follows [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [2.0.0] - 2026-12-26

Written anew, with `clcd_` for every name. The [README](README.md) lists every old
call with its new one, under "Coming from version 1".

### Changed

- **A handle for each display**, set up by `clcd_init()` with its pins and its size.
  Version 1 had one display, set in `LCD_Config.h`.
- **R/W goes to ground.** Version 1 wanted a pin for it, to read a text back from the
  display.
- A text stays in its row, and ends at the edge of it. Version 1 went on in the next
  one, there and at a `\n`.
- The waits of a millisecond and more go through
  [osal](https://github.com/nimaltd/osal), so other threads run meanwhile, and a
  mutex lets several threads use one display.
- Everything in a `clcd_t` is the library's own, and is in its member `priv` now.
- The licence is Apache 2.0.

### Added

- `clcd_printf()`, and `clcd_restart()` for a display that shows garbage.
- The cursor stays where it was put when a text is written elsewhere.
- Unit tests, with CI on every commit.
- `libnima.yml`, so [libNIMA](https://github.com/nimaltd/libNIMA) can install it.

### Removed

- `Menu.c`, `Menu.h` and `Menu_Config.h`. A menu belongs to an application, and this
  one wrote past the end of a buffer with numbers of more than seven digits.
- `LCD_ScrollLeft()` and `LCD_ScrollRight()`. Print the text from another place in it.
- `LCD_Read_str()`, and `LCD_MENU_TEST.zip`, a CubeMX project for an STM32F1.

### Fixed

- **The third and the fourth row of a 16x4 display began at the wrong place.**
- A new character left the display writing into the characters after it, until the
  next text with a place of its own.
- A reset of the MCU in the middle of a byte could leave the display showing garbage.
- A short wait could end too early when a tick came in the middle of it.

## [1.1.0] - 2019-06-06

A menu, and your own characters.

## [1.0.0] - 2019-05-27

The first version.
