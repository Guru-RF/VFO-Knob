/* The FlexRadio's own bands beyond HF and 6 m, for the band chooser (the
 * multiflex firmware's, GitHub #52): a FLEX-6700's 2 m, and the transverters
 * SmartSDR's Radio Setup has (its Xvtr tab) -- each by the name it gives it,
 * and where it opens. The knob only reads them, and only listens there: it
 * sets no transverter up, presses no band button, changes no antenna, power
 * or offset, and does not key -- choosing one tunes the slice there
 * (`slice tune`), and the radio picks the band as SmartSDR's own frequency
 * entry does (its guide, 31.1 and 31.2). */
#ifndef FLEX_BANDS_H
#define FLEX_BANDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FLEX_BAND_NAME 8        /* SmartSDR's are 4 characters at most; room, and the NUL */
#define FLEX_BANDS_MAX 17       /* a 6700's 2 m and 16 transverters */

typedef struct {
    char    name[FLEX_BAND_NAME];
    int64_t hz;                 /* where it opens: what choosing it tunes to */
    bool    own;                /* the radio's own (a FLEX-6700's 2 m), no transverter */
    bool    shared;             /* another band has this frequency too: the radio picks */
} flex_band_t;

/* Changed whenever the list may have: offer it again. */
uint32_t flex_bands_seq(void);

/* The list, in order of frequency: how many, at most max. */
int      flex_bands(flex_band_t *out, int max);

/* The transverter the slice the dial works is on, by the radio's name for
 * it -- its panadapter says -- or "" for none. */
void     flex_band_now(char *name, size_t cap);

#endif /* FLEX_BANDS_H */
