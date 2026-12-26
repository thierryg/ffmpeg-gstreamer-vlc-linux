/* pw_enum.c: list the PipeWire objects, and the formats of the nodes.
 * Build: gcc -O2 -Wall -o pw_enum pw_enum.c $(pkg-config --cflags --libs libpipewire-0.3)
 * Usage: ./pw_enum [--monitor]     --monitor keeps running and prints additions and removals */
#include <pipewire/pipewire.h>
#include <spa/debug/types.h>
#include <spa/param/audio/format-utils.h>
#include <spa/param/audio/type-info.h>
#include <spa/param/video/type-info.h>
#include <spa/utils/result.h>
#include <stdio.h>
#include <string.h>

/* BOOK:data */
struct app {
    struct pw_main_loop *loop;
    struct pw_core *core;
    struct pw_registry *registry;
    struct spa_hook core_listener, registry_listener;
    int sync_seq, round, monitor;
    struct spa_list objects;
};
struct object {                         /* one bound proxy: a device or a node */
    struct spa_list link;
    struct app *app;
    uint32_t id;
    struct pw_proxy *proxy;
    struct spa_hook object_listener, proxy_listener;
};
/* BOOK:end */

/* BOOK:param */
static const char *id_name(const struct spa_type_info *table, uint32_t id)
{
    const char *s = spa_debug_type_find_short_name(table, id);
    return s ? s : "?";
}

/* A SPA POD is a self-describing binary value. A Format object holds properties, and each
 * property is a fixed value or a choice (enumeration, range). */
static void print_format(uint32_t node, const struct spa_pod *pod)
{
    uint32_t type, subtype, n, choice;
    if (spa_format_parse(pod, &type, &subtype) < 0)
        return;
    printf("    node %u EnumFormat %s/%s", node, id_name(spa_type_media_type, type),
           id_name(spa_type_media_subtype, subtype));
    const struct spa_pod_prop *p;
    SPA_POD_OBJECT_FOREACH((const struct spa_pod_object *)pod, p) {
        const struct spa_pod *v = spa_pod_get_values(&p->value, &n, &choice);
        if (p->key == SPA_FORMAT_AUDIO_format && n > 0) {
            const uint32_t *ids = SPA_POD_BODY_CONST(v);
            printf(" formats:");
            for (uint32_t i = choice == SPA_CHOICE_None ? 0 : 1; i < n; i++)   /* 0 = default */
                printf(" %s", id_name(spa_type_audio_format, ids[i]));
        } else if (p->key == SPA_FORMAT_AUDIO_rate || p->key == SPA_FORMAT_AUDIO_channels) {
            const int32_t *i = SPA_POD_BODY_CONST(v);
            printf(p->key == SPA_FORMAT_AUDIO_rate ? " rate:" : " channels:");
            if (choice == SPA_CHOICE_Range && n >= 3)
                printf(" %d-%d", i[1], i[2]);
            else
                printf(" %d", i[0]);
        }
    }
    printf("\n");
}
/* BOOK:end */

/* BOOK:node */
static void on_node_info(void *data, const struct pw_node_info *info)
{
    struct object *o = data;
    if (!(info->change_mask & PW_NODE_CHANGE_MASK_PARAMS))
        return;
    for (uint32_t i = 0; i < info->n_params; i++)            /* struct spa_param_info */
        if (info->params[i].id == SPA_PARAM_EnumFormat &&
            (info->params[i].flags & SPA_PARAM_INFO_READ))
            pw_node_enum_params((struct pw_node *)o->proxy, 0, SPA_PARAM_EnumFormat, 0, 16, NULL);
}
static void on_node_param(void *data, int seq, uint32_t id, uint32_t index, uint32_t next,
                          const struct spa_pod *param)
{
    struct object *o = data;
    if (id == SPA_PARAM_EnumFormat && param)
        print_format(o->id, param);
}
static const struct pw_node_events node_events = {
    PW_VERSION_NODE_EVENTS, .info = on_node_info, .param = on_node_param };

static void on_device_info(void *data, const struct pw_device_info *info)
{
    struct object *o = data;
    if (info->props && (info->change_mask & PW_DEVICE_CHANGE_MASK_PROPS))
        printf("    device %u api=%s path=%s\n", o->id,
               spa_dict_lookup(info->props, PW_KEY_DEVICE_API) ?: "-",
               spa_dict_lookup(info->props, "api.alsa.path") ?:
               spa_dict_lookup(info->props, "api.v4l2.path") ?: "-");
}
static const struct pw_device_events device_events = {
    PW_VERSION_DEVICE_EVENTS, .info = on_device_info };
/* BOOK:end */

/* BOOK:registry */
static void on_proxy_removed(void *data) { pw_proxy_destroy(((struct object *)data)->proxy); }
static void on_proxy_destroy(void *data)
{
    struct object *o = data;
    spa_hook_remove(&o->object_listener);
    spa_hook_remove(&o->proxy_listener);
    spa_list_remove(&o->link);                /* the memory itself belongs to the proxy */
}
static const struct pw_proxy_events proxy_events = {
    PW_VERSION_PROXY_EVENTS, .removed = on_proxy_removed, .destroy = on_proxy_destroy };

static void on_global(void *data, uint32_t id, uint32_t permissions, const char *type,
                      uint32_t version, const struct spa_dict *props)
{
    struct app *app = data;
    const char *kind = strrchr(type, ':');
    const char *name = props ? spa_dict_lookup(props, PW_KEY_NODE_NAME) ?:
        spa_dict_lookup(props, PW_KEY_DEVICE_NAME) ?: spa_dict_lookup(props, PW_KEY_PORT_NAME) ?:
        spa_dict_lookup(props, PW_KEY_APP_NAME) ?: spa_dict_lookup(props, PW_KEY_MODULE_NAME) ?:
        spa_dict_lookup(props, PW_KEY_FACTORY_NAME) ?:
        spa_dict_lookup(props, PW_KEY_CORE_NAME) : NULL;
    printf("+ %3u %-9s %-32s %s\n", id, kind ? kind + 1 : type, name ? name : "",
           (props ? spa_dict_lookup(props, PW_KEY_MEDIA_CLASS) : NULL) ?: "");

    int is_node = !strcmp(type, PW_TYPE_INTERFACE_Node);
    if (!is_node && strcmp(type, PW_TYPE_INTERFACE_Device))
        return;
    /* The registry gives a summary. Binding creates a proxy that gives all the details. */
    struct pw_proxy *px = pw_registry_bind(app->registry, id, type,
                                           is_node ? PW_VERSION_NODE : PW_VERSION_DEVICE,
                                           sizeof(struct object));
    if (!px)
        return;
    struct object *o = pw_proxy_get_user_data(px);
    *o = (struct object){ .app = app, .id = id, .proxy = px };
    spa_list_append(&app->objects, &o->link);
    pw_proxy_add_listener(px, &o->proxy_listener, &proxy_events, o);
    if (is_node)
        pw_node_add_listener((struct pw_node *)px, &o->object_listener, &node_events, o);
    else
        pw_device_add_listener((struct pw_device *)px, &o->object_listener, &device_events, o);
}
static void on_global_remove(void *data, uint32_t id) { printf("- %3u\n", id); }
static const struct pw_registry_events registry_events = {
    PW_VERSION_REGISTRY_EVENTS, .global = on_global, .global_remove = on_global_remove };
/* BOOK:end */

/* BOOK:sync */
/* Everything is asynchronous. pw_core_sync() asks the server to answer "done" after all the
 * earlier requests. Round 0: globals received. Round 1: infos. Round 2: params. */
static void on_core_done(void *data, uint32_t id, int seq)
{
    struct app *app = data;
    if (id != PW_ID_CORE || seq != app->sync_seq)
        return;
    if (++app->round < 3)
        app->sync_seq = pw_core_sync(app->core, PW_ID_CORE, 0);
    else if (!app->monitor)
        pw_main_loop_quit(app->loop);
    else
        printf("-- initial list complete, waiting for changes --\n");
    fflush(stdout);
}
static void on_core_error(void *data, uint32_t id, int seq, int res, const char *message)
{
    fprintf(stderr, "error on object %u: %s (%s)\n", id, message, spa_strerror(res));
    if (id == PW_ID_CORE && res == -EPIPE)                   /* the daemon is gone */
        pw_main_loop_quit(((struct app *)data)->loop);
}
static const struct pw_core_events core_events = {
    PW_VERSION_CORE_EVENTS, .done = on_core_done, .error = on_core_error };

int main(int argc, char **argv)
{
    struct app app = { .monitor = argc > 1 && !strcmp(argv[1], "--monitor") };
    setvbuf(stdout, NULL, _IOLBF, 0);
    pw_init(&argc, &argv);
    spa_list_init(&app.objects);
    app.loop = pw_main_loop_new(NULL);
    struct pw_context *ctx = pw_context_new(pw_main_loop_get_loop(app.loop), NULL, 0);
    app.core = pw_context_connect(ctx, NULL, 0);
    if (!app.core) {
        perror("cannot connect to PipeWire");
        return 1;
    }
    pw_core_add_listener(app.core, &app.core_listener, &core_events, &app);
    app.registry = pw_core_get_registry(app.core, PW_VERSION_REGISTRY, 0);
    pw_registry_add_listener(app.registry, &app.registry_listener, &registry_events, &app);
    app.sync_seq = pw_core_sync(app.core, PW_ID_CORE, 0);
    pw_main_loop_run(app.loop);

    struct object *o, *tmp;
    spa_list_for_each_safe(o, tmp, &app.objects, link)
        pw_proxy_destroy(o->proxy);
    pw_proxy_destroy((struct pw_proxy *)app.registry);
    pw_core_disconnect(app.core);
    pw_context_destroy(ctx);
    pw_main_loop_destroy(app.loop);
    pw_deinit();
    return 0;
}
/* BOOK:end */
