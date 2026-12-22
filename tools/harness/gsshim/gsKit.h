/* shim nativo de gsKit: mismas macros que gsKit (gsInit.h, gsTexture.h, gsPrimitive.h) */
#pragma once
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef volatile uint32_t vu32;
typedef struct { u32 CurrentPointer; } GSGLOBAL;
typedef struct { u32 Width, Height; u8 PSM; u32 Vram; u32 TBW; u32 Filter; void *Mem; } GSTEXTURE;
#define GS_PSM_CT32 0x00
#define GS_PSM_CT16 0x02
#define GS_PSM_CT16S 0x0A
#define GS_PSM_T8 0x13
#define GS_PSM_T4 0x14
#define GS_PRIM_PRIM_SPRITE 0x06
#define GS_PRIM 0x00
#define GS_RGBAQ 0x01
#define GS_UV 0x03
#define GS_XYZ2 0x05
#define GS_TEX0_2 0x07
#define GS_CLAMP_2 0x09
#define GS_TEX1_2 0x15
#define GS_XYOFFSET_2 0x19
#define GS_PRMODECONT 0x1a
#define GS_TEXCLUT 0x1c
#define GS_TEXA 0x3b
#define GS_TEXFLUSH 0x3f
#define GS_SCISSOR_2 0x41
#define GS_ALPHA_2 0x43
#define GS_DTHE 0x45
#define GS_COLCLAMP 0x46
#define GS_TEST_2 0x48
#define GS_PABE 0x49
#define GS_FBA_2 0x4b
#define GS_FRAME_2 0x4d
#define GS_ZBUF_2 0x4f
#define GS_BITBLTBUF 0x50
#define GS_TRXPOS 0x51
#define GS_TRXREG 0x52
#define GS_TRXDIR 0x53
#define GS_SETREG_FRAME(fbp, fbw, psm, fbmask) ((u64)(fbp) | ((u64)(fbw) << 16) | ((u64)(psm) << 24) | ((u64)(fbmask) << 32))
#define GS_SETREG_SCISSOR(scax0, scax1, scay0, scay1) ((u64)(scax0) | ((u64)(scax1) << 16) | ((u64)(scay0) << 32) | ((u64)(scay1) << 48))
#define GS_SETREG_XYOFFSET(ofx, ofy) ((u64)(ofx) | ((u64)(ofy) << 32))
#define GS_SETREG_ZBUF(zbp, psm, zmsk) ((u64)(zbp) | ((u64)(psm) << 24) | ((u64)(zmsk) << 32))
#define GS_SETREG_TEST(ate, atst, aref, afail, date, datm, zte, ztst) ((u64)(ate) | ((u64)(atst) << 1) | ((u64)(aref) << 4) | ((u64)(afail) << 12) | ((u64)(date) << 14) | ((u64)(datm) << 15) | ((u64)(zte) << 16) | ((u64)(ztst) << 17))
#define GS_SETREG_ALPHA(A, B, C, D, FIX) (((u64)(A) << 0) | ((u64)(B) << 2) | ((u64)(C) << 4) | ((u64)(D) << 6) | ((u64)(FIX) << 32))
#define GS_SETREG_TEX1(lcm, mxl, mmag, mmin, mtba, l, k) ((u64)(lcm) | ((u64)(mxl) << 2) | ((u64)(mmag) << 5) | ((u64)(mmin) << 6) | ((u64)(mtba) << 9) | ((u64)(l) << 19) | ((u64)(k) << 32))
#define GS_SETREG_CLAMP(wms, wmt, minu, maxu, minv, maxv) ((u64)(wms) | ((u64)(wmt) << 2) | ((u64)(minu) << 4) | ((u64)(maxu) << 14) | ((u64)(minv) << 24) | ((u64)(maxv) << 34))
#define GS_SETREG_TEXA(ta0, aem, ta1) ((u64)(ta0) | ((u64)(aem) << 15) | ((u64)(ta1) << 32))
#define GS_SETREG_RGBAQ(r, g, b, a, q) ((u64)(r) | ((u64)(g) << 8) | ((u64)(b) << 16) | ((u64)(a) << 24) | ((u64)(q) << 32))
#define GS_SETREG_PRIM(prim, iip, tme, fge, abe, aa1, fst, ctxt, fix) ((u64)(prim) | ((u64)(iip) << 3) | ((u64)(tme) << 4) | ((u64)(fge) << 5) | ((u64)(abe) << 6) | ((u64)(aa1) << 7) | ((u64)(fst) << 8) | ((u64)(ctxt) << 9) | ((u64)(fix) << 10))
#define GS_SETREG_XYZ(x, y, z) ((u64)(x) | ((u64)(y) << 16) | ((u64)(z) << 32))
#define GS_SETREG_XYZ2 GS_SETREG_XYZ
#define GS_SETREG_UV(u, v) ((u64)(u) | ((u64)(v) << 16))
#define GS_SETREG_TEXCLUT(cbw, cou, cov) ((u64)(cbw) | ((u64)(cou) << 6) | ((u64)(cov) << 12))
#define GS_SETREG_TRXPOS(ssax, ssay, dsax, dsay, dir) ((u64)(ssax) | ((u64)(ssay) << 16) | ((u64)(dsax) << 32) | ((u64)(dsay) << 48) | ((u64)(dir) << 59))
#define GS_SETREG_TRXREG(rrw, rrh) ((u64)(rrw) | ((u64)(rrh) << 32))
#define GS_SETREG_BITBLTBUF(sbp, sbw, spsm, dbp, dbw, dpsm) ((u64)(sbp) | ((u64)(sbw) << 16) | ((u64)(spsm) << 24) | ((u64)(dbp) << 32) | ((u64)(dbw) << 48) | ((u64)(dpsm) << 56))
#define GS_SETREG_TEX0(tbp, tbw, psm, tw, th, tcc, tfx, cbp, cpsm, csm, csa, cld) ((u64)(tbp) | ((u64)(tbw) << 14) | ((u64)(psm) << 20) | ((u64)(tw) << 26) | ((u64)(th) << 30) | ((u64)(tcc) << 34) | ((u64)(tfx) << 35) | ((u64)(cbp) << 37) | ((u64)(cpsm) << 51) | ((u64)(csm) << 55) | ((u64)(csa) << 56) | ((u64)(cld) << 61))
#define GS_PSMZ_16 0x02
#define GS_PSMZ_32 0x00
