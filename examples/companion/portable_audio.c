/* portable_audio.c: list the devices and play a tone with miniaudio (one header, no link to ALSA).
 *   gcc portable_audio.c -o portable_audio -lpthread -lm -ldl ; ./portable_audio [seconds] */
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
#include <stdio.h>
#include <stdlib.h>

static void callback(ma_device *d, void *out, const void *in, ma_uint32 frames)
{
	(void)in;					/* real-time thread: no lock, no allocation */
	ma_waveform_read_pcm_frames(d->pUserData, out, frames, NULL);
}

int main(int argc, char **argv)
{
	ma_context ctx;
	ma_device_info *play, *cap;
	ma_uint32 np, nc;
	if (ma_context_init(NULL, 0, NULL, &ctx) || ma_context_get_devices(&ctx, &play, &np, &cap, &nc))
		return 1;
	printf("back end: %s\n", ma_get_backend_name(ctx.backend));
	for (ma_uint32 i = 0; i < np; i++)
		printf("playback %u: %s%s\n", i, play[i].name, play[i].isDefault ? " (default)" : "");
	for (ma_uint32 i = 0; i < nc; i++)
		printf("capture  %u: %s%s\n", i, cap[i].name, cap[i].isDefault ? " (default)" : "");

	/* BOOK:play */
	ma_waveform wave;
	ma_waveform_config wc = ma_waveform_config_init(ma_format_f32, 2, 48000,
							ma_waveform_type_sine, 0.1, 440);
	ma_waveform_init(&wc, &wave);
	ma_device_config dc = ma_device_config_init(ma_device_type_playback);
	dc.playback.format = ma_format_f32;
	dc.playback.channels = 2;
	dc.sampleRate = 48000;
	dc.dataCallback = callback;
	dc.pUserData = &wave;
	ma_device dev;
	if (ma_device_init(&ctx, &dc, &dev) || ma_device_start(&dev))
		return fprintf(stderr, "no playback device\n"), 1;
	/* BOOK:end */
	printf("playing on %s, native rate %u Hz, period %u frames\n", dev.playback.name,
	       dev.playback.internalSampleRate, dev.playback.internalPeriodSizeInFrames);
	ma_sleep(argc > 1 ? atoi(argv[1]) * 1000 : 1000);
	ma_device_uninit(&dev);
	ma_context_uninit(&ctx);
	return 0;
}
