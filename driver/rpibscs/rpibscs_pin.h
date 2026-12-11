/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Read-only look at the GPIO function select words (GPFSEL, 3 bits per
 * pin, 10 pins per word), to see whether the BSC slave pins are in alt3.
 * Nothing here writes; the module never changes the pin function.
 */

#ifndef _RPIBSCS_PIN_H_
#define	_RPIBSCS_PIN_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdint.h>
#endif

/* Function select value of `pin` (0 to 57) in the GPFSEL words. */
unsigned int	rpibscsPinFunc(volatile uint32_t *gpfsel, unsigned int pin);

/* "input", "output" or "alt0" to "alt5"; "?" outside 0 to 7. */
const char	*rpibscsFuncName(unsigned int fsel);

/*
 * Check `pins[0..n-1]` against function `want`.  Returns -1 when all
 * match, else the index of the first that does not, with its function
 * in `*got`.
 */
int		rpibscsPinsCheck(volatile uint32_t *gpfsel,
		    const uint8_t *pins, unsigned int n, unsigned int want,
		    unsigned int *got);

#endif /* _RPIBSCS_PIN_H_ */
