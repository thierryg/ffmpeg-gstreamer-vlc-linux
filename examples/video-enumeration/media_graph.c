/* media_graph.c: read the topology of a Media Controller device and print it as text or DOT.
 * Build: gcc -O2 -Wall -o media_graph media_graph.c
 * Usage: ./media_graph /dev/media0          text
 *        ./media_graph -d /dev/media0 | dot -Tsvg -o graph.svg */
#include <errno.h>
#include <fcntl.h>
#include <linux/media.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#define PTR(x) ((__u64)(unsigned long)(x))

/* BOOK:topology */
static int get_topology(int fd, struct media_v2_topology *t)
{
    /* First call: the counts only. Second call: the arrays. Repeat if the graph changed. */
    for (;;) {
        memset(t, 0, sizeof *t);
        if (ioctl(fd, MEDIA_IOC_G_TOPOLOGY, t) < 0)
            return -1;
        __u64 version = t->topology_version;
        t->ptr_entities = PTR(calloc(t->num_entities, sizeof(struct media_v2_entity)));
        t->ptr_interfaces = PTR(calloc(t->num_interfaces, sizeof(struct media_v2_interface)));
        t->ptr_pads = PTR(calloc(t->num_pads, sizeof(struct media_v2_pad)));
        t->ptr_links = PTR(calloc(t->num_links, sizeof(struct media_v2_link)));
        if (ioctl(fd, MEDIA_IOC_G_TOPOLOGY, t) == 0 && t->topology_version == version)
            return 0;
        if (errno != ENOSPC && errno != 0)
            return -1;
    }
}
/* BOOK:end */

static const char *function_name(__u32 f)
{
    switch (f) {
    case MEDIA_ENT_F_CAM_SENSOR: return "camera sensor";
    case MEDIA_ENT_F_IO_V4L: return "video node";
    case MEDIA_ENT_F_PROC_VIDEO_SCALER: return "scaler";
    case MEDIA_ENT_F_PROC_VIDEO_PIXEL_ENC_CONV: return "pixel encoding converter";
    case MEDIA_ENT_F_PROC_VIDEO_PIXEL_FORMATTER: return "pixel formatter";
    case MEDIA_ENT_F_PROC_VIDEO_ISP: return "ISP";
    case MEDIA_ENT_F_VID_IF_BRIDGE: return "interface bridge";
    case MEDIA_ENT_F_LENS: return "lens";
    case MEDIA_ENT_F_FLASH: return "flash";
    case MEDIA_ENT_F_PROC_VIDEO_DECODER: return "decoder";
    case MEDIA_ENT_F_PROC_VIDEO_ENCODER: return "encoder";
    default: return "other";
    }
}

/* BOOK:print */
static void device_node(const struct media_v2_interface *i, char *out, size_t n)
{
    char link[64], target[256];
    snprintf(link, sizeof link, "/sys/dev/char/%u:%u", i->devnode.major, i->devnode.minor);
    ssize_t r = readlink(link, target, sizeof target - 1);
    target[r > 0 ? r : 0] = 0;
    char *base = strrchr(target, '/');
    snprintf(out, n, "/dev/%s", base ? base + 1 : "?");
}

static void print_topology(const struct media_v2_topology *t, int dot)
{
    const struct media_v2_entity *e = (void *)(unsigned long)t->ptr_entities;
    const struct media_v2_interface *in = (void *)(unsigned long)t->ptr_interfaces;
    const struct media_v2_pad *p = (void *)(unsigned long)t->ptr_pads;
    const struct media_v2_link *l = (void *)(unsigned long)t->ptr_links;

    if (dot)
        printf("digraph media {\n rankdir=LR; node "
               "[shape=box,style=filled,fillcolor=\"#e3eefb\"];\n");
    for (unsigned i = 0; i < t->num_entities; i++) {
        char node[80] = "";
        for (unsigned k = 0; k < t->num_links; k++)          /* interface link: node <-> entity */
            for (unsigned j = 0; j < t->num_interfaces; j++)
                if (l[k].source_id == in[j].id && l[k].sink_id == e[i].id)
                    device_node(&in[j], node, sizeof node);
        printf(dot ? " e%u [label=\"%s\\n%s\\n%s\"];\n" : "entity %-3u %-24s %-26s %s\n", e[i].id,
               e[i].name, function_name(e[i].function), node);
    }
    for (unsigned k = 0; k < t->num_links; k++) {
        const struct media_v2_pad *a = NULL, *b = NULL;
        for (unsigned j = 0; j < t->num_pads; j++) {
            if (p[j].id == l[k].source_id) a = &p[j];
            if (p[j].id == l[k].sink_id) b = &p[j];
        }
        if (!a || !b)
            continue;                                        /* an interface link: already used */
        int on = !!(l[k].flags & MEDIA_LNK_FL_ENABLED),
            fixed = !!(l[k].flags & MEDIA_LNK_FL_IMMUTABLE);
        if (dot)
            printf(" e%u -> e%u [label=\"%u:%u\",style=%s];\n", a->entity_id, b->entity_id,
                   a->index, b->index, on ? fixed ? "bold" : "solid" : "dashed");
        else
            printf("link   %u:%u -> %u:%u%s%s\n", a->entity_id, a->index, b->entity_id, b->index,
                   on ? " enabled" : " disabled", fixed ? " immutable" : "");
    }
    if (dot)
        printf("}\n");
}
/* BOOK:end */

int main(int argc, char **argv)
{
    int dot = argc > 1 && !strcmp(argv[1], "-d");
    const char *path = argc > 1 + dot ? argv[1 + dot] : "/dev/media0";
    struct media_device_info info = { 0 };
    struct media_v2_topology t;
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0 || ioctl(fd, MEDIA_IOC_DEVICE_INFO, &info) < 0 || get_topology(fd, &t) < 0) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return 1;
    }
    if (!dot)
        printf("%s: driver=%s model=\"%s\" bus=%s, %u entities, %u links\n", path, info.driver,
               info.model, info.bus_info, t.num_entities, t.num_links);
    print_topology(&t, dot);
    close(fd);
    return 0;
}
