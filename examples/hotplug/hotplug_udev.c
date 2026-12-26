/* hotplug_udev.c: list the media devices, then report changes with a stable identity.
 * Build: gcc -O2 -Wall -o hotplug_udev hotplug_udev.c $(pkg-config --cflags --libs libudev alsa)
 * Usage: ./hotplug_udev [SECONDS]      0 or nothing: until Ctrl+C */
#include <alsa/asoundlib.h>
#include <libudev.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <sys/timerfd.h>
#include <unistd.h>

/* BOOK:identity */
/* The names card1 and video3 follow the order of arrival. These properties survive. */
static void print_device(struct udev_device *d, const char *action)
{
    const char *serial = udev_device_get_property_value(d, "ID_SERIAL");
    const char *path = udev_device_get_property_value(d, "ID_PATH");
    const char *node = udev_device_get_devnode(d);
    printf("%-7s %-12s %-20s id=%s port=%s\n", action, udev_device_get_subsystem(d),
           node ? node : udev_device_get_sysname(d), serial ? serial : "-", path ? path : "-");
}

/* A sound card with at least one capture PCM is a possible microphone */
static int has_capture(int card)
{
    char name[16];
    snd_ctl_t *ctl;
    snd_pcm_info_t *info;
    int dev = -1, found = 0;
    snprintf(name, sizeof name, "hw:%d", card);
    if (snd_ctl_open(&ctl, name, SND_CTL_NONBLOCK) < 0)
        return 0;
    snd_pcm_info_alloca(&info);
    while (!found && snd_ctl_pcm_next_device(ctl, &dev) == 0 && dev >= 0) {
        snd_pcm_info_set_device(info, dev);
        snd_pcm_info_set_stream(info, SND_PCM_STREAM_CAPTURE);
        found = snd_ctl_pcm_info(ctl, info) == 0;
    }
    snd_ctl_close(ctl);
    return found;
}
/* BOOK:end */

/* BOOK:filter */
/* One physical device creates many events (card, control, PCM, sequencer). Keep the useful one:
 * for sound, the "change" event with SOUND_INITIALIZED, sent when all the nodes are ready. */
static int interesting(struct udev_device *d, const char *action)
{
    const char *sub = udev_device_get_subsystem(d), *name = udev_device_get_sysname(d);
    if (!strcmp(sub, "video4linux"))
        return !strncmp(name, "video", 5);
    if (!strcmp(sub, "sound"))
        return !strncmp(name, "card", 4) && (strcmp(action, "remove") == 0 ||
               udev_device_get_property_value(d, "SOUND_INITIALIZED"));
    if (!strcmp(sub, "drm")) /* a cable was connected or removed */
        return udev_device_get_property_value(d, "HOTPLUG") || !strcmp(action, "list");
    return !strcmp(sub, "media");
}

static void handle(struct udev_device *d, const char *action)
{
    if (!interesting(d, action))
        return;
    print_device(d, action);
    const char *name = udev_device_get_sysname(d);
    if (strcmp(action, "remove") && !strncmp(name, "card", 4) &&
        !strcmp(udev_device_get_subsystem(d), "sound"))
        printf("        %s\n", has_capture(atoi(name + 4)) ? "microphone or line input available"
                                                          : "playback only");
    fflush(stdout);
}
/* BOOK:end */

/* BOOK:main */
int main(int argc, char **argv)
{
    static const char *subsystems[] = { "sound", "video4linux", "media", "drm" };
    struct udev *u = udev_new();
    struct udev_monitor *mon = udev_monitor_new_from_netlink(u, "udev"); /* after the rules */
    struct udev_enumerate *en = udev_enumerate_new(u);
    if (!mon || !en)
        return 1;
    for (int i = 0; i < 4; i++) {
        udev_monitor_filter_add_match_subsystem_devtype(mon, subsystems[i], NULL);
        udev_enumerate_add_match_subsystem(en, subsystems[i]);
    }
    /* Listen first, enumerate second. Otherwise a device can appear between the two. */
    udev_monitor_enable_receiving(mon);
    udev_enumerate_scan_devices(en);
    struct udev_list_entry *e;
    udev_list_entry_foreach(e, udev_enumerate_get_list_entry(en)) {
        struct udev_device *d = udev_device_new_from_syspath(u, udev_list_entry_get_name(e));
        if (d)
            handle(d, "list");
        udev_device_unref(d);
    }
    udev_enumerate_unref(en);
    printf("ready\n");
    fflush(stdout);

    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    sigprocmask(SIG_BLOCK, &mask, NULL);
    struct itimerspec t = { .it_value.tv_sec = argc > 1 ? atoi(argv[1]) : 0 };
    struct pollfd p[3] = { { udev_monitor_get_fd(mon), POLLIN, 0 },
                           { signalfd(-1, &mask, SFD_CLOEXEC), POLLIN, 0 },
                           { timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC), POLLIN, 0 } };
    timerfd_settime(p[2].fd, 0, &t, NULL);
    while (poll(p, 3, -1) > 0 && !(p[1].revents | p[2].revents)) {
        struct udev_device *d = udev_monitor_receive_device(mon);
        if (d) {
            handle(d, udev_device_get_action(d));
            udev_device_unref(d);
        }
    }
    udev_monitor_unref(mon);
    udev_unref(u);
    return 0;
}
/* BOOK:end */
