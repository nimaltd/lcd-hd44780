# Contributing

Thanks for wanting to help. Bug reports, fixes and new features are all welcome.
There is no contributor agreement to sign: under section 5 of the Apache Licence
2.0, anything you submit for inclusion is covered by the project's own licence.

## Reporting a bug

Open an issue and include the STM32 you are using and its clock, the display and its
size, its supply and the length of its wires, how CubeMX has the pins, the RTOS set
in your `osal_config.h`, a photo of what the display shows, and the smallest piece of
code that shows the problem. A failing test is even better, see below.

## Making a change

1. Add or update a test in `test/test_clcd.c` that fails before your change and
   passes after it. The chip there sees only the levels of its six wires, and takes
   note of every time that is too short for it. If a change cannot be covered by a
   test, say why in the pull request.
2. Run the tests:

   ```bash
   python test/run_tests.py
   ```

   There is one build, since clcd has no settings, and none per RTOS: it reaches
   the RTOS only through osal, and osal's own tests cover each one.

3. Match the existing code style. The short version: 4 spaces and no tabs, Allman
   braces, `snake_case`, every file scope name prefixed with `clcd_`, a Doxygen
   block on every public function, section banners at 103 columns, and comments
   in plain 7-bit ASCII with no em dashes. A `.clang-format` in the project root
   handles the mechanical parts:

   ```bash
   clang-format -i src/clcd.c src/clcd.h
   ```

4. Keep the layers apart. `src/clcd.h` includes only the standard headers, `main.h`
   for the HAL's GPIO and `osal.h` for the mutex. No timer and nothing RTOS specific
   belongs here. That is what lets the tests replace all of them on a PC.

A change to what goes over the wires should also be tried on a real display, and the
pull request should say on which.

## What CI checks

Every pull request runs two jobs, and both must be green:

- the full test suite on Ubuntu, with `-Wall -Wextra -Wpedantic -Werror -Wundef`
- a cross compile of `src/clcd.c` for Cortex-M0+, M4, M7 and M33 with the same
  warning settings, against the real osal, for each RTOS

Warnings are errors, so a build that warns will not merge.

## Questions

Open an issue, or reach me at nima.askari@gmail.com.
