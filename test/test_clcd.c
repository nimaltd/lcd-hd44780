/**
 * @file        test_clcd.c
 * @brief       Host unit tests for clcd, over a HD44780 the tests make up.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 *
 * @note        The model's clock counts the clocks of the CPU, and only a look at
 *              SysTick or the tick, and a pause, take time. A pin is driven in
 *              no time at all, so every wait the chip needs has to come from the
 *              library. The chip runs on its slowest oscillator, and counts each time
 *              it was asked for too much. tearDown() fails a test that did.
 */

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <setjmp.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "clcd.h"
#include "unity.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* What the chip asks for, in ns. The last ones with its oscillator at 190 kHz. */
#define RS_SETUP_NS         60U
#define DATA_SETUP_NS       195U
#define HOLD_NS             10U
#define PULSE_NS            450U
#define CYCLE_NS            1000U
#define BYTE_NS             59000U
#define CLEAR_NS            2200000U
#define FIRST_NS            4100000U
#define SECOND_NS           100000U
#define POWER_UP_NS         40000000U

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/* The chip, and the wires as it sees them. */
typedef struct
{
    bool     rs;
    bool     e;
    uint8_t  data;
    uint64_t rs_at;         /* When each changed last.                                  */
    uint64_t data_at;
    uint64_t rose_at;
    uint64_t fell_at;
    uint64_t busy_until;

    bool     wires_8;
    bool     half;          /* It has the high half of a byte.                          */
    uint8_t  high;
    bool     cold;          /* It has just got its supply, and wants all of its reset.  */
    uint32_t resets;        /* "8 wires" since the power came, or since it had 4.       */

    uint8_t  text[128];
    uint8_t  glyphs[64];
    uint8_t  at;
    bool     in_glyphs;
    uint8_t  control;
    bool     two_rows;
    uint32_t bytes;         /* Characters and commands it has had.                      */

} chip_t;

/*
 * ****************************************************************************************************
 * Variables
 * ****************************************************************************************************
*/

uint32_t                 SystemCoreClock;

static GPIO_TypeDef      port_a;
static GPIO_TypeDef      port_b;

/* Two ports, and no order in the pins. */
static const clcd_pins_t pins =
{
    { &port_a, 0x0001U }, { &port_b, 0x0001U },
    { { &port_a, 0x0400U }, { &port_b, 0x0002U }, { &port_a, 0x0200U }, { &port_b, 0x8000U } },
};

static clcd_t            lcd;
static chip_t            chip;
static uint64_t          now;               /* In clocks of the CPU.                    */
static char              fault[96];         /* The first rule that was broken.          */

static SysTick_Type      systick;
static uint32_t          systick_divider;   /* 1, 8, or 0 for one that stands still.    */
static uint32_t          steal_every;       /* Another thread runs after so many looks, */
static uint32_t          steal_us;          /* for so long.                             */
static uint32_t          looks;
static uint32_t          look_clocks;       /* What a turn of a loop takes.             */

static bool              rtos;
static uint32_t          locked;
static uint32_t          locks;
static uint32_t          lock_timeout;
static uint32_t          yields;
static uint32_t          pauses;
static bool              setting_up;        /* An init needs no lock.                   */
static osal_err_t        create_answer;
static osal_err_t        lock_answer;

static jmp_buf           assert_jump;
static bool              assert_armed;

/*
 * ****************************************************************************************************
 * The chip
 * ****************************************************************************************************
*/

static uint64_t ns(uint64_t clocks)
{
    return (clocks * 1000000U) / (SystemCoreClock / 1000U);
}

static void broken(const char *rule)
{
    if (fault[0] == '\0')
    {
        (void)snprintf(fault, sizeof(fault), "%s, after %u bytes", rule, (unsigned)chip.bytes);
    }
}

static void chip_advance(void)
{
    if (chip.in_glyphs)
    {
        chip.at = (chip.at + 1U) & 0x3FU;
    }
    else if (chip.two_rows)
    {
        chip.at = (chip.at == 0x27U) ? 0x40U : ((chip.at == 0x67U) ? 0U : (uint8_t)(chip.at + 1U));
    }
    else
    {
        chip.at = (chip.at == 0x4FU) ? 0U : (uint8_t)(chip.at + 1U);
    }
}

static void chip_byte(bool rs, uint8_t byte)
{
    uint64_t busy = BYTE_NS;
    uint32_t i;

    chip.bytes++;

    if (rs)
    {
        if (chip.in_glyphs)
        {
            chip.glyphs[chip.at] = byte;
        }
        else
        {
            chip.text[chip.at] = byte;
        }

        chip_advance();
    }
    else if (byte >= 0x80U)
    {
        chip.at        = byte & 0x7FU;
        chip.in_glyphs = false;
    }
    else if (byte >= 0x40U)
    {
        chip.at        = byte & 0x3FU;
        chip.in_glyphs = true;
    }
    else if (byte >= 0x20U)
    {
        if ((byte & 0x10U) != 0U)
        {
            /* The first two of a reset take longer than any other. */
            chip.resets++;
            busy = (chip.resets == 1U) ? FIRST_NS : ((chip.resets == 2U) ? SECOND_NS : BYTE_NS);
        }
        else
        {
            if (chip.cold && (chip.resets < 3U))
            {
                broken("4 wires without a reset");
            }

            chip.resets = 0U;
            chip.cold   = false;
        }

        chip.wires_8  = (byte & 0x10U) != 0U;
        chip.two_rows = (byte & 0x08U) != 0U;
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(0U, byte & 0x04U, "characters of 5x10 dots");
    }
    else if (byte >= 0x08U)
    {
        if (byte < 0x10U)
        {
            /* What comes on is blank, or was there while it was off. */
            if (((chip.control & 0x04U) == 0U) && ((byte & 0x04U) != 0U) && (chip.text[0] == 0xA5U))
            {
                broken("garbage is seen");
            }

            chip.control = byte & 0x07U;
        }
        else if (!setting_up)
        {
            broken("nobody asked for a shift");
        }
        else
        {
            /* The end of a byte that a reset of the MCU cut in two. */
        }
    }
    else if (byte >= 0x04U)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(0x06U, byte, "text goes to the right");
    }
    else
    {
        busy = CLEAR_NS;
        chip.at        = 0U;
        chip.in_glyphs = false;

        if (byte == 0x01U)
        {
            for (i = 0U; i < sizeof(chip.text); i++)
            {
                chip.text[i] = ' ';
            }
        }
    }

    chip.busy_until = ns(now) + busy;
}

/* New levels on all its wires at once. */
static void chip_wires(bool rs, uint8_t data, bool e)
{
    uint64_t at = ns(now);

    if (((rs != chip.rs) || (data != chip.data)) && ((at - chip.fell_at) < HOLD_NS))
    {
        broken("no hold time");
    }

    if (chip.e && ((rs != chip.rs) || (data != chip.data)))
    {
        broken("a change while E is high");
    }

    if (!chip.e && e)
    {
        if ((rs != chip.rs) || ((at - chip.rs_at) < RS_SETUP_NS))
        {
            broken("RS too late");
        }

        if ((at - chip.rose_at) < CYCLE_NS)
        {
            broken("E too fast");
        }

        if (at < chip.busy_until)
        {
            broken("the chip is busy");
        }

        chip.rose_at = at;
    }

    if (rs != chip.rs)
    {
        chip.rs    = rs;
        chip.rs_at = at;
    }

    if (data != chip.data)
    {
        chip.data    = data;
        chip.data_at = at;
    }

    if (chip.e && !e)
    {
        chip.fell_at = at;

        if ((at - chip.rose_at) < PULSE_NS)
        {
            broken("E too short");
        }

        if ((at - chip.data_at) < DATA_SETUP_NS)
        {
            broken("the data too late");
        }

        if (chip.wires_8)
        {
            chip_byte(rs, (uint8_t)(data << 4));
        }
        else if (!chip.half)
        {
            chip.half = true;
            chip.high = data;
        }
        else
        {
            chip.half = false;
            chip_byte(rs, (uint8_t)((chip.high << 4) | data));
        }
    }

    chip.e = e;

    if (!setting_up && (locked == 0U))
    {
        broken("the display used with no lock");
    }
}

/*
 * ****************************************************************************************************
 * The HAL and the osal the library sees
 * ****************************************************************************************************
*/

SysTick_Type* stub_systick(void)
{
    now += look_clocks;
    looks++;

    if ((steal_every != 0U) && ((looks % steal_every) == 0U))
    {
        now += (uint64_t)steal_us * (SystemCoreClock / 1000000U);
    }

    systick.LOAD = (systick_divider == 0U) ? 0U : ((SystemCoreClock / 1000U / systick_divider) - 1U);
    systick.VAL  = (systick_divider == 0U) ? 0U :
                   (systick.LOAD - (uint32_t)((now / systick_divider) % (systick.LOAD + 1U)));

    return &systick;
}

uint32_t HAL_GetTick(void)
{
    now += 20U;

    return (uint32_t)(now / (SystemCoreClock / 1000U));
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{
    bool    high = (state == GPIO_PIN_SET);
    bool    rs   = chip.rs;
    bool    e    = chip.e;
    uint8_t data = chip.data;
    uint8_t wire;

    if ((port == pins.rs.port) && (pin == pins.rs.pin))
    {
        rs = high;
    }
    else if ((port == pins.e.port) && (pin == pins.e.pin))
    {
        e = high;
    }
    else
    {
        for (wire = 0U; (port != pins.data[wire].port) || (pin != pins.data[wire].pin); wire++)
        {
            TEST_ASSERT_TRUE_MESSAGE(wire < 3U, "a pin that is not the display's");
        }

        data = high ? (uint8_t)(data | (1U << wire)) : (uint8_t)(data & ~(1U << wire));
    }

    chip_wires(rs, data, e);
}


osal_err_t osal_mutex_create(osal_mutex_t *mutex)
{
    TEST_ASSERT_EQUAL_PTR(&lcd.priv.mutex, mutex);

    return create_answer;
}

osal_err_t osal_mutex_lock(osal_mutex_t *mutex, uint32_t timeout_ms)
{
    TEST_ASSERT_EQUAL_PTR(&lcd.priv.mutex, mutex);
    lock_timeout = timeout_ms;

    if (lock_answer == OSAL_ERR_NONE)
    {
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, locked, "locked twice");
        locked++;
        locks++;
    }

    return lock_answer;
}

void osal_mutex_unlock(osal_mutex_t *mutex)
{
    TEST_ASSERT_EQUAL_PTR(&lcd.priv.mutex, mutex);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1U, locked, "unlocked with no lock");
    locked--;
}

void osal_yield(void)
{
    yields++;
}

void osal_pause(void)
{
    uint32_t tick = SystemCoreClock / 1000U;

    pauses++;

    if (rtos)
    {
        now += tick - (now % tick);
    }
}

void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file;
    (void)line;

    if (!assert_armed)
    {
        TEST_FAIL_MESSAGE("assert_param stopped a call that is right");
    }

    longjmp(assert_jump, 1);
}

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

/* A chip that has just got its supply, with anything in its memory. */
static void power_up(void)
{
    memset(&chip, 0, sizeof(chip));
    memset(chip.text, 0xA5, sizeof(chip.text));
    chip.wires_8    = true;
    chip.cold       = true;
    chip.fell_at    = ns(now) - CYCLE_NS;
    chip.busy_until = ns(now) + POWER_UP_NS;
}

static clcd_err_t begin(uint8_t cols, uint8_t rows)
{
    clcd_err_t err;

    setting_up = true;
    err = clcd_init(&lcd, &pins, cols, rows);
    setting_up = false;

    return err;
}

/* What a row of the display shows. The rows of four are where the datasheets of the
   displays have them. */
static const char* shown(uint8_t row)
{
    static char          text[41];
    static const uint8_t rows_16[4] = { 0x00U, 0x40U, 0x10U, 0x50U };
    static const uint8_t rows_20[4] = { 0x00U, 0x40U, 0x14U, 0x54U };
    uint8_t              at = (lcd.priv.cols == 20U) ? rows_20[row] : rows_16[row];

    memcpy(text, &chip.text[at], lcd.priv.cols);
    text[lcd.priv.cols] = '\0';

    return text;
}

static void good(clcd_err_t err)
{
    TEST_ASSERT_EQUAL(CLCD_ERR_NONE, err);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", fault, "the chip's rules");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, locked, "the mutex is still held");
}

void setUp(void)
{
    SystemCoreClock = 72000000U;
    now             = 123456U;
    fault[0]        = '\0';
    systick_divider = 1U;
    steal_every     = 0U;
    steal_us        = 0U;
    looks           = 0U;
    look_clocks     = 4U;                   /* The least, on every core.                */
    rtos            = true;
    locked          = 0U;
    locks           = 0U;
    yields          = 0U;
    pauses          = 0U;
    setting_up      = false;
    create_answer   = OSAL_ERR_NONE;
    lock_answer     = OSAL_ERR_NONE;
    assert_armed    = false;
    memset(&lcd, 0xA5, sizeof(lcd));
    memset(&chip, 0, sizeof(chip));
    power_up();
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", fault, "the chip's rules");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, locked, "a mutex is still held");
}

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

static void test_init_leaves_a_blank_display_that_is_on(void)
{
    good(begin(16U, 2U));
    TEST_ASSERT_EQUAL_STRING("                ", shown(0U));
    TEST_ASSERT_EQUAL_STRING("                ", shown(1U));
    TEST_ASSERT_EQUAL_HEX8(0x04U, chip.control);
    TEST_ASSERT_TRUE(chip.two_rows);
    TEST_ASSERT_EQUAL_HEX8(0x00U, chip.at);
    TEST_ASSERT_FALSE(chip.wires_8);
    TEST_ASSERT_TRUE(pauses > 50U);

    power_up();
    good(begin(16U, 1U));
    TEST_ASSERT_FALSE(chip.two_rows);
}

static void test_init_from_whatever_the_chip_was_doing(void)
{
    uint32_t state;

    /* The MCU was reset while the chip had 4 wires: between bytes, or halfway through
       a character or a command. */
    for (state = 0U; state < 34U; state++)
    {
        power_up();
        chip.busy_until = 0U;
        chip.wires_8    = false;
        chip.cold       = false;
        chip.control    = 0x07U;
        chip.half       = (state < 32U);
        chip.high       = (uint8_t)(state & 0x0FU);
        chip.rs         = (state >= 16U);
        good(begin(20U, 4U));
        TEST_ASSERT_FALSE(chip.wires_8);
        TEST_ASSERT_FALSE(chip.half);
        good(clcd_print(&lcd, 0U, 3U, "after a reset"));
        TEST_ASSERT_EQUAL_STRING("after a reset       ", shown(3U));
    }
}

static void test_init_with_e_left_high(void)
{
    chip.e          = true;
    chip.busy_until = 0U;
    chip.wires_8    = false;
    chip.cold       = false;
    good(begin(16U, 2U));
    good(clcd_print(&lcd, 0U, 0U, "good"));
    TEST_ASSERT_EQUAL_STRING("good            ", shown(0U));
}

static void test_every_place_of_every_size(void)
{
    static const uint8_t sizes[][2] = { { 8U, 1U }, { 16U, 1U }, { 8U, 2U }, { 16U, 2U }, { 20U, 2U },
                                        { 24U, 2U }, { 40U, 2U }, { 16U, 4U }, { 20U, 4U } };
    uint32_t             size;

    for (size = 0U; size < (sizeof(sizes) / sizeof(sizes[0])); size++)
    {
        uint8_t cols = sizes[size][0];
        uint8_t rows = sizes[size][1];
        uint8_t row;
        uint8_t col;

        power_up();
        good(begin(cols, rows));

        /* One character at a time, each place its own. */
        for (row = 0U; row < rows; row++)
        {
            for (col = 0U; col < cols; col++)
            {
                char text[2] = { (char)('!' + (row * 20U) + (col % 20U)), '\0' };
                good(clcd_print(&lcd, col, row, text));
            }
        }

        for (row = 0U; row < rows; row++)
        {
            for (col = 0U; col < cols; col++)
            {
                TEST_ASSERT_EQUAL_CHAR('!' + (row * 20U) + (col % 20U), shown(row)[col]);
            }
        }
    }
}

static void test_a_text_ends_at_the_edge(void)
{
    good(begin(16U, 4U));
    good(clcd_print(&lcd, 0U, 2U, "a row below"));
    good(clcd_print(&lcd, 10U, 0U, "0123456789ABCDEF"));
    TEST_ASSERT_EQUAL_STRING("          012345", shown(0U));
    TEST_ASSERT_EQUAL_STRING("                ", shown(1U));
    TEST_ASSERT_EQUAL_STRING("a row below     ", shown(2U));

    /* What the text does not reach stays. */
    good(clcd_print(&lcd, 2U, 2U, "ROW"));
    TEST_ASSERT_EQUAL_STRING("a ROW below     ", shown(2U));
    good(clcd_print(&lcd, 2U, 2U, ""));
    TEST_ASSERT_EQUAL_STRING("a ROW below     ", shown(2U));
}

static void test_printf(void)
{
    good(begin(20U, 4U));
    good(clcd_printf(&lcd, 0U, 1U, "T=%3d.%d\xDF" "C", 23, 5));
    TEST_ASSERT_EQUAL_STRING("T= 23.5\xDF" "C           ", shown(1U));
    good(clcd_printf(&lcd, 0U, 3U, "%s", "a text that is a lot longer than any row of any display"));
    TEST_ASSERT_EQUAL_STRING("a text that is a lot", shown(3U));

    power_up();
    good(begin(40U, 2U));
    good(clcd_printf(&lcd, 0U, 1U, "%s", "0123456789012345678901234567890123456789!"));
    TEST_ASSERT_EQUAL_STRING("0123456789012345678901234567890123456789", shown(1U));
}

static void test_clear(void)
{
    good(begin(16U, 2U));
    good(clcd_print(&lcd, 0U, 0U, "one"));
    good(clcd_print(&lcd, 0U, 1U, "two"));
    good(clcd_clear(&lcd));
    TEST_ASSERT_EQUAL_STRING("                ", shown(0U));
    TEST_ASSERT_EQUAL_STRING("                ", shown(1U));
    good(clcd_print(&lcd, 0U, 0U, "three"));
    TEST_ASSERT_EQUAL_STRING("three           ", shown(0U));
}

static void test_glyphs(void)
{
    uint8_t index;
    uint8_t line;

    good(begin(16U, 2U));

    for (index = 0U; index < 8U; index++)
    {
        uint8_t lines[8];

        for (line = 0U; line < 8U; line++)
        {
            lines[line] = (uint8_t)((index << 3) + line);
        }

        good(clcd_glyph(&lcd, index, lines));
    }

    for (line = 0U; line < 64U; line++)
    {
        TEST_ASSERT_EQUAL_HEX8(line, chip.glyphs[line]);
    }

    /* Drawn, and shown: 8 to 15 are 0 to 7 again, so a text can have the first too. */
    good(clcd_print(&lcd, 3U, 1U, "\010\017"));
    TEST_ASSERT_EQUAL_STRING("   \010\017           ", shown(1U));

    TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, clcd_glyph(&lcd, 8U, (const uint8_t *)"01234567"));
    TEST_ASSERT_EQUAL_HEX8(0U, chip.glyphs[0]);
}

static void test_the_cursor_stays_where_it_was_put(void)
{
    static const uint8_t lines[8] = { 0U };

    good(begin(20U, 4U));
    good(clcd_cursor(&lcd, 5U, 3U, CLCD_CURSOR_LINE));
    TEST_ASSERT_EQUAL_HEX8(0x06U, chip.control);
    TEST_ASSERT_EQUAL_HEX8(0x59U, chip.at);

    good(clcd_print(&lcd, 0U, 0U, "elsewhere"));
    TEST_ASSERT_EQUAL_HEX8(0x59U, chip.at);
    good(clcd_glyph(&lcd, 3U, lines));
    TEST_ASSERT_EQUAL_HEX8(0x59U, chip.at);
    TEST_ASSERT_FALSE(chip.in_glyphs);
    good(clcd_clear(&lcd));
    TEST_ASSERT_EQUAL_HEX8(0x59U, chip.at);

    good(clcd_cursor(&lcd, 19U, 1U, CLCD_CURSOR_BLINK));
    TEST_ASSERT_EQUAL_HEX8(0x05U, chip.control);
    TEST_ASSERT_EQUAL_HEX8(0x53U, chip.at);
    good(clcd_print(&lcd, 0U, 2U, "elsewhere"));
    TEST_ASSERT_EQUAL_HEX8(0x53U, chip.at);

    good(clcd_cursor(&lcd, 0U, 0U, CLCD_CURSOR_OFF));
    TEST_ASSERT_EQUAL_HEX8(0x04U, chip.control);
}

static void test_off_and_on_keeps_the_text_and_the_cursor(void)
{
    good(begin(16U, 2U));
    good(clcd_print(&lcd, 0U, 0U, "still here"));
    good(clcd_cursor(&lcd, 1U, 1U, CLCD_CURSOR_BLINK));
    good(clcd_display(&lcd, false));
    TEST_ASSERT_EQUAL_HEX8(0x01U, chip.control);
    good(clcd_display(&lcd, true));
    TEST_ASSERT_EQUAL_HEX8(0x05U, chip.control);
    TEST_ASSERT_EQUAL_STRING("still here      ", shown(0U));
}

static void test_restart_after_garbage(void)
{
    static const char blank[] = "                ";

    good(begin(16U, 2U));
    good(clcd_print(&lcd, 0U, 0U, "before"));
    good(clcd_cursor(&lcd, 2U, 1U, CLCD_CURSOR_LINE));

    /* A spike on E: from now on every byte is two halves of two others. */
    chip.half = true;
    good(clcd_restart(&lcd));
    TEST_ASSERT_FALSE(chip.half);
    TEST_ASSERT_EQUAL_STRING(blank, shown(0U));
    TEST_ASSERT_EQUAL_STRING(blank, shown(1U));
    TEST_ASSERT_EQUAL_HEX8(0x06U, chip.control);
    TEST_ASSERT_EQUAL_HEX8(0x42U, chip.at);
    good(clcd_print(&lcd, 0U, 0U, "after"));
    TEST_ASSERT_EQUAL_STRING("after           ", shown(0U));

    /* And after its supply went away for a moment. */
    good(clcd_display(&lcd, false));
    power_up();
    good(clcd_restart(&lcd));
    TEST_ASSERT_EQUAL_HEX8(0x02U, chip.control);
}

static void test_places_and_sizes_that_are_not_there(void)
{
    static const uint8_t sizes[][2] = { { 0U, 2U }, { 41U, 2U }, { 16U, 0U }, { 16U, 3U }, { 16U, 5U },
                                        { 21U, 4U }, { 255U, 1U } };
    uint32_t             bytes;
    uint32_t             i;

    good(begin(16U, 2U));
    bytes = chip.bytes;
    TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, clcd_print(&lcd, 16U, 0U, "x"));
    TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, clcd_print(&lcd, 0U, 2U, "x"));
    TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, clcd_printf(&lcd, 0U, 2U, "x"));
    TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, clcd_cursor(&lcd, 16U, 0U, CLCD_CURSOR_LINE));
    TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, clcd_cursor(&lcd, 0U, 2U, CLCD_CURSOR_LINE));
    TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, clcd_cursor(&lcd, 0U, 0U, (clcd_cursor_t)4));

    for (i = 0U; i < (sizeof(sizes) / sizeof(sizes[0])); i++)
    {
        TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, begin(sizes[i][0], sizes[i][1]));
        TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, clcd_print(&lcd, 0U, 0U, "x"));
    }

    TEST_ASSERT_EQUAL_UINT32(bytes, chip.bytes);
}

/* Every call that uses the display. */
static clcd_err_t call(uint32_t which)
{
    static const uint8_t lines[8] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U };
    clcd_err_t           err;

    switch (which)
    {
        case 0:  err = clcd_restart(&lcd);                               break;
        case 1:  err = clcd_print(&lcd, 0U, 0U, "abc");                  break;
        case 2:  err = clcd_printf(&lcd, 0U, 0U, "%d", 123);             break;
        case 3:  err = clcd_clear(&lcd);                                 break;
        case 4:  err = clcd_glyph(&lcd, 0U, lines);                      break;
        case 5:  err = clcd_cursor(&lcd, 0U, 0U, CLCD_CURSOR_LINE);      break;
        case 6:  err = clcd_display(&lcd, true);                         break;
        default: err = clcd_display(&lcd, false);                        break;
    }

    return err;
}

#define CALLS               8U

static void test_nothing_works_before_an_init(void)
{
    uint32_t which;

    memset(&lcd, 0, sizeof(lcd));

    for (which = 0U; which < CALLS; which++)
    {
        TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, call(which));
    }

    TEST_ASSERT_EQUAL_UINT32(0U, chip.bytes);
    TEST_ASSERT_EQUAL_UINT32(0U, locks);
}

static void test_the_mutex(void)
{
    uint32_t which;
    uint32_t bytes;

    good(begin(16U, 2U));
    TEST_ASSERT_EQUAL_UINT32(0U, locks);

    for (which = 0U; which < CALLS; which++)
    {
        locks = 0U;
        good(call(which));
        TEST_ASSERT_EQUAL_UINT32(1U, locks);
        TEST_ASSERT_EQUAL_HEX32(HAL_MAX_DELAY, lock_timeout);

        bytes       = chip.bytes;
        lock_answer = OSAL_ERR_MUTEX;
        TEST_ASSERT_EQUAL(CLCD_ERR_MUTEX, call(which));
        lock_answer = OSAL_ERR_NONE;
        TEST_ASSERT_EQUAL_UINT32(bytes, chip.bytes);
    }

    create_answer = OSAL_ERR_MUTEX;
    TEST_ASSERT_EQUAL(CLCD_ERR_MUTEX, begin(16U, 2U));
    TEST_ASSERT_EQUAL(CLCD_ERR_INVALID, clcd_print(&lcd, 0U, 0U, "x"));
}

static void test_the_times_hold_on_every_clock(void)
{
    static const uint32_t clocks[] = { 1000000U, 4194000U, 8000000U, 16000000U, 48000000U, 72000000U,
                                       168000000U, 250000000U, 480000000U, 600000000U };
    uint32_t              i;
    uint32_t              kind;

    for (i = 0U; i < (sizeof(clocks) / sizeof(clocks[0])); i++)
    {
        /* SysTick at the clock of the CPU, at an eighth of it, and one that stands still. */
        for (kind = 0U; kind < 3U; kind++)
        {
            SystemCoreClock = clocks[i];
            systick_divider = (kind == 0U) ? 1U : ((kind == 1U) ? 8U : 0U);
            now             = 1000000000U;
            power_up();
            good(begin(20U, 4U));
            good(clcd_print(&lcd, 0U, 1U, "the quick brown fox "));
            TEST_ASSERT_EQUAL_STRING("the quick brown fox ", shown(1U));
        }
    }
}

static void test_no_time_is_wasted(void)
{
    uint64_t start;
    uint64_t took;

    /* 21 bytes on a SysTick at the clock of the CPU: 60 us each, and the pulses. The
       turns take what they take on a Cortex-M0. */
    look_clocks = 15U;
    good(begin(20U, 4U));
    start = ns(now);
    good(clcd_print(&lcd, 0U, 0U, "01234567890123456789"));
    took = ns(now) - start;
    TEST_ASSERT_TRUE(took < 1450000U);

    start = ns(now);
    good(clcd_clear(&lcd));
    TEST_ASSERT_TRUE((ns(now) - start) < 6000000U);
}

static void test_the_long_waits_hold_from_any_point_of_a_tick(void)
{
    uint32_t phase;

    rtos = false;
    good(begin(16U, 2U));

    for (phase = 0U; phase < 100U; phase++)
    {
        now += 1000000U - (now % (SystemCoreClock / 1000U)) + (phase * (SystemCoreClock / 100000U));
        good(clcd_clear(&lcd));
        good(clcd_print(&lcd, 0U, 0U, "clear"));
    }
}

static void test_other_threads_come_between(void)
{
    uint32_t i;

    good(begin(20U, 4U));

    /* Each time after another number of looks, for from a moment to several ticks. */
    for (i = 1U; i < 60U; i++)
    {
        steal_every = i;
        steal_us    = (i * 317U) % 3500U;
        good(clcd_printf(&lcd, 0U, 2U, "pass %u of 59", (unsigned)i));
    }

    TEST_ASSERT_EQUAL_STRING("pass 59 of 59       ", shown(2U));

    /* And a turn for the threads of the same priority after every byte. */
    steal_every = 0U;
    yields      = 0U;
    good(clcd_print(&lcd, 0U, 0U, "ten bytes"));
    TEST_ASSERT_EQUAL_UINT32(10U, yields);
}

static void test_bare_metal(void)
{
    rtos = false;
    good(begin(16U, 2U));
    good(clcd_clear(&lcd));
    good(clcd_print(&lcd, 0U, 0U, "bare"));
    TEST_ASSERT_EQUAL_STRING("bare            ", shown(0U));
}


static void test_null_pointers_stop_at_assert_param(void)
{
    static const uint8_t lines[8] = { 0U };
    volatile int         which;

    good(begin(16U, 2U));

    for (which = 0; which < 11; which++)
    {
        assert_armed = true;

        if (setjmp(assert_jump) == 0)
        {
            switch (which)
            {
                case 0:  (void)clcd_init(NULL, &pins, 16U, 2U);                 break;
                case 1:  (void)clcd_init(&lcd, NULL, 16U, 2U);                  break;
                case 2:  (void)clcd_restart(NULL);                              break;
                case 3:  (void)clcd_print(NULL, 0U, 0U, "x");                   break;
                case 4:  (void)clcd_print(&lcd, 0U, 0U, NULL);                  break;
                case 5:  (void)clcd_printf(NULL, 0U, 0U, "x");                  break;
                case 6:  (void)clcd_clear(NULL);                                break;
                case 7:  (void)clcd_glyph(NULL, 0U, lines);                     break;
                case 8:  (void)clcd_glyph(&lcd, 0U, NULL);                      break;
                case 9:  (void)clcd_cursor(NULL, 0U, 0U, CLCD_CURSOR_OFF);      break;
                case 10: (void)clcd_display(NULL, true);                        break;
                default: assert_failed(NULL, 0U);                               break;
            }

            TEST_FAIL_MESSAGE("assert_param let a NULL through");
        }

        assert_armed = false;
    }
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_init_leaves_a_blank_display_that_is_on);
    RUN_TEST(test_init_from_whatever_the_chip_was_doing);
    RUN_TEST(test_init_with_e_left_high);
    RUN_TEST(test_every_place_of_every_size);
    RUN_TEST(test_a_text_ends_at_the_edge);
    RUN_TEST(test_printf);
    RUN_TEST(test_clear);
    RUN_TEST(test_glyphs);
    RUN_TEST(test_the_cursor_stays_where_it_was_put);
    RUN_TEST(test_off_and_on_keeps_the_text_and_the_cursor);
    RUN_TEST(test_restart_after_garbage);
    RUN_TEST(test_places_and_sizes_that_are_not_there);
    RUN_TEST(test_nothing_works_before_an_init);
    RUN_TEST(test_the_mutex);
    RUN_TEST(test_the_times_hold_on_every_clock);
    RUN_TEST(test_no_time_is_wasted);
    RUN_TEST(test_the_long_waits_hold_from_any_point_of_a_tick);
    RUN_TEST(test_other_threads_come_between);
    RUN_TEST(test_bare_metal);
    RUN_TEST(test_null_pointers_stop_at_assert_param);

    return UNITY_END();
}
