/* lumabar.c: a VLC 3 video filter. It draws a vertical bar whose height is the mean luma, and
 * optionally inverts the picture. Shows a complete module: descriptor, options, callbacks.
 *   make && VLC_PLUGIN_PATH=$PWD/bin vlc --video-filter=lumabar --lumabar-invert FILE */
#define MODULE_STRING "lumabar"
#define N_(s) s                         /* message to translate */
#include <vlc_common.h>
#include <vlc_plugin.h>
#include <vlc_filter.h>
#include <vlc_configuration.h>
#include <vlc_picture.h>

static int  Open(vlc_object_t *);
static void Close(vlc_object_t *);

/* BOOK:descriptor */
vlc_module_begin()
    set_shortname("Luma bar")
    set_description("Draws the mean luma of each picture")
    set_category(CAT_VIDEO)
    set_subcategory(SUBCAT_VIDEO_VFILTER)
    set_capability("video filter", 0)   /* score 0: never chosen automatically */
    add_shortcut("lumabar")
    set_callbacks(Open, Close)
    add_integer_with_range("lumabar-width", 16, 2, 256, N_("Bar width"), N_("In pixels"), false)
    add_bool("lumabar-invert", false, N_("Invert"), N_("Invert the luma plane"), false)
vlc_module_end()
/* BOOK:end */

/* BOOK:filter */
struct filter_sys_t { int width; bool invert; unsigned long count; };

/* One picture in, one picture out. The input reference is ours: release it. */
static picture_t *Filter(filter_t *f, picture_t *in)
{
    struct filter_sys_t *sys = f->p_sys;
    picture_t *out = filter_NewPicture(f);
    if (!out) {
        picture_Release(in);
        return NULL;
    }
    picture_Copy(out, in);              /* pixels, date and properties */

    plane_t *y = &out->p[Y_PLANE];
    uint64_t sum = 0;
    for (int r = 0; r < y->i_visible_lines; r++) {
        uint8_t *row = y->p_pixels + r * y->i_pitch;    /* always the pitch, never the width */
        for (int c = 0; c < y->i_visible_pitch; c++) {
            if (sys->invert) row[c] = 255 - row[c];
            sum += row[c];
        }
    }
    unsigned mean = sum / ((uint64_t)y->i_visible_lines * y->i_visible_pitch);
    int top = y->i_visible_lines - (int)(mean * y->i_visible_lines / 255);
    int w = __MIN(sys->width, y->i_visible_pitch);
    for (int r = 0; r < y->i_visible_lines; r++)
        memset(y->p_pixels + r * y->i_pitch, r < top ? 16 : 235, w);
    if (sys->count++ % 25 == 0)
        msg_Dbg(f, "picture %lu, mean luma %u", sys->count - 1, mean);
    picture_Release(in);
    return out;
}
/* BOOK:end */

/* BOOK:open */
/* Open() is a negotiation: refuse what the filter cannot process. */
static int Open(vlc_object_t *obj)
{
    filter_t *f = (filter_t *)obj;
    vlc_fourcc_t c = f->fmt_in.video.i_chroma;

    if ((c != VLC_CODEC_I420 && c != VLC_CODEC_J420 && c != VLC_CODEC_NV12)
        || c != f->fmt_out.video.i_chroma) {
        msg_Err(f, "chroma %4.4s is not supported", (const char *)&c);
        return VLC_EGENERIC;
    }
    struct filter_sys_t *sys = malloc(sizeof *sys);
    if (!sys)
        return VLC_ENOMEM;
    /* options written in a chain, --sout '...vfilter=lumabar{invert,width=32}...' */
    static const char *const opts[] = { "width", "invert", NULL };
    config_ChainParse(f, "lumabar-", opts, f->p_cfg);
    sys->width = var_InheritInteger(f, "lumabar-width");
    sys->invert = var_InheritBool(f, "lumabar-invert");
    sys->count = 0;
    f->p_sys = sys;
    f->pf_video_filter = Filter;
    msg_Info(f, "attached, %ux%u", f->fmt_in.video.i_visible_width,
             f->fmt_in.video.i_visible_height);
    return VLC_SUCCESS;
}

static void Close(vlc_object_t *obj)
{
    free(((filter_t *)obj)->p_sys);
}
/* BOOK:end */
