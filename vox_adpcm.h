/*
 *  Dialogic ADPCM ("VOX", OKI ADPCM) decoder.
 *
 *  Written from Dialogic application note 00-1366-001, "Dialogic ADPCM
 *  Algorithm" (1988). A VOX file is a flat stream of 4-bit codes, two per
 *  byte, the first sample in the high nibble. There is no header: neither the
 *  sampling rate nor the channel count is in the file, and the stream is
 *  always mono.
 *
 *  Deliberately dependency-free (<stddef.h> only) and free of any GPAC type,
 *  so that the same source builds natively and can be compared sample for
 *  sample with another decoder before it is built as a side module.
 */

#ifndef _VOX_ADPCM_H_
#define _VOX_ADPCM_H_

#include <stddef.h>

/* Number of entries in the step size table of the application note (table 2). */
#define VOX_ADPCM_NB_STEPS 49

typedef struct
{
	int estimate;   /* X(n-1), 12-bit signed: -2048..2047 */
	int step_index; /* index of ss(n) in the step size table, 0..48 */
} VoxAdpcmState;

/* Puts the decoder in the reset state of the application note: step size at
 * its minimum (16), estimate at zero. A VOX file starts in that state. */
void vox_adpcm_init(VoxAdpcmState *state);

/* Decodes size bytes - 2 * size codes - into out, which must hold 2 * size
 * samples. Samples are the 12-bit estimates scaled to 16 bits (shifted left
 * by 4). The state carries over, so a stream can be fed in pieces of any
 * length. Returns the number of samples written. */
size_t vox_adpcm_decode(VoxAdpcmState *state, const unsigned char *in, size_t size, short *out);

/* The step size table, for checking against table 2 of the note. */
const int *vox_adpcm_step_table(void);

#endif
