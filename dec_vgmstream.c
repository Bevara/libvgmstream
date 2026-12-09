/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / vgmstream decoder filter, based on vgmstream
 *  (https://github.com/vgmstream/vgmstream, ISC licence).
 *
 *  vgmstream reads the audio of hundreds of video game formats: Nintendo
 *  (BRSTM, BCSTM, BFSTM, BCWAV, DSP, AST...), Sony (VAG, XVAG, SGD, AT9...),
 *  CRI (ADX, AHX, HCA, AWB/ACB...), Microsoft (XWB, XMA headers...), and many
 *  more. Like libsndfile, the whole file arrives as one packet and is handed
 *  to vgmstream through its custom streamfile, over memory: vgmstream may
 *  reopen the same file several times while it parses, and every reopen gets
 *  a new reader over the same packet, which is held until decoding ends.
 *
 *  vgmstream identifies many formats partly by extension, so the reader
 *  reports a name made of the pid's extension.
 *
 *  Only vgmstream's built-in decoders are linked (the ADPCM families, PCM,
 *  HCA, ATRAC9, G.719, G.722.1, CRI and others): mpg123, Vorbis, FFmpeg, CELT
 *  and Speex are left out, so formats that wrap MPEG, Vorbis, Opus, AAC or
 *  XMA are recognised but not decoded.
 *
 *  Loops are ignored: the file plays once from start to end, as it is
 *  stored, instead of vgmstream's default of two loops and a fade. That is
 *  what other decoders give, and it keeps the output length fixed.
 *
 *  The extension list is vgmstream's own (formats.c), minus its "common"
 *  extensions (wav, ogg, mp3, flac...), minus .txth/.txtp (text files that
 *  point to other files), and minus every extension another filter of this
 *  repository already claims (caf, paf, sph, raw, pcm, spc, vgm, oga, ogv,
 *  svg...), so that nothing changes for formats already served.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <string.h>
#include <stdlib.h>

#include "libvgmstream.h"
#include "libvgmstream_streamfile.h"

/* output is sent in packets of about one second at 48 kHz */
#define VGMDEC_PACKET_FRAMES 48000

typedef struct
{
	const u8 *data;
	s64 size;
	char name[64];
} VGMMem;

typedef struct
{
	GF_FilterPid *ipid, *opid;
	VGMMem mem;
} GF_VGMDecCtx;

/* vgmstream's custom streamfile, over the packet in memory */
static int vgm_read(void *user_data, uint8_t *dst, int64_t offset, int length)
{
	VGMMem *m = (VGMMem *)user_data;
	if ((offset < 0) || (offset >= m->size) || (length <= 0))
		return 0;
	if (offset + length > m->size)
		length = (int)(m->size - offset);
	memcpy(dst, m->data + offset, (size_t)length);
	return length;
}

static int64_t vgm_get_size(void *user_data)
{
	return ((VGMMem *)user_data)->size;
}

static const char *vgm_get_name(void *user_data)
{
	return ((VGMMem *)user_data)->name;
}

static libstreamfile_t *vgm_open(void *user_data, const char *filename);

static void vgm_close(libstreamfile_t *libsf)
{
	if (libsf)
		gf_free(libsf);
}

static libstreamfile_t *vgm_new_sf(VGMMem *m)
{
	libstreamfile_t *sf = (libstreamfile_t *)gf_malloc(sizeof(libstreamfile_t));
	if (!sf)
		return NULL;
	memset(sf, 0, sizeof(libstreamfile_t));
	sf->user_data = m;
	sf->read = vgm_read;
	sf->get_size = vgm_get_size;
	sf->get_name = vgm_get_name;
	sf->open = vgm_open;
	sf->close = vgm_close;
	return sf;
}

/* Reopening the same file is answered; companion files (a separate header,
   a .txth) cannot be, as only one file reaches the filter. */
static libstreamfile_t *vgm_open(void *user_data, const char *filename)
{
	VGMMem *m = (VGMMem *)user_data;
	const char *base;
	if (!filename)
		return NULL;
	base = strrchr(filename, '/');
	base = base ? base + 1 : filename;
	if (strcasecmp(base, m->name))
		return NULL;
	return vgm_new_sf(m);
}

static u64 vgm_channel_layout(u32 channels)
{
	switch (channels)
	{
	case 1: return GF_AUDIO_CH_FRONT_CENTER;
	case 2: return GF_AUDIO_CH_FRONT_LEFT | GF_AUDIO_CH_FRONT_RIGHT;
	default: return 0;
	}
}

static GF_Err vgmdec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	GF_VGMDecCtx *ctx = (GF_VGMDecCtx *)gf_filter_get_udta(filter);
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

	ctx->ipid = pid;
	gf_filter_pid_set_framing_mode(pid, GF_TRUE);

	if (!ctx->opid)
		ctx->opid = gf_filter_pid_new(filter);

	/* Everything the graph needs is set here, before any data has been read:
	   GPAC resolves the graph from these properties. Rate and channel count
	   are placeholders,
	   corrected in process() once vgmstream has parsed the header. */
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_AUDIO));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_AUDIO_FORMAT, &PROP_UINT(GF_AUDIO_FMT_S16));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_SAMPLE_RATE, &PROP_UINT(44100));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_TIMESCALE, &PROP_UINT(44100));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_NUM_CHANNELS, &PROP_UINT(2));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CHANNEL_LAYOUT, &PROP_LONGUINT(GF_AUDIO_CH_FRONT_LEFT | GF_AUDIO_CH_FRONT_RIGHT));
	return GF_OK;
}

static GF_Err vgmdec_send(GF_VGMDecCtx *ctx, const u8 *pcm, u32 frames, u32 channels, u64 cts)
{
	u8 *output;
	GF_FilterPacket *dst_pck = gf_filter_pck_new_alloc(ctx->opid, frames * channels * 2, &output);
	if (!dst_pck)
		return GF_OUT_OF_MEM;
	memcpy(output, pcm, frames * channels * 2);
	gf_filter_pck_set_cts(dst_pck, cts);
	gf_filter_pck_set_duration(dst_pck, frames);
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	return gf_filter_pck_send(dst_pck);
}

static GF_Err vgmdec_process(GF_Filter *filter)
{
	GF_FilterPacket *pck;
	const GF_PropertyValue *p;
	const u8 *data;
	u32 size, channels, sample_rate, pending = 0;
	u64 layout, cts = 0;
	u8 *acc = NULL;
	libvgmstream_t *lib;
	libvgmstream_config_t cfg;
	libstreamfile_t *sf;
	GF_Err e = GF_OK;
	GF_VGMDecCtx *ctx = (GF_VGMDecCtx *)gf_filter_get_udta(filter);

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
	if (!data || !size)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_IO_ERR;
	}

	ctx->mem.data = data;
	ctx->mem.size = size;
	p = gf_filter_pid_get_property(ctx->ipid, GF_PROP_PID_FILE_EXT);
	snprintf(ctx->mem.name, sizeof(ctx->mem.name), "stream.%s", (p && p->value.string) ? p->value.string : "vgmstream");

	lib = libvgmstream_init();
	if (!lib)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_OUT_OF_MEM;
	}
	memset(&cfg, 0, sizeof(cfg));
	cfg.ignore_loop = true;
	cfg.force_sfmt = LIBVGMSTREAM_SFMT_PCM16;
	libvgmstream_setup(lib, &cfg);

	sf = vgm_new_sf(&ctx->mem);
	if (!sf || (libvgmstream_open_stream(lib, sf, 0) < 0))
	{
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[VGMDec] vgmstream does not recognise %s, or lacks its codec in this build\n", ctx->mem.name));
		if (sf)
			libstreamfile_close(sf);
		libvgmstream_free(lib);
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_NOT_SUPPORTED;
	}
	libstreamfile_close(sf);

	channels = (u32)lib->format->channels;
	sample_rate = (u32)lib->format->sample_rate;
	if (!channels || !sample_rate || (lib->format->sample_size != 2))
	{
		libvgmstream_free(lib);
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_NON_COMPLIANT_BITSTREAM;
	}
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_SAMPLE_RATE, &PROP_UINT(sample_rate));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_TIMESCALE, &PROP_UINT(sample_rate));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_NUM_CHANNELS, &PROP_UINT(channels));
	layout = vgm_channel_layout(channels);
	if (layout)
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CHANNEL_LAYOUT, &PROP_LONGUINT(layout));
	else
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CHANNEL_LAYOUT, NULL);

	acc = (u8 *)gf_malloc(VGMDEC_PACKET_FRAMES * channels * 2);
	if (!acc)
	{
		libvgmstream_free(lib);
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_OUT_OF_MEM;
	}

	/* Render until vgmstream says the stream is done, gathering its small
	   buffers into packets of VGMDEC_PACKET_FRAMES. */
	while (!lib->decoder->done)
	{
		u32 got, off = 0;
		if (libvgmstream_render(lib) < 0)
		{
			GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[VGMDec] decoding error\n"));
			e = GF_NON_COMPLIANT_BITSTREAM;
			break;
		}
		got = (u32)lib->decoder->buf_samples;
		while (got)
		{
			u32 n = VGMDEC_PACKET_FRAMES - pending;
			if (n > got)
				n = got;
			memcpy(acc + pending * channels * 2, (u8 *)lib->decoder->buf + off * channels * 2, n * channels * 2);
			pending += n;
			off += n;
			got -= n;
			if (pending == VGMDEC_PACKET_FRAMES)
			{
				vgmdec_send(ctx, acc, pending, channels, cts);
				cts += pending;
				pending = 0;
			}
		}
	}
	if (pending)
	{
		vgmdec_send(ctx, acc, pending, channels, cts);
		cts += pending;
	}
	gf_free(acc);
	libvgmstream_free(lib);
	gf_filter_pid_drop_packet(ctx->ipid);

	if (!cts)
		return e ? e : GF_NON_COMPLIANT_BITSTREAM;
	gf_filter_pid_set_eos(ctx->opid);
	return GF_EOS;
}

static const GF_FilterCapability VGMDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT,
		"11k|208|2dx|2dx9|3do|3ds|4|8|800|9tav|a3c|aa3|aaf|aax|abc|abk|acb|acm|acx|ad|adc|adm|adm2|"
		"adp|adpcm|adpcmx|ads|adw|adx|afc|afs2|agsc|ahx|ahv|ai|aix|akb|al|al2|amb|ams|amx|an2|ao|"
		"ap|apc|apm|as4|asbin|asd|asf|asr|ast|at3|at9|at9psv|atsl|atsl3|atsl4|atslx|atx|aud|audio|"
		"audio_data|audiopkg|aus|awa|awc|awd|awx|b1s|baa|baf|bao|baka|bank|bar|bcstm|bcwav|bcv|bdm|"
		"bfstm|bfwav|bg00|bgm|bgw|bigrp|bik|bika|binka|bk2|bkh|bkr|blk|bms|bnk|bnm|bns|bnsf|bo2|"
		"brstm|brstmspm|brwav|brwsd|bsnd|btsnd|bvg|bwav|bx|cads|cat|cbd2|cbx|cd|cfn|chd|chk|ckb|"
		"ckd|cks|cnk|cpk|cps|crd|csa|csb|csmp|cvs|cwav|cwv|cxb|cxk|cxs|d2|da|data|dax|dct|dcs|ddsp|"
		"de2|dec|dic|diva|dmsg|drm|ds2|dsb|dsf|dsp|dspw|dtk|dty|dvi|dyx|e4x|eas|eda|emff|enm|eno|"
		"ens|esf|exa|ezw|fag|fda|fil|fish|flx|fsb|fsv|fwav|fwse|g1l|gbts|gca|gcm|gcub|gcw|ged|gen|"
		"genh|gin|gmd|gms|grn|gsp|gtd|gwb|gwm|h4m|hab|hbd|hca|hd|hd2|hd3|hdr|hdt|his|hps|hsf|hvqm|"
		"hvg|hwx|hx2|hx3|hxc|hxd|hxg|hxx|hwas|hwb|hwd|iab|iadp|iap|idmsf|idsp|idvi|idwav|idxma|ifs|"
		"ikm|ild|ilf|ilv|ima|imc|imf|imx|is14|isb|isd|ish|isws|itl|ivaud|ivag|ivb|ivs|ixa|joe|jstm|"
		"k2sb|ka1a|kat|kces|kcey|km9|kma|kmx|kovs|kno|kns|koe|kraw|ktac|ktsl2asbin|ktss|kvs|kwa|l|"
		"l00|laac|ladpcm|laif|laiff|laifc|lac3|lasf|lbin|ldat|ldt|lep|lflac|lin|lm0|lm1|lm2|lm3|"
		"lm4|lm5|lm6|lm7|lmp2|lmp3|lmp4|lmpc|logg|lopus|lp|lpcm|lpk|lps|lrmh|lse|lsf|lstm|lwav|lwd|"
		"lwma|mab|mad|map|mc3|mca|mcadpcm|mcg|mds|mdsp|mhk|mjh|mi4|mib|mic|mio|mogg|mon|move|mpdsp|"
		"mpds|mpf|mps|ms|msa|msb|msh|msd|mse|msenc|msf|mss|msv|msvp|msx|mta|mta2|mtaf|mtt|mul|mups|"
		"mus|musc|musx|mvb|mwa|mwv|myspd|n64|naac|nds|ndp|new|nlsd|no|nop|nps|npsf|nsa|nsopus|nst|"
		"nfx|nub|nub2|nusnub|nus3audio|nus3bank|nwa|nwav|nxa|nxms|nxse|nxopus|ogg_|ogl|ogs|oma|omu|"
		"oor|opu|opusnsw|opusnx|opusx|oto|ovb|owp|p04|p08|p16|p1d|p2a|p2bt|p3d|past|patch3audio|"
		"pdt|phd|pk|pona|pos|ps3|ps3audio|psf|psh|psn|pth|pwb|qwv|r|rac|rad|rak|ras|rda|res|rkv|"
		"rof|rpgmvo|rrds|rsd|rsf|rsm|rsnd|rsoundast|rsoundsnd|rsp|rstm|rvw|rvws|rwar|rwav|rws|rwsd|"
		"rwx|rxx|s14|s3s|s3v|sab|sad|sag|sam|sb0|sb1|sb2|sb3|sb4|sb5|sb6|sb7|sbk|sbin|sbr|sbv|sig|"
		"slb|sm0|sm1|sm2|sm3|sm4|sm5|sm6|sm7|sc|scd|sch|sd9|sdd|sdl|sdf|sdt|sdx|se|se3|seb|sed|seg|"
		"sem|sf0|sfa|sfl|sfs|sfx|sgb|sgd|sgt|shaa|shsa|skx|sli|smh|smk|smp|sn0|snb|snds|sng|sngw|"
		"snr|sns|snu|snz|sod|sounds|soundstream|son|spt|spk|spm|sps|spsd|spsis14|spsis22|spw|srcd|"
		"sre|srsa|ss2|ssd|ssf|ssm|ssp|sspr|sss|ste|ster|sth|str|stream|strm|sts|stv|sts_cp3|stx|"
		"svag|svs|sw|sw2|swag|swar|swav|swd|switch|switch_audio|sx|sxd|sxd2|sxd3|szd|szd1|szd3|tad|"
		"tgq|tgv|thp|tmx|tra|trk|trs|tsdse3|tsdse4|tun|u0|ue4opus|ueopus|ueba|ulw|um3|usm|utk|uv|v|"
		"v0|va3|vab|vag|vai|vam|vas|vb|vbk|vbx|vca|vcb|vds|vdm|vgi|vgs|vgv|vh|vid|vig|vis|vm4|vms|"
		"vmu|voi|vp6|vpk|vs|vsf|vsv|vxn|w|waa|wac|wad|waf|wam|was|wavc|wave|wavebatch|wavm|wavx|"
		"wax|way|wb|wb2|wbd|wbk|wd|wem|wiive|wic|wip|wlv|wmw|wp2|wpd|wsd|wsi|wst|wua|wv2|wv6|wvd|"
		"wve|wvp|wvs|wvx|wxh|wxv|x|x360audio|xa|xa2|xa30|xai|xag|xau|xav|xb|xbw|xhd|xen|xma|xma2|"
		"xms|xmu|xmv|xnb|xsh|xsf|xsnd|xst|xse|xsew|xss|xvag|xwav|xwb|xmd|xopus|xwc|xwm|xwma|xws|"
		"xwv|ydsp|ymf|zic|zsd|zsm|zss|zwv"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_AUDIO),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
};

GF_FilterRegister VGMDecoderRegister = {
	.name = "vgmdec",
	GF_FS_SET_DESCRIPTION("vgmstream decoder")
		GF_FS_SET_HELP("This filter decodes the audio of hundreds of video game formats (BRSTM, BCSTM, BFSTM, DSP, ADX, HCA, VAG, AT9, XWB and many more) using vgmstream, with its built-in decoders only. Loops are ignored: each file plays once.")
			.private_size = sizeof(GF_VGMDecCtx),
	SETCAPS(VGMDecCaps),
	.configure_pid = vgmdec_configure_pid,
	.process = vgmdec_process,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE vgmdec_register(GF_FilterSession *session)
{
	return &VGMDecoderRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_vgmdec(void) {
    gf_filter_auto_register("vgmdec", vgmdec_register);
}
