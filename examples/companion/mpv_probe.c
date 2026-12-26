/* mpv_probe.c: play a file with libmpv without window or sound, and print what mpv really used.
 *   gcc mpv_probe.c -o mpv_probe $(pkg-config --cflags --libs mpv) && ./mpv_probe file.mp4 */
#include <locale.h>
#include <mpv/client.h>
#include <stdio.h>

static void show(mpv_handle *m, const char *name)
{
	char *v = mpv_get_property_string(m, name);	/* NULL when it is not available */
	printf("%-22s %s\n", name, v ? v : "-");
	mpv_free(v);
}

int main(int argc, char **argv)
{
	if (argc < 2)
		return fprintf(stderr, "usage: %s FILE\n", argv[0]), 2;
	setlocale(LC_NUMERIC, "C");			/* required by libmpv */
	mpv_handle *m = mpv_create();
	if (!m)
		return 1;
	mpv_set_option_string(m, "vo", "null");
	mpv_set_option_string(m, "ao", "null");
	mpv_set_option_string(m, "hwdec", "auto-safe");
	if (mpv_initialize(m) < 0)
		return 1;
	mpv_command(m, (const char *[]){"loadfile", argv[1], NULL});
	int rc = 1;
	/* BOOK:events */
	for (;;) {					/* every notification arrives here */
		mpv_event *e = mpv_wait_event(m, 10);
		if (e->event_id == MPV_EVENT_NONE || e->event_id == MPV_EVENT_SHUTDOWN)
			break;
		if (e->event_id == MPV_EVENT_PLAYBACK_RESTART) {	/* first frame shown */
			static const char *const p[] = {
				"video-codec", "width", "height", "container-fps", "hwdec-current",
				"video-params/pixelformat", "audio-codec-name", "duration"};
			for (size_t i = 0; i < sizeof(p) / sizeof(*p); i++)
				show(m, p[i]);
			rc = 0;
		}
		if (e->event_id == MPV_EVENT_END_FILE) {
			mpv_event_end_file *f = e->data;
			printf("end: %s\n", mpv_error_string(f->error));	/* 0 is "success" */
			break;
		}
	}
	/* BOOK:end */
	mpv_terminate_destroy(m);
	return rc;
}
