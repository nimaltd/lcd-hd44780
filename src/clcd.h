/**
 * @file        clcd.h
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

#ifndef CLCD_H
#define CLCD_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdbool.h>
#include <stdint.h>

#include "clcd_version.h"
#include "main.h"
#include "osal.h"

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/** The most characters a row may have. */
#define CLCD_COLS_MAX           40U

/* Lets the compiler check the arguments of clcd_printf(), where it can. */
#if defined(__GNUC__)
#define CLCD_PRINTF             __attribute__((format(printf, 4, 5)))
#else
#define CLCD_PRINTF
#endif

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Error values returned by every function.
 */
typedef enum
{
    CLCD_ERR_NONE    = 0, /**< Done.                                                      */
    CLCD_ERR_INVALID = 1, /**< No init, or a size, place or number the display has not.   */
    CLCD_ERR_MUTEX   = 2, /**< The RTOS could not create or take the mutex.               */

} clcd_err_t;

/*****************************************************************************************************/
/**
 * @brief How the cursor looks.
 */
typedef enum
{
    CLCD_CURSOR_OFF   = 0, /**< No cursor.                                                */
    CLCD_CURSOR_BLINK = 1, /**< The whole character blinks.                               */
    CLCD_CURSOR_LINE  = 2, /**< A line under the character.                               */

} clcd_cursor_t;

/*****************************************************************************************************/
/**
 * @brief One pin of the display.
 */
typedef struct
{
    GPIO_TypeDef *port; /**< Its port.                                                    */
    uint16_t     pin;   /**< Its pin, a GPIO_PIN_ value.                                  */

} clcd_pin_t;

/*****************************************************************************************************/
/**
 * @brief The six pins of a display. R/W goes to ground.
 */
typedef struct
{
    clcd_pin_t rs;      /**< RS.                                                          */
    clcd_pin_t e;       /**< E.                                                           */
    clcd_pin_t data[4]; /**< D4, D5, D6 and D7, in this order.                            */

} clcd_pins_t;

/*****************************************************************************************************/
/**
 * @brief What the library keeps for itself. Not yours to read or to change.
 */
typedef struct
{
    const clcd_pins_t *pins;   /**< Its pins.                                            */
    uint8_t           cols;    /**< Characters in a row. 0 until clcd_init() has worked. */
    uint8_t           rows;    /**< Rows.                                                */
    uint8_t           control; /**< The display control command: on or off, and cursor.  */
    uint8_t           cursor;  /**< The address the cursor is at.                        */
    osal_mutex_t      mutex;   /**< Lets one thread use the display at a time.           */

} clcd_priv_t;

/*****************************************************************************************************/
/**
 * @brief One display. Declare one for each and hand it to clcd_init().
 */
typedef struct
{
    clcd_priv_t priv; /**< The library's own. */

} clcd_t;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up a display on six GPIO pins, and clear it. Takes about 75 ms.
 */
clcd_err_t clcd_init(clcd_t *handle, const clcd_pins_t *pins, uint8_t cols, uint8_t rows);

/*****************************************************************************************************/
/**
 * @brief Set the display up again, blank, after garbage or a loss of its supply.
 */
clcd_err_t clcd_restart(clcd_t *handle);

/*****************************************************************************************************/
/**
 * @brief Show a text from a place in a row on. What does not fit in the row is left out.
 */
clcd_err_t clcd_print(clcd_t *handle, uint8_t col, uint8_t row, const char *text);

/*****************************************************************************************************/
/**
 * @brief Show a text made the way printf() does.
 */
clcd_err_t clcd_printf(clcd_t *handle, uint8_t col, uint8_t row, const char *format, ...) CLCD_PRINTF;

/*****************************************************************************************************/
/**
 * @brief Make the whole display blank.
 */
clcd_err_t clcd_clear(clcd_t *handle);

/*****************************************************************************************************/
/**
 * @brief Draw one of the 8 characters of your own.
 */
clcd_err_t clcd_glyph(clcd_t *handle, uint8_t index, const uint8_t lines[8]);

/*****************************************************************************************************/
/**
 * @brief Put the cursor at a place, and choose how it looks.
 */
clcd_err_t clcd_cursor(clcd_t *handle, uint8_t col, uint8_t row, clcd_cursor_t cursor);

/*****************************************************************************************************/
/**
 * @brief Turn the characters off or on again. The display keeps them meanwhile.
 */
clcd_err_t clcd_display(clcd_t *handle, bool on);

#ifdef __cplusplus
}
#endif

#endif /* CLCD_H */
