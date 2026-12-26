/* hw_chain.c: from a device node to the hardware, one parent after the other, and who can open
 * it. Build: gcc -O2 -Wall -o hw_chain hw_chain.c $(pkg-config --cflags --libs libudev) Usage:
 * ./hw_chain /dev/video0 [/dev/snd/controlC0 ...] */
#include <errno.h>
#include <grp.h>
#include <libudev.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

/* BOOK:access */
static void print_access(const char *node, const struct stat *st)
{
    struct group *g = getgrgid(st->st_gid);
    /* A non-trivial ACL is stored in an extended attribute: logind adds the user of the seat
     * there */
    ssize_t acl = getxattr(node, "system.posix_acl_access", NULL, 0);
    printf("  access: mode %04o, group %s, extra ACL %s, for this process: %s\n",
           st->st_mode & 07777, g ? g->gr_name : "?", acl > 0 ? "yes" : "no",
           access(node, R_OK | W_OK) == 0 ? "read and write" : strerror(errno));
}
/* BOOK:end */

/* BOOK:chain */
static int show(struct udev *u, const char *node)
{
    struct stat st;
    if (stat(node, &st) < 0 || !S_ISCHR(st.st_mode)) {
        fprintf(stderr, "%s: not a character device\n", node);
        return 1;
    }
    /* The major and minor numbers lead to /sys/dev/char/M:m, whatever the name of the node is */
    struct udev_device *d = udev_device_new_from_devnum(u, 'c', st.st_rdev);
    if (!d)
        return 1;
    printf("%s  subsystem=%s\n", node, udev_device_get_subsystem(d));
    print_access(node, &st);
    static const char *keys[] = { "ID_PATH", "ID_SERIAL", "ID_VENDOR_ID", "ID_MODEL_ID" };
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        const char *v = udev_device_get_property_value(d, keys[i]);
        if (v)
            printf("  %s=%s\n", keys[i], v);
    }
    /* A parent is borrowed from its child: do not unreference it */
    for (struct udev_device *p = d; p; p = udev_device_get_parent(p)) {
        const char *sub = udev_device_get_subsystem(p), *drv = udev_device_get_driver(p);
        const char *name = udev_device_get_sysattr_value(p, "product");
        if (sub)
            printf("  %-12s %-26s driver=%-16s %s\n", sub, udev_device_get_sysname(p),
                   drv ? drv : "-", name ? name : "");
    }
    udev_device_unref(d);
    return 0;
}
/* BOOK:end */

int main(int argc, char **argv)
{
    struct udev *u = udev_new();
    int rc = argc < 2;
    for (int i = 1; u && i < argc; i++)
        rc |= show(u, argv[i]);
    udev_unref(u);
    return rc;
}
