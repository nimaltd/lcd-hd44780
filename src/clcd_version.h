/**
 * @file        clcd_version.h
 * @brief       The version of clcd, written by libNIMA from libnima.yml.
 *
 * Change version: in libnima.yml, not this file. libNIMA writes it again on every
 * install, and its editor whenever it saves libnima.yml.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef CLCD_VERSION_H
#define CLCD_VERSION_H

#define CLCD_VERSION_MAJOR      2
#define CLCD_VERSION_MINOR      0
#define CLCD_VERSION_PATCH      0

/** The version as one number, for #if CLCD_VERSION >= CLCD_VERSION_OF(1, 2, 0). */
#define CLCD_VERSION_OF(major, minor, patch)  ((major) * 65536UL + (minor) * 256UL + (patch))
#define CLCD_VERSION            CLCD_VERSION_OF(CLCD_VERSION_MAJOR, CLCD_VERSION_MINOR, CLCD_VERSION_PATCH)

/** The version as text, such as "1.2.0", made from the three numbers. */
#define CLCD_VERSION_STRING     CLCD_VERSION_TEXT(CLCD_VERSION_MAJOR) "." \
                                CLCD_VERSION_TEXT(CLCD_VERSION_MINOR) "." \
                                CLCD_VERSION_TEXT(CLCD_VERSION_PATCH)
#define CLCD_VERSION_TEXT(x)    CLCD_VERSION_TEXT_(x)
#define CLCD_VERSION_TEXT_(x)   #x

#endif /* CLCD_VERSION_H */
