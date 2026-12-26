/**
 * @file        clcd.c
 * @brief       HD44780 character displays on GPIO pins, on the STM32 HAL.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 * @linkedin    https://www.linkedin.com/in/nimaltd
 * @youtube     https://www.youtube.com/@nimaltd
 * @instagram   https://instagram.com/github.nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 */

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include "clcd.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The commands. */
#define CLCD_CLEAR              0x01U
#define CLCD_ENTRY              0x06U   /* Write to the right, and shift nothing.   */
#define CLCD_CONTROL            0x08U
#define CLCD_CONTROL_ON         0x04U   /* The cursor is in the two bits below it.  */
#define CLCD_CONTROL_CURSOR     0x03U
#define CLCD_FUNCTION           0x20U   /* 4 data wires, characters of 5x8 dots.    */
#define CLCD_FUNCTION_2_ROWS    0x08U
#define CLCD_GLYPH_AT           0x40U
#define CLCD_TEXT_AT            0x80U

/* The second row begins here, whatever the size of the display. */
#define CLCD_ROW_2              0x40U

/* Half a byte that means 8 data wires, and one that means 4. */
#define CLCD_8_WIRES            0x03U
#define CLCD_4_WIRES            0x02U

/* The datasheet's times are for the chip's own oscillator at 270 kHz. It may run
   at 190, and then a character takes 59 us instead of 41, and a clear 2.2 ms. */
#define CLCD_BYTE_US            60U
#define CLCD_CLEAR_MS           3U

/* E stays high for 0.45 us at 3 V, and a cycle of it takes 1 us. */
#define CLCD_PULSE_US           1U

/* From the supply to the first command, and after the first of them, 4.1 ms. */
#define CLCD_POWER_UP_MS        50U
#define CLCD_FIRST_MS           5U

/* A turn of clcd_wait_us() takes this many clocks at the least, on every core. */
#define CLCD_TURN_CLOCKS        4U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void    clcd_reset(const clcd_t *handle);
static void    clcd_wipe(const clcd_t *handle);
static uint8_t clcd_address(const clcd_t *handle, uint8_t col, uint8_t row);
static void    clcd_command(const clcd_t *handle, uint8_t command);
static void    clcd_send(const clcd_t *handle, bool rs, uint8_t byte);
static void    clcd_half(const clcd_pins_t *pins, uint8_t half);
static void    clcd_write_pin(const clcd_pin_t *pin, bool high);
static void    clcd_wait_us(uint32_t us);
static void    clcd_wait_ms(uint32_t ms);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up a display on six GPIO pins, and clear it. About 75 ms. Not from an interrupt.
 *
 * @param[out] handle  Handle to set up.
 * @param[in]  pins    The pins, push pull outputs. Used as long as the display is: static const.
 * @param[in]  cols    Characters in a row, 1 to 40.
 * @param[in]  rows    Rows: 1, 2, or 4 of up to 20 characters.
 * @return CLCD_ERR_NONE, or the CLCD_ERR_ value that says what went wrong. With no wire back
 *         from the display, one that is not there is no error.
 */
clcd_err_t clcd_init(clcd_t *handle, const clcd_pins_t *pins, uint8_t cols, uint8_t rows)
{
    clcd_err_t err = CLCD_ERR_INVALID;

    assert_param(handle != NULL);
    assert_param(pins != NULL);

    /* No columns marks the handle as not set up, and every call refuses it. */
    handle->priv.pins    = pins;
    handle->priv.cols    = 0U;
    handle->priv.rows    = rows;
    handle->priv.control = CLCD_CONTROL | CLCD_CONTROL_ON;
    handle->priv.cursor  = 0U;

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        if ((cols == 0U) || (cols > CLCD_COLS_MAX) || ((rows != 1U) && (rows != 2U) && (rows != 4U)))
        {
            break;
        }

        /* The chip has 40 places in each of its two halves, and four rows share them. */
        if ((rows == 4U) && (cols > (CLCD_COLS_MAX / 2U)))
        {
            break;
        }

        if (osal_mutex_create(&handle->priv.mutex) != OSAL_ERR_NONE)
        {
            err = CLCD_ERR_MUTEX;
            break;
        }

        clcd_reset(handle);
        handle->priv.cols = cols;
        err               = CLCD_ERR_NONE;
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Set the display up again, blank. About 75 ms. Not from an interrupt.
 *
 * For one that shows garbage after a spike on its wires, or that lost its supply.
 * Your own characters are to be drawn again.
 *
 * @param[in,out] handle  Handle from clcd_init().
 * @return CLCD_ERR_NONE, or the CLCD_ERR_ value that says what went wrong.
 */
clcd_err_t clcd_restart(clcd_t *handle)
{
    clcd_err_t err = CLCD_ERR_INVALID;

    assert_param(handle != NULL);

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        if (handle->priv.cols == 0U)
        {
            break;
        }

        if (osal_mutex_lock(&handle->priv.mutex, HAL_MAX_DELAY) != OSAL_ERR_NONE)
        {
            err = CLCD_ERR_MUTEX;
            break;
        }

        /* No break from here on: the mutex is held, and is given back below. */
        clcd_reset(handle);
        osal_mutex_unlock(&handle->priv.mutex);
        err = CLCD_ERR_NONE;
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Show a text from a place in a row on. Not from an interrupt.
 *
 * What does not fit in the row is left out, and what the text does not reach stays
 * as it was.
 *
 * @param[in,out] handle  Handle from clcd_init().
 * @param[in]     col     The first character's place in the row, from 0.
 * @param[in]     row     The row, from 0 at the top.
 * @param[in]     text    The text. "\010" to "\017" are your own characters 0 to 7.
 * @return CLCD_ERR_NONE, or the CLCD_ERR_ value that says what went wrong.
 */
clcd_err_t clcd_print(clcd_t *handle, uint8_t col, uint8_t row, const char *text)
{
    clcd_err_t err = CLCD_ERR_INVALID;
    size_t     i;

    assert_param(handle != NULL);
    assert_param(text != NULL);

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        /* A handle with no init has no columns, so it ends here too. */
        if ((col >= handle->priv.cols) || (row >= handle->priv.rows))
        {
            break;
        }

        if (osal_mutex_lock(&handle->priv.mutex, HAL_MAX_DELAY) != OSAL_ERR_NONE)
        {
            err = CLCD_ERR_MUTEX;
            break;
        }

        /* No break from here on: the mutex is held, and is given back below. */
        clcd_command(handle, CLCD_TEXT_AT | clcd_address(handle, col, row));

        for (i = 0U; ((col + i) < handle->priv.cols) && (text[i] != '\0'); i++)
        {
            clcd_send(handle, true, (uint8_t)text[i]);
        }

        /* The cursor went along with the text. */
        if ((handle->priv.control & CLCD_CONTROL_CURSOR) != 0U)
        {
            clcd_command(handle, CLCD_TEXT_AT | handle->priv.cursor);
        }

        osal_mutex_unlock(&handle->priv.mutex);
        err = CLCD_ERR_NONE;
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Show a text made the way printf() does. Not from an interrupt.
 *
 * @param[in,out] handle  Handle from clcd_init().
 * @param[in]     col     The first character's place in the row, from 0.
 * @param[in]     row     The row, from 0 at the top.
 * @param[in]     format  The format, and its arguments after it.
 * @return CLCD_ERR_NONE, or the CLCD_ERR_ value that says what went wrong.
 */
clcd_err_t clcd_printf(clcd_t *handle, uint8_t col, uint8_t row, const char *format, ...)
{
    clcd_err_t err = CLCD_ERR_INVALID;
    char       text[CLCD_COLS_MAX + 1U];
    va_list    arguments;
    int        length;

    assert_param(format != NULL);

    /* Cut at the longest row there is. clcd_print() cuts at this one's. */
    va_start(arguments, format);
    length = vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);

    if (length >= 0)
    {
        err = clcd_print(handle, col, row, text);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Make the whole display blank. Takes about 4 ms. Not from an interrupt.
 *
 * @param[in,out] handle  Handle from clcd_init().
 * @return CLCD_ERR_NONE, or the CLCD_ERR_ value that says what went wrong.
 */
clcd_err_t clcd_clear(clcd_t *handle)
{
    clcd_err_t err = CLCD_ERR_INVALID;

    assert_param(handle != NULL);

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        if (handle->priv.cols == 0U)
        {
            break;
        }

        if (osal_mutex_lock(&handle->priv.mutex, HAL_MAX_DELAY) != OSAL_ERR_NONE)
        {
            err = CLCD_ERR_MUTEX;
            break;
        }

        /* No break from here on: the mutex is held, and is given back below. */
        clcd_wipe(handle);
        osal_mutex_unlock(&handle->priv.mutex);
        err = CLCD_ERR_NONE;
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Draw one of the 8 characters of your own. Not from an interrupt.
 *
 * It changes at once wherever the display shows it.
 *
 * @param[in,out] handle  Handle from clcd_init().
 * @param[in]     index   Which one, 0 to 7. "\010" shows 0 in a text, and "\017" shows 7.
 * @param[in]     lines   Its 8 lines from the top, 5 dots each: 0x10 is the left one.
 * @return CLCD_ERR_NONE, or the CLCD_ERR_ value that says what went wrong.
 */
clcd_err_t clcd_glyph(clcd_t *handle, uint8_t index, const uint8_t lines[8])
{
    clcd_err_t err = CLCD_ERR_INVALID;
    uint8_t    line;

    assert_param(handle != NULL);
    assert_param(lines != NULL);

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        if ((handle->priv.cols == 0U) || (index > 7U))
        {
            break;
        }

        if (osal_mutex_lock(&handle->priv.mutex, HAL_MAX_DELAY) != OSAL_ERR_NONE)
        {
            err = CLCD_ERR_MUTEX;
            break;
        }

        /* No break from here on: the mutex is held, and is given back below. */
        clcd_command(handle, CLCD_GLYPH_AT | (uint8_t)(index << 3));

        for (line = 0U; line < 8U; line++)
        {
            clcd_send(handle, true, lines[line]);
        }

        /* The place the chip writes to was in the drawings, and the cursor with it. */
        clcd_command(handle, CLCD_TEXT_AT | handle->priv.cursor);
        osal_mutex_unlock(&handle->priv.mutex);
        err = CLCD_ERR_NONE;
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Put the cursor at a place, and choose how it looks. Not from an interrupt.
 *
 * A text written elsewhere, or a clear, leaves it there.
 *
 * @param[in,out] handle  Handle from clcd_init().
 * @param[in]     col     Its place in the row, from 0.
 * @param[in]     row     Its row, from 0 at the top.
 * @param[in]     cursor  CLCD_CURSOR_LINE, CLCD_CURSOR_BLINK or CLCD_CURSOR_OFF.
 * @return CLCD_ERR_NONE, or the CLCD_ERR_ value that says what went wrong.
 */
clcd_err_t clcd_cursor(clcd_t *handle, uint8_t col, uint8_t row, clcd_cursor_t cursor)
{
    clcd_err_t err = CLCD_ERR_INVALID;

    assert_param(handle != NULL);

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        if ((col >= handle->priv.cols) || (row >= handle->priv.rows) ||
            ((uint32_t)cursor > CLCD_CONTROL_CURSOR))
        {
            break;
        }

        if (osal_mutex_lock(&handle->priv.mutex, HAL_MAX_DELAY) != OSAL_ERR_NONE)
        {
            err = CLCD_ERR_MUTEX;
            break;
        }

        /* No break from here on: the mutex is held, and is given back below. */
        handle->priv.cursor  = clcd_address(handle, col, row);
        handle->priv.control = (uint8_t)((handle->priv.control & ~CLCD_CONTROL_CURSOR) |
                                         (uint32_t)cursor);

        clcd_command(handle, CLCD_TEXT_AT | handle->priv.cursor);
        clcd_command(handle, handle->priv.control);
        osal_mutex_unlock(&handle->priv.mutex);
        err = CLCD_ERR_NONE;
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Turn the characters off or on again. Not from an interrupt.
 *
 * @param[in,out] handle  Handle from clcd_init().
 * @param[in]     on      true for on. Off keeps the characters.
 * @return CLCD_ERR_NONE, or the CLCD_ERR_ value that says what went wrong.
 */
clcd_err_t clcd_display(clcd_t *handle, bool on)
{
    clcd_err_t err = CLCD_ERR_INVALID;

    assert_param(handle != NULL);

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        if (handle->priv.cols == 0U)
        {
            break;
        }

        if (osal_mutex_lock(&handle->priv.mutex, HAL_MAX_DELAY) != OSAL_ERR_NONE)
        {
            err = CLCD_ERR_MUTEX;
            break;
        }

        /* No break from here on: the mutex is held, and is given back below. */
        if (on)
        {
            handle->priv.control |= CLCD_CONTROL_ON;
        }
        else
        {
            handle->priv.control &= (uint8_t)~CLCD_CONTROL_ON;
        }

        clcd_command(handle, handle->priv.control);
        osal_mutex_unlock(&handle->priv.mutex);
        err = CLCD_ERR_NONE;
    }
    while (false);

    return err;
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Bring the chip from any state to a blank display on 4 data wires.
 *
 * @param[in] handle  Handle with its size and its pins.
 */
static void clcd_reset(const clcd_t *handle)
{
    uint8_t time;

    clcd_write_pin(&handle->priv.pins->e, false);
    clcd_write_pin(&handle->priv.pins->rs, false);
    clcd_wait_ms(CLCD_POWER_UP_MS);

    /* The chip may listen to 8 wires, to 4, or be halfway through a byte after a
       reset of the MCU. Three times "8 wires" gets it to 8 from each of them. Which
       of the three it takes for its first is not known, so each gets the long wait. */
    for (time = 0U; time < 3U; time++)
    {
        clcd_half(handle->priv.pins, CLCD_8_WIRES);
        clcd_wait_ms(CLCD_FIRST_MS);
    }

    clcd_half(handle->priv.pins, CLCD_4_WIRES);
    clcd_wait_us(CLCD_BYTE_US);

    clcd_command(handle, CLCD_FUNCTION | ((handle->priv.rows > 1U) ? CLCD_FUNCTION_2_ROWS : 0U));
    clcd_command(handle, CLCD_ENTRY);

    /* Blank before it is on, so the characters of before are not seen again. */
    clcd_wipe(handle);
    clcd_command(handle, handle->priv.control);
}

/*****************************************************************************************************/
/**
 * @brief Clear the display, and put the cursor back.
 *
 * @param[in] handle  Handle with its mutex held.
 */
static void clcd_wipe(const clcd_t *handle)
{
    clcd_command(handle, CLCD_CLEAR);
    clcd_wait_ms(CLCD_CLEAR_MS);
    clcd_command(handle, CLCD_TEXT_AT | handle->priv.cursor);
}

/*****************************************************************************************************/
/**
 * @brief Where in the chip's memory a place of the display is.
 *
 * @param[in] handle  The display.
 * @param[in] col     The place in the row.
 * @param[in] row     The row.
 * @return Its address.
 */
static uint8_t clcd_address(const clcd_t *handle, uint8_t col, uint8_t row)
{
    uint8_t address = col;

    if ((row % 2U) != 0U)
    {
        address += CLCD_ROW_2;
    }

    /* Rows 2 and 3 are the right halves of 0 and 1, so they begin after as many
       characters as a row has: at 16 on a 16x4, and at 20 on a 20x4. */
    if (row >= 2U)
    {
        address += handle->priv.cols;
    }

    return address;
}

/*****************************************************************************************************/
/**
 * @brief Send a command.
 *
 * @param[in] handle   Handle with its mutex held.
 * @param[in] command  The command.
 */
static void clcd_command(const clcd_t *handle, uint8_t command)
{
    clcd_send(handle, false, command);
}

/*****************************************************************************************************/
/**
 * @brief Send a byte, the high half first, and give the chip its time for it.
 *
 * @param[in] handle  Handle with its mutex held.
 * @param[in] rs      true for a character, false for a command.
 * @param[in] byte    The byte.
 */
static void clcd_send(const clcd_t *handle, bool rs, uint8_t byte)
{
    clcd_write_pin(&handle->priv.pins->rs, rs);
    clcd_half(handle->priv.pins, byte >> 4);
    clcd_half(handle->priv.pins, byte & 0x0FU);
    clcd_wait_us(CLCD_BYTE_US);

    /* The CPU was busy all along, so the threads of the same priority get a turn. */
    osal_yield();
}

/*****************************************************************************************************/
/**
 * @brief Send half a byte.
 *
 * @param[in] pins  The pins, RS set already.
 * @param[in] half  The half, in its low 4 bits.
 */
static void clcd_half(const clcd_pins_t *pins, uint8_t half)
{
    uint8_t wire;

    for (wire = 0U; wire < 4U; wire++)
    {
        clcd_write_pin(&pins->data[wire], ((half >> wire) & 1U) != 0U);
    }

    /* The chip looks at RS when E goes up, and at the data when it goes down. An
       interrupt may stretch any of it. */
    clcd_wait_us(CLCD_PULSE_US);
    clcd_write_pin(&pins->e, true);
    clcd_wait_us(CLCD_PULSE_US);
    clcd_write_pin(&pins->e, false);
    clcd_wait_us(CLCD_PULSE_US);
}

/*****************************************************************************************************/
/**
 * @brief Drive a pin high or low.
 *
 * @param[in] pin   The pin.
 * @param[in] high  true for high.
 */
static void clcd_write_pin(const clcd_pin_t *pin, bool high)
{
    HAL_GPIO_WritePin(pin->port, pin->pin, high ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/*****************************************************************************************************/
/**
 * @brief Wait some microseconds, or longer when interrupts or other threads come between.
 *
 * SysTick counts down with the CPU clock in every HAL project and under every RTOS,
 * and is only looked at here.
 *
 * @param[in] us  Microseconds, far less than a tick.
 */
static void clcd_wait_us(uint32_t us)
{
    uint32_t clocks = us * ((SystemCoreClock / 1000000U) + 1U);
    uint32_t last   = SysTick->VAL;
    uint32_t gone   = 0U;

    while (gone < clocks)
    {
        uint32_t now  = SysTick->VAL;
        uint32_t step = (now <= last) ? (last - now) : ((last + SysTick->LOAD + 1U) - now);

        /* SysTick stands still where the HAL has another timer and no RTOS runs
           yet, or counts slower. A turn takes some clocks even so, which ends the
           wait late, and never too soon. */
        gone += (step > CLCD_TURN_CLOCKS) ? step : CLCD_TURN_CLOCKS;
        last  = now;
    }
}

/*****************************************************************************************************/
/**
 * @brief Wait some milliseconds. With an RTOS the other threads run meanwhile.
 *
 * @param[in] ms  Milliseconds, at the least.
 */
static void clcd_wait_ms(uint32_t ms)
{
    uint32_t start = HAL_GetTick();

    /* Up to a whole tick may be over already when it starts. */
    while ((HAL_GetTick() - start) <= ms)
    {
        osal_pause();
    }
}
