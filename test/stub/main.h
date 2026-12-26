/**
 * @file        main.h
 * @brief       Host stub standing in for the CubeMX generated main.h and the HAL.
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
 * @note        This file exists only so the library can be compiled and tested
 *              on a PC. It is not part of the shipped library, and it is never
 *              on the include path of a real STM32 build.
 */

#ifndef MAIN_H
#define MAIN_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdint.h>

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* As the HAL defines it with USE_FULL_ASSERT set, so the tests see a NULL
   argument stopped. The tests define assert_failed(). */
#define assert_param(expr)      ((expr) ? (void)0U : assert_failed((uint8_t *)__FILE__, __LINE__))

#define __IO                    volatile

#define HAL_MAX_DELAY           0xFFFFFFFFU

/* Every look at it goes through the tests, which move it on. */
#define SysTick                 (stub_systick())

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief A GPIO port. The tests know it by its address, and its pins are in their model.
 */
typedef struct
{
    uint32_t unused; /**< C wants a member. */

} GPIO_TypeDef;

/*****************************************************************************************************/
/**
 * @brief The level of a pin.
 */
typedef enum
{
    GPIO_PIN_RESET = 0, /**< Low.  */
    GPIO_PIN_SET   = 1, /**< High. */

} GPIO_PinState;

/*****************************************************************************************************/
/**
 * @brief The core's tick timer.
 */
typedef struct
{
    __IO uint32_t CTRL; /**< The library leaves it alone.                 */
    __IO uint32_t LOAD; /**< It counts from here down to 0, then again.   */
    __IO uint32_t VAL;  /**< Where it is.                                 */

} SysTick_Type;

/*
 * ****************************************************************************************************
 * Public variables
 * ****************************************************************************************************
*/

/* The clock of the CPU, in Hz. The tests set it. */
extern uint32_t SystemCoreClock;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Where a failed assert_param lands. The tests define it.
 */
void assert_failed(uint8_t *file, uint32_t line);

/*****************************************************************************************************/
/**
 * @brief Drive a pin of the model.
 */
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);

/*****************************************************************************************************/
/**
 * @brief SysTick of the model, moved on by the time one look at it takes.
 */
SysTick_Type* stub_systick(void);

/*****************************************************************************************************/
/**
 * @brief The time in ms, of the same model.
 */
uint32_t HAL_GetTick(void);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles clcd against it. The tests never call it.
 */
void HAL_Delay(uint32_t Delay);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles clcd against it. The tests never call it.
 */
uint32_t __get_IPSR(void);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles clcd against it. The tests never call it.
 */
uint32_t __get_PRIMASK(void);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles clcd against it. The tests never call it.
 */
void __set_PRIMASK(uint32_t priMask);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles clcd against it. The tests never call it.
 */
void __disable_irq(void);

#endif /* MAIN_H */
