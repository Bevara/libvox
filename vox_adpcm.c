/*
 *  Dialogic ADPCM ("VOX", OKI ADPCM) decoder - see vox_adpcm.h.
 *
 *  The algorithm, as the application note gives it. Each 4-bit code L(n) is a
 *  sign bit B3 and a three-bit magnitude B2 B1 B0. With ss(n) the current step
 *  size, the decoder rebuilds the difference
 *
 *      d(n) = ss(n)*B2 + ss(n)/2*B1 + ss(n)/4*B0 + ss(n)/8
 *
 *  negates it when B3 is set, and adds it to the previous estimate. The step
 *  size then moves along a 49-entry table, by an amount that depends on the
 *  magnitude only (table 1): -1 for 0 to 3, +2, +4, +6, +8 for 4 to 7.
 *
 *  Two points the note leaves to the implementer, settled here:
 *
 *  - Rounding of d(n). The sum above is (2 * magnitude + 1) * ss(n) / 8
 *    exactly; it is computed that way, in integers, and truncated once. That
 *    is also what the encoder's own reconstruction does in the tools that
 *    write VOX files (SoX, libsndfile), and an ADPCM decoder must track the
 *    encoder's estimate: truncating each of the four terms separately differs
 *    by up to 2 per sample, and the difference accumulates.
 *  - Range. The estimate is a 12-bit value; it is clamped to -2048..2047, and
 *    the step index to the bounds of the table.
 */

#include "vox_adpcm.h"

static int step_table[VOX_ADPCM_NB_STEPS];
static int step_table_ready = 0;

/* Table 2 of the note is ss(n+1) = ss(n) * 1.1^M(L(n)) tabulated from a
 * minimum of 16: entry n is floor(16 * 1.1^n). It is built here from that
 * definition rather than copied. The 48 multiplications in double precision
 * cannot move an entry across an integer: the exact values never come closer
 * than 0.04 to one. */
static void build_step_table(void)
{
	double step = 16.0;
	int i;

	for (i = 0; i < VOX_ADPCM_NB_STEPS; i++)
	{
		step_table[i] = (int)step;
		step *= 1.1;
	}
	step_table_ready = 1;
}

/* Table 1, indexed by the magnitude B2 B1 B0. */
static const int step_adjust[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

const int *vox_adpcm_step_table(void)
{
	if (!step_table_ready)
		build_step_table();
	return step_table;
}

void vox_adpcm_init(VoxAdpcmState *state)
{
	if (!step_table_ready)
		build_step_table();
	state->estimate = 0;
	state->step_index = 0;
}

static short decode_code(VoxAdpcmState *state, unsigned int code)
{
	int magnitude = code & 7;
	int step = step_table[state->step_index];
	int diff = ((2 * magnitude + 1) * step) >> 3;
	int estimate = state->estimate;

	if (code & 8)
		estimate -= diff;
	else
		estimate += diff;

	if (estimate > 2047)
		estimate = 2047;
	else if (estimate < -2048)
		estimate = -2048;
	state->estimate = estimate;

	state->step_index += step_adjust[magnitude];
	if (state->step_index < 0)
		state->step_index = 0;
	else if (state->step_index > VOX_ADPCM_NB_STEPS - 1)
		state->step_index = VOX_ADPCM_NB_STEPS - 1;

	/* 12 significant bits, moved to the top of a 16-bit sample */
	return (short)(estimate * 16);
}

size_t vox_adpcm_decode(VoxAdpcmState *state, const unsigned char *in, size_t size, short *out)
{
	size_t i;

	if (!step_table_ready)
		build_step_table();

	for (i = 0; i < size; i++)
	{
		/* sample N in bits 7-4, sample N+1 in bits 3-0 */
		out[2 * i] = decode_code(state, in[i] >> 4);
		out[2 * i + 1] = decode_code(state, in[i] & 0x0F);
	}
	return 2 * size;
}
