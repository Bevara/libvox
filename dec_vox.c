/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / Dialogic VOX decoder filter.
 *
 *  VOX is the voice file of Dialogic telephony boards: OKI ADPCM, 4 bits per
 *  sample, 12-bit precision, mono, and nothing else - no header, no magic, no
 *  rate. The decoder itself is in vox_adpcm.c, written from Dialogic's
 *  application note and kept free of GPAC so it can be checked natively; this
 *  file only connects it to the filter graph.
 *
 *  A whole-file filter rather than a link in a chain: nothing upstream
 *  produces a framed OKI ADPCM pid for a bare .vox file, and nothing needs to,
 *  since the stream has no frames. The file is decoded as it arrives, block by
 *  block, carrying the ADPCM state from one block to the next: every byte is
 *  two samples, so blocks of any length can be decoded on their own.
 *
 *  The sampling rate is not in the file. It is an option, defaulting to
 *  8000 Hz - what SoX assumes for a .vox file when it is not told, and the
 *  rate of the telephone network these files come from. Older boards recorded
 *  at 6000 Hz; such a file plays a third too fast with the default.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <string.h>

#include "vox_adpcm.h"

#define VOX_MAX_RATE 192000

typedef struct
{
	/* option */
	u32 srate;

	GF_FilterPid *ipid, *opid;
	VoxAdpcmState state;
	u64 nb_samples;
	Bool first_block_seen, refused;
} GF_VOXDecCtx;

static GF_Err voxdec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	const GF_PropertyValue *p;
	GF_VOXDecCtx *ctx = (GF_VOXDecCtx *)gf_filter_get_udta(filter);

	if (is_remove)
	{
		if (ctx->opid)
		{
			gf_filter_pid_remove(ctx->opid);
			ctx->opid = NULL;
		}
		ctx->ipid = NULL;
		return GF_OK;
	}
	if (!gf_filter_pid_check_caps(pid))
		return GF_NOT_SUPPORTED;

	if (!ctx->srate || (ctx->srate > VOX_MAX_RATE))
	{
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[VOXDec] Invalid sampling rate %u Hz: srate must be between 1 and %u\n", ctx->srate, VOX_MAX_RATE));
		return GF_BAD_PARAM;
	}

	ctx->ipid = pid;
	vox_adpcm_init(&ctx->state);
	ctx->nb_samples = 0;
	ctx->first_block_seen = GF_FALSE;
	ctx->refused = GF_FALSE;

	if (!ctx->opid)
		ctx->opid = gf_filter_pid_new(filter);

	/* Everything about the output is known before the first byte: mono,
	 * 16-bit, at the rate of the option. */
	gf_filter_pid_copy_properties(ctx->opid, pid);
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_AUDIO));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_AUDIO_FORMAT, &PROP_UINT(GF_AUDIO_FMT_S16));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_SAMPLE_RATE, &PROP_UINT(ctx->srate));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_TIMESCALE, &PROP_UINT(ctx->srate));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_NUM_CHANNELS, &PROP_UINT(1));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CHANNEL_LAYOUT, &PROP_LONGUINT(GF_AUDIO_CH_FRONT_CENTER));

	/* The duration follows from the size alone: two samples per byte. */
	p = gf_filter_pid_get_property(pid, GF_PROP_PID_DOWN_SIZE);
	if (p && p->value.longuint)
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_DURATION, &PROP_FRAC64_INT(2 * p->value.longuint, ctx->srate));

	return GF_OK;
}

/* A headerless format cannot be recognised, only told apart from what it is
 * not. Two other kinds of file are commonly named .vox: MagicaVoxel models
 * ("VOX ") and RIFF/WAVE files some telephony software writes around the same
 * ADPCM. Decoding either as raw ADPCM would play noise; they are refused. */
static const char *voxdec_foreign_header(const u8 *data, u32 size)
{
	if (size < 4)
		return NULL;
	if (!memcmp(data, "VOX ", 4))
		return "a MagicaVoxel model";
	if (!memcmp(data, "RIFF", 4))
		return "a RIFF/WAVE file";
	return NULL;
}

static GF_Err voxdec_process(GF_Filter *filter)
{
	GF_FilterPacket *pck, *dst_pck;
	const u8 *data;
	u8 *output;
	u32 size, nb_samples;
	GF_VOXDecCtx *ctx = (GF_VOXDecCtx *)gf_filter_get_udta(filter);

	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (gf_filter_pid_is_eos(ctx->ipid))
		{
			gf_filter_pid_set_eos(ctx->opid);
			return GF_EOS;
		}
		return GF_OK;
	}

	data = gf_filter_pck_get_data(pck, &size);
	if (!data || !size || ctx->refused)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_OK;
	}

	if (!ctx->first_block_seen)
	{
		const char *what = voxdec_foreign_header(data, size);
		ctx->first_block_seen = GF_TRUE;
		if (what)
		{
			ctx->refused = GF_TRUE;
			gf_filter_pid_drop_packet(ctx->ipid);
			gf_filter_pid_set_eos(ctx->opid);
			GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[VOXDec] This .vox file is %s, not headerless Dialogic ADPCM\n", what));
			return GF_NON_COMPLIANT_BITSTREAM;
		}
	}

	nb_samples = 2 * size;
	dst_pck = gf_filter_pck_new_alloc(ctx->opid, nb_samples * 2, &output);
	if (!dst_pck)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_OUT_OF_MEM;
	}

	vox_adpcm_decode(&ctx->state, data, size, (short *)output);

	gf_filter_pck_set_cts(dst_pck, ctx->nb_samples);
	gf_filter_pck_set_duration(dst_pck, nb_samples);
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst_pck);
	ctx->nb_samples += nb_samples;

	gf_filter_pid_drop_packet(ctx->ipid);
	return GF_OK;
}

static const GF_FilterCapability VOXDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT, "vox"),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_MIME, "audio/x-vox|audio/vox"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_AUDIO),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
};

#define OFFS(_n) #_n, offsetof(GF_VOXDecCtx, _n)
static const GF_FilterArgs VOXDecArgs[] =
	{
		/* no min_max_enum: a list with '|' would turn the default into an index */
		{OFFS(srate), "sampling rate in Hz; a VOX file does not carry it. 8000 is the usual rate, older boards recorded at 6000", GF_PROP_UINT, "8000", NULL, 0},
		{0}};

GF_FilterRegister VOXDecoderRegister = {
	.name = "voxdec",
	GF_FS_SET_DESCRIPTION("Dialogic VOX (OKI ADPCM) decoder")
		GF_FS_SET_HELP("This filter decodes headerless Dialogic VOX files (OKI ADPCM, 4 bits per sample, mono) to 16-bit PCM. The file does not carry its sampling rate: it is given by srate, 8000 Hz by default.")
			.private_size = sizeof(GF_VOXDecCtx),
	.args = VOXDecArgs,
	SETCAPS(VOXDecCaps),
	.configure_pid = voxdec_configure_pid,
	.process = voxdec_process,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE voxdec_register(GF_FilterSession *session)
{
	return &VOXDecoderRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_voxdec(void)
{
	gf_filter_auto_register("voxdec", voxdec_register);
}
