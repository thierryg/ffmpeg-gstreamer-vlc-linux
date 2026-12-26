/* nvcaps.c: ask the NVIDIA driver what NVDEC and NVENC support. No CUDA toolkit is needed:
 * ffnvcodec loads libcuda, libnvcuvid, and libnvidia-encode at run time.
 *   cc nvcaps.c -o nvcaps $(pkg-config --cflags ffnvcodec) -ldl */
#include <ffnvcodec/dynlink_loader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CU(call) do { CUresult r_ = (call); if (r_) { \
    fprintf(stderr, "%s: CUDA error %d\n", #call, r_); return 1; } } while (0)

static const struct { cudaVideoCodec id; const char *name; } dec[] = {
    {cudaVideoCodec_MPEG2, "MPEG-2"}, {cudaVideoCodec_H264, "H.264"}, {cudaVideoCodec_HEVC, "HEVC"},
    {cudaVideoCodec_VP8, "VP8"}, {cudaVideoCodec_VP9, "VP9"}, {cudaVideoCodec_AV1, "AV1"},
    {cudaVideoCodec_JPEG, "JPEG"},
};

static int same(GUID a, GUID b) { return !memcmp(&a, &b, sizeof a); }

/* BOOK:enc */
static int cap(NV_ENCODE_API_FUNCTION_LIST *f, void *enc, GUID codec, NV_ENC_CAPS what)
{
    NV_ENC_CAPS_PARAM p = {.version = NV_ENC_CAPS_PARAM_VER, .capsToQuery = what};
    int v = 0;
    f->nvEncGetEncodeCaps(enc, codec, &p, &v);
    return v;
}

static int encoders(CUcontext ctx)
{
    NvencFunctions *nv = NULL;
    uint32_t max = 0, n = 0;
    if (nvenc_load_functions(&nv, NULL)) { puts("NVENC: library not found"); return 1; }
    nv->NvEncodeAPIGetMaxSupportedVersion(&max);
    printf("NVENC: driver supports API %u.%u, this program was built for %d.%d\n",
           max >> 4, max & 15, NVENCAPI_MAJOR_VERSION, NVENCAPI_MINOR_VERSION);
    if (max < (NVENCAPI_MAJOR_VERSION << 4 | NVENCAPI_MINOR_VERSION)) {
        puts("  the driver is too old for these headers");
        return 1;
    }
    NV_ENCODE_API_FUNCTION_LIST f = {.version = NV_ENCODE_API_FUNCTION_LIST_VER};
    nv->NvEncodeAPICreateInstance(&f);
    NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS o = {
        .version = NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS_VER, .device = ctx,
        .deviceType = NV_ENC_DEVICE_TYPE_CUDA, .apiVersion = NVENCAPI_VERSION};
    void *enc = NULL;
    NVENCSTATUS s = f.nvEncOpenEncodeSessionEx(&o, &enc);
    if (s) { printf("  cannot open a session: %d\n", s); return 1; }
    f.nvEncGetEncodeGUIDCount(enc, &n);
    GUID *g = calloc(n, sizeof *g);
    f.nvEncGetEncodeGUIDs(enc, g, n, &n);
    for (uint32_t i = 0; i < n; i++) {
#define CAP(x) cap(&f, enc, g[i], NV_ENC_CAPS_##x)
        printf("  encode %-5s max %dx%d, B-frames %d, 10-bit %d, 4:4:4 %d, lossless %d, "
               "look-ahead %d\n",
               same(g[i], NV_ENC_CODEC_H264_GUID) ? "H.264" :
               same(g[i], NV_ENC_CODEC_HEVC_GUID) ? "HEVC" :
               same(g[i], NV_ENC_CODEC_AV1_GUID) ? "AV1" : "?",
               CAP(WIDTH_MAX), CAP(HEIGHT_MAX), CAP(NUM_MAX_BFRAMES), CAP(SUPPORT_10BIT_ENCODE),
               CAP(SUPPORT_YUV444_ENCODE), CAP(SUPPORT_LOSSLESS_ENCODE), CAP(SUPPORT_LOOKAHEAD));
    }
    free(g);
    f.nvEncDestroyEncoder(enc);
    nvenc_free_functions(&nv);
    return 0;
}
/* BOOK:end */

int main(void)
{
    CudaFunctions *cu = NULL;
    CuvidFunctions *cv = NULL;
    CUdevice dev;
    CUcontext ctx;
    char name[128];
    int n = 0, rc = 0;
    if (cuda_load_functions(&cu, NULL)) { fprintf(stderr, "libcuda.so.1 not found\n"); return 1; }
    CU(cu->cuInit(0));
    CU(cu->cuDeviceGetCount(&n));
    if (cuvid_load_functions(&cv, NULL)) { puts("NVDEC: libnvcuvid.so.1 not found"); return 1; }
    for (int i = 0; i < n; i++) {
        CU(cu->cuDeviceGet(&dev, i));
        CU(cu->cuDeviceGetName(name, sizeof name, dev));
        CU(cu->cuCtxCreate(&ctx, 0, dev));
        printf("GPU %d: %s\n", i, name);
        /* BOOK:dec */
        for (size_t c = 0; c < sizeof dec / sizeof *dec; c++)
            for (int depth = 8; depth <= 12; depth += 2)
                for (int chroma = 1; chroma <= 3; chroma++) {      /* 4:2:0, 4:2:2, 4:4:4 */
                    CUVIDDECODECAPS k = {.eCodecType = dec[c].id, .eChromaFormat = chroma,
                                         .nBitDepthMinus8 = depth - 8};
                    if (cv->cuvidGetDecoderCaps(&k) == CUDA_SUCCESS && k.bIsSupported)
                        printf("  decode %-6s %2d-bit 4:%s  %ux%u to %ux%u, %d engine(s)\n",
                               dec[c].name, depth,
                                       chroma == 1 ? "2:0" : chroma == 2 ? "2:2" : "4:4",
                               k.nMinWidth, k.nMinHeight, k.nMaxWidth, k.nMaxHeight,
                                       k.nNumNVDECs);
                }
        /* BOOK:end */
        rc |= encoders(ctx);
        cu->cuCtxDestroy(ctx);
    }
    cuvid_free_functions(&cv);
    cuda_free_functions(&cu);
    return rc;
}
