/* drm_enum.c: list the DRM devices, their connectors, modes, planes, and the audio side of EDID.
 * Build: gcc -O2 -Wall -o drm_enum drm_enum.c $(pkg-config --cflags --libs libdrm)
 * Usage: ./drm_enum      no root, no DRM master: nothing is changed on the screen */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

/* BOOK:edid */
/* Does the monitor have speakers? CEA extension block, tag 1 = short audio descriptors. */
static void edid_audio(int fd, drmModeConnector *c)
{
    for (int i = 0; i < c->count_props; i++) {
        drmModePropertyRes *p = drmModeGetProperty(fd, c->props[i]);
        if (p && !strcmp(p->name, "EDID") && c->prop_values[i]) {
            drmModePropertyBlobRes *b = drmModeGetPropertyBlob(fd, c->prop_values[i]);
            const unsigned char *e = b ? b->data : NULL;
            for (unsigned x = 128; e && x + 127 < b->length; x += 128)
                for (unsigned o = x + 4; e[x] == 2 && o < x + e[x + 2]; o += (e[o] & 31) + 1)
                    if (e[o] >> 5 == 1)
                        for (unsigned k = o + 1; k + 2 <= o + (e[o] & 31); k += 3)
                            printf("      audio format %u, %u channels, rates mask 0x%02x\n",
                                   e[k] >> 3 & 15, (e[k] & 7) + 1, e[k + 1]);
            drmModeFreePropertyBlob(b);
        }
        drmModeFreeProperty(p);
    }
}
/* BOOK:end */

/* BOOK:connectors */
static void list_kms(const char *path)
{
    int fd = open(path, O_RDWR | O_CLOEXEC);
    drmModeRes *r = fd >= 0 ? drmModeGetResources(fd) : NULL;
    if (!r) {
        printf("    %s: no display engine or no access (%s)\n", path, strerror(errno));
        if (fd >= 0) close(fd);
        return;
    }
    printf("    %d CRTCs, %d connectors, framebuffer up to %ux%u\n", r->count_crtcs,
           r->count_connectors, r->max_width, r->max_height);
    for (int i = 0; i < r->count_connectors; i++) {
        /* ...Current(): cached state. drmModeGetConnector() probes the cable: 100 ms */
        drmModeConnector *c = drmModeGetConnectorCurrent(fd, r->connectors[i]);
        if (!c)
            continue;
        printf("    %s-%u: %s, %ux%u mm, %d modes",
               drmModeGetConnectorTypeName(c->connector_type), c->connector_type_id,
               c->connection == DRM_MODE_CONNECTED      ? "connected"
               : c->connection == DRM_MODE_DISCONNECTED ? "disconnected"
                                                        : "unknown",
               c->mmWidth, c->mmHeight, c->count_modes);
        for (int m = 0; m < c->count_modes; m++)
            if (c->modes[m].type & DRM_MODE_TYPE_PREFERRED)
                printf(", preferred %s@%u", c->modes[m].name, c->modes[m].vrefresh);
        printf("\n");
        edid_audio(fd, c);
        drmModeFreeConnector(c);
    }
    drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
    drmModePlaneRes *pr = drmModeGetPlaneResources(fd);
    for (unsigned i = 0; pr && i < pr->count_planes; i++) {
        drmModePlane *p = drmModeGetPlane(fd, pr->planes[i]);
        int nv12 = 0;
        for (unsigned f = 0; p && f < p->count_formats; f++)
            nv12 |= !memcmp(&p->formats[f], "NV12", 4);
        if (p)
            printf("    plane %u: %u formats%s\n", p->plane_id, p->count_formats,
                   nv12 ? ", NV12: direct video display possible" : "");
        drmModeFreePlane(p);
    }
    drmModeFreePlaneResources(pr);
    drmModeFreeResources(r);
    close(fd);
}
/* BOOK:end */

/* BOOK:devices */
int main(void)
{
    drmDevicePtr dev[16];
    int n = drmGetDevices2(0, dev, 16);
    for (int i = 0; i < n; i++) {
        drmDevicePtr d = dev[i];
        printf("device %d:", i);
        if (d->bustype == DRM_BUS_PCI)
            printf(" pci %04x:%02x:%02x.%x [%04x:%04x]", d->businfo.pci->domain,
                   d->businfo.pci->bus, d->businfo.pci->dev, d->businfo.pci->func,
                   d->deviceinfo.pci->vendor_id, d->deviceinfo.pci->device_id);
        else
            printf(" bus type %d", d->bustype);
        for (int t = 0; t < DRM_NODE_MAX; t++) {
            if (!(d->available_nodes & 1 << t))
                continue;
            printf(" %s", d->nodes[t]);
        }
        printf("\n");
        const char *node = d->available_nodes & 1 << DRM_NODE_RENDER ? d->nodes[DRM_NODE_RENDER]
                                                                    : d->nodes[DRM_NODE_PRIMARY];
        int fd = open(node, O_RDWR | O_CLOEXEC);
        drmVersionPtr v = fd >= 0 ? drmGetVersion(fd) : NULL;
        uint64_t prime = 0;
        if (v)
            printf("    driver %s %d.%d.%d (%s), DMA-BUF: %s\n", v->name, v->version_major,
                   v->version_minor, v->version_patchlevel, v->desc,
                   drmGetCap(fd, DRM_CAP_PRIME, &prime) ? "unknown" : prime & 3 ? "yes" : "no");
        else
            printf("    %s: %s\n", node, strerror(errno));
        drmFreeVersion(v);
        if (fd >= 0) close(fd);
        if (d->available_nodes & 1 << DRM_NODE_PRIMARY)
            list_kms(d->nodes[DRM_NODE_PRIMARY]);
    }
    drmFreeDevices(dev, n > 0 ? n : 0);
    return n > 0 ? 0 : 1;
}
/* BOOK:end */
