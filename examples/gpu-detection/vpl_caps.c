/* vpl_caps.c: list the Intel VPL implementations and their encoders and decoders.
 *   cc vpl_caps.c -o vpl_caps $(pkg-config --cflags --libs vpl) */
#include <stdio.h>
#include <vpl/mfx.h>

/* BOOK:vpl */
int main(void)
{
    mfxLoader ld = MFXLoad();
    int found = 0;
    for (mfxU32 i = 0; ; i++) {
        mfxImplDescription *d;
        mfxStatus s = MFXEnumImplementations(ld, i, MFX_IMPLCAPS_IMPLDESCSTRUCTURE, (mfxHDL *)&d);
        if (s == MFX_ERR_NOT_FOUND)
            break;
        if (s != MFX_ERR_NONE)
            continue;
        found++;
        printf("%s: API %d.%d, %s, vendor 0x%x, device %s\n", d->ImplName, d->ApiVersion.Major,
               d->ApiVersion.Minor, d->Impl == MFX_IMPL_TYPE_HARDWARE ? "hardware" : "software",
               d->VendorID, d->Dev.DeviceID);
        for (int k = 0; k < d->Dec.NumCodecs; k++)
            printf("  decode %.4s: %d profile(s)\n", (char *)&d->Dec.Codecs[k].CodecID,
                   d->Dec.Codecs[k].NumProfiles);
        for (int k = 0; k < d->Enc.NumCodecs; k++)
            printf("  encode %.4s: %d profile(s), bidirectional prediction %s\n",
                   (char *)&d->Enc.Codecs[k].CodecID, d->Enc.Codecs[k].NumProfiles,
                   d->Enc.Codecs[k].BiDirectionalPrediction ? "yes" : "no");
        MFXDispReleaseImplDescription(ld, d);
    }
    MFXUnload(ld);
    if (!found)
        fprintf(stderr, "no VPL implementation: install the runtime (libmfx-gen or libmfx)\n");
    return !found;
}
/* BOOK:end */
