/* pool.c: memory, allocators and buffer pools. No pipeline: only the objects that carry data. */
#include <gst/allocators/gstdmabuf.h>
#include <gst/video/video.h>

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);

    /* BOOK:pool */
    GstCaps *caps = gst_caps_from_string("video/x-raw,format=NV12,width=1366,height=768,"
                                         "framerate=30/1");
    GstVideoInfo vi;
    gst_video_info_from_caps(&vi, caps);

    GstBufferPool *pool = gst_video_buffer_pool_new();
    GstStructure *cfg = gst_buffer_pool_get_config(pool);
    gst_buffer_pool_config_set_params(cfg, caps, vi.size, 2, 4);        /* min 2, max 4 */
    gst_buffer_pool_config_add_option(cfg, GST_BUFFER_POOL_OPTION_VIDEO_META);
    gst_buffer_pool_config_add_option(cfg, GST_BUFFER_POOL_OPTION_VIDEO_ALIGNMENT);
    GstVideoAlignment al;
    gst_video_alignment_reset(&al);
    for (int i = 0; i < GST_VIDEO_MAX_PLANES; i++)
        al.stride_align[i] = 63;                            /* a mask: multiples of 64 bytes */
    gst_buffer_pool_config_set_video_alignment(cfg, &al);
    if (!gst_buffer_pool_set_config(pool, cfg))             /* takes the ownership of cfg */
        g_printerr("the pool changed the configuration\n");
    gst_buffer_pool_set_active(pool, TRUE);                 /* allocates the minimum */

    GstBuffer *b[5] = { 0 };
    GstBufferPoolAcquireParams nowait = { .flags = GST_BUFFER_POOL_ACQUIRE_FLAG_DONTWAIT };
    for (int i = 0; i < 5; i++) {
        GstFlowReturn r = gst_buffer_pool_acquire_buffer(pool, &b[i], &nowait);
        g_print("acquire %d: %s\n", i, gst_flow_get_name(r));    /* the fifth one is refused */
    }
    GstVideoMeta *m = gst_buffer_get_video_meta(b[0]);
    g_print("width 1366, stride %d, plane 1 at offset %" G_GSIZE_FORMAT "\n", m->stride[0],
            m->offset[1]);
    void *first = b[0];
    gst_buffer_unref(b[0]);                                 /* returns to the pool, not freed */
    gst_buffer_pool_acquire_buffer(pool, &b[0], NULL);
    g_print("same buffer again: %s\n", b[0] == first ? "yes" : "no");
    /* BOOK:end */
    for (int i = 0; i < 4; i++)
        gst_buffer_unref(b[i]);
    gst_buffer_pool_set_active(pool, FALSE);
    gst_object_unref(pool);

    /* BOOK:memory */
    GstBuffer *buf = gst_buffer_new();
    gst_buffer_append_memory(buf, gst_allocator_alloc(NULL, 4096, NULL));
    gst_buffer_append_memory(buf, gst_memory_new_wrapped(GST_MEMORY_FLAG_READONLY,
        (gpointer)"static header", 13, 0, 13, NULL, NULL));
    GstBuffer *shared = gst_buffer_copy(buf);       /* new buffer, same memory: no byte copied */
    g_print("%u memories, %" G_GSIZE_FORMAT " bytes, shared: %s, dmabuf: %s\n",
            gst_buffer_n_memory(buf), gst_buffer_get_size(buf),
            gst_buffer_peek_memory(buf, 0) == gst_buffer_peek_memory(shared, 0) ? "yes" : "no",
            gst_is_dmabuf_memory(gst_buffer_peek_memory(buf, 0)) ? "yes" : "no");
    GstMapInfo map;
    if (gst_buffer_map(buf, &map, GST_MAP_READ)) {  /* 2 memories: this call merges, so copies */
        g_print("mapped %" G_GSIZE_FORMAT " contiguous bytes\n", map.size);
        gst_buffer_unmap(buf, &map);
    }
    /* BOOK:end */
    g_print("writable: %s\n", gst_buffer_is_writable(buf) ? "yes" : "no");
    gst_buffer_unref(shared);
    gst_buffer_unref(buf);
    gst_caps_unref(caps);
    return 0;
}
