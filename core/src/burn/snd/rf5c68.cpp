// Based on MAME sources by Olivier Galibert,Aaron Giles
/*********************************************************/
/*    ricoh RF5C68(or clone) PCM controller              */
/*********************************************************/

#include "burnint.h"
#include "rf5c68.h"

#define NUM_CHANNELS	(8)

static UINT32 nUpdateStep;

struct pcm_channel
{
	UINT8	enable;
	UINT8	env;
	UINT8	pan;
	UINT8	start;
	UINT32	addr;
	UINT16	step;
	UINT16	loopst;
};

struct rf5c68pcm
{
	struct pcm_channel	chan[NUM_CHANNELS];
	UINT8		cbank;
	UINT8		wbank;
	UINT8		enable;
	UINT8		data[0x10000];
	float		volume[2];
	INT32		output_dir[2];
};

static struct rf5c68pcm *chip = NULL;

static INT32 *left = NULL;
static INT32 *right = NULL;

void RF5C68PCMUpdate(INT16* pSoundBuf, INT32 length)
{
#if defined FBA_DEBUG
	if (!DebugSnd_RF5C68Initted) bprintf(PRINT_ERROR, _T("RF5C68PCMUpdate called without init\n"));
#endif

	if (!chip->enable) {
		// PS2: apagado es silencio; sin esto quedaba el sonido anterior y el otro chip sumaba encima
		memset(pSoundBuf, 0, length * 2 * sizeof(INT16));
		return;
	}

	INT32 i, j;

	memset(left, 0, length * sizeof(INT32));
	memset(right, 0, length * sizeof(INT32));

	for (i = 0; i < NUM_CHANNELS; i++) {
		pcm_channel *chan = &chip->chan[i];

		if (chan->enable) {
			const INT32 lv = (chan->pan & 0xf) * chan->env, rv = ((chan->pan >> 4) & 0xf) * chan->env;
			const UINT8 *data = chip->data;
			const UINT32 step = (chan->step * nUpdateStep) >> 15, loop = chan->loopst << 11;
			UINT32 addr = chan->addr;

			for (j = 0; j < length; j++) {
				INT32 sample = data[(addr >> 11) & 0xffff];
				if (sample == 0xff) {
					addr = loop;
					sample = data[(addr >> 11) & 0xffff];
					if (sample == 0xff) break;
				}
				addr += step;

				if (sample & 0x80) {
					sample &= 0x7f;
					left[j] += (sample * lv) >> 5;
					right[j] += (sample * rv) >> 5;
				} else {
					left[j] -= (sample * lv) >> 5;
					right[j] -= (sample * rv) >> 5;
				}
			}
			chan->addr = addr;
		}
	}

	const float v0 = chip->volume[BURN_SND_RF5C68PCM_ROUTE_1], v1 = chip->volume[BURN_SND_RF5C68PCM_ROUTE_2];
	const INT32 d0 = chip->output_dir[BURN_SND_RF5C68PCM_ROUTE_1], d1 = chip->output_dir[BURN_SND_RF5C68PCM_ROUTE_2];
	const INT32 plain = (v0 == 1.0f && v1 == 1.0f && (d0 & BURN_SND_ROUTE_BOTH) == BURN_SND_ROUTE_LEFT && (d1 & BURN_SND_ROUTE_BOTH) == BURN_SND_ROUTE_RIGHT);

	for (i = 0; i < length; i++, pSoundBuf += 2) {
		INT32 l = left[i], r = right[i];
		l = BURN_SND_CLIP(l); l &= ~0x3f;
		r = BURN_SND_CLIP(r); r &= ~0x3f;

		if (!plain) {
			const INT32 a = (INT32)(l * v0), b = (INT32)(r * v1);
			l = ((d0 & BURN_SND_ROUTE_LEFT) ? a : 0) + ((d1 & BURN_SND_ROUTE_LEFT) ? b : 0);
			r = ((d0 & BURN_SND_ROUTE_RIGHT) ? a : 0) + ((d1 & BURN_SND_ROUTE_RIGHT) ? b : 0);
			l = BURN_SND_CLIP(l); r = BURN_SND_CLIP(r);
		}
		pSoundBuf[0] = l;
		pSoundBuf[1] = r;
	}
}

void RF5C68PCMReset()
{
#if defined FBA_DEBUG
	if (!DebugSnd_RF5C68Initted) bprintf(PRINT_ERROR, _T("RF5C68PCMReset called without init\n"));
#endif

	memset(chip->data, 0xff, sizeof(chip->data));
}

void RF5C68PCMInit(INT32 clock)
{
	chip = (struct rf5c68pcm*)BurnMalloc(sizeof(struct rf5c68pcm));
	
	INT32 Rate = clock / 384;
	
	nUpdateStep = (INT32)(((float)Rate / nBurnSoundRate) * 32768);
	
	left = (INT32*)BurnMalloc(nBurnSoundLen * sizeof(INT32));
	right = (INT32*)BurnMalloc(nBurnSoundLen * sizeof(INT32));
	
	chip->volume[BURN_SND_RF5C68PCM_ROUTE_1] = 1.00;
	chip->volume[BURN_SND_RF5C68PCM_ROUTE_2] = 1.00;
	chip->output_dir[BURN_SND_RF5C68PCM_ROUTE_1] = BURN_SND_ROUTE_LEFT;
	chip->output_dir[BURN_SND_RF5C68PCM_ROUTE_2] = BURN_SND_ROUTE_RIGHT;
	
	DebugSnd_RF5C68Initted = 1;
}

void RF5C68PCMSetRoute(INT32 nIndex, double nVolume, INT32 nRouteDir)
{
#if defined FBA_DEBUG
	if (!DebugSnd_RF5C68Initted) bprintf(PRINT_ERROR, _T("RF5C68PCMSetRoute called without init\n"));
	if (nIndex < 0 || nIndex > 1) bprintf(PRINT_ERROR, _T("RF5C68PCMSetRoute called with invalid index %i\n"), nIndex);
#endif

	chip->volume[nIndex] = nVolume;
	chip->output_dir[nIndex] = nRouteDir;
}

void RF5C68PCMExit()
{
#if defined FBA_DEBUG
	if (!DebugSnd_RF5C68Initted) bprintf(PRINT_ERROR, _T("RF5C68PCMExit called without init\n"));
#endif

	BurnFree(left);
	BurnFree(right);
	BurnFree(chip);

	DebugSnd_RF5C68Initted = 0;
}

void RF5C68PCMScan(INT32 nAction, INT32 *)
{
	struct BurnArea ba;
	
	if (nAction & ACB_DRIVER_DATA) {
		memset(&ba, 0, sizeof(ba));
		ba.Data = chip->data;
		ba.nLen = 0x10000;
		ba.szName = "RF5C68PCMData";
		BurnAcb(&ba);

		SCAN_VAR(chip->cbank);
		SCAN_VAR(chip->wbank);
		SCAN_VAR(chip->enable);
		SCAN_VAR(chip->chan);
	}
}

void RF5C68PCMRegWrite(UINT8 offset, UINT8 data)
{
#if defined FBA_DEBUG
	if (!DebugSnd_RF5C68Initted) bprintf(PRINT_ERROR, _T("RF5C68PCMReqWrite called without init\n"));
#endif

	struct pcm_channel *chan = &chip->chan[chip->cbank];
	INT32 i;
	
	/* force the stream to update first */
//	stream_update(chip->stream);

	switch (offset) {
		case 0x00: {
			chan->env = data;
			break;
		}
		
		case 0x01: {
			chan->pan = data;
			break;
		}
		
		case 0x02: {
			chan->step = (chan->step & 0xff00) | (data & 0xff);
			break;
		}
		
		case 0x03: {
			chan->step = (chan->step & 0xff) | ((data << 8) & 0xff00);
			break;
		}
		
		case 0x04: {
			chan->loopst = (chan->loopst & 0xff00) | (data & 0xff);
			break;
		}
		
		case 0x05: {
			chan->loopst = (chan->loopst & 0xff) | ((data << 8) & 0xff00);
			break;
		}
		
		case 0x06: {
			chan->start = data;
			if (!chan->enable) chan->addr = chan->start << (8 + 11);
			break;
		}
		
		case 0x07: {
			chip->enable = (data >> 7) & 1;
			if (data & 0x40) {
				chip->cbank = data & 7;
			} else {
				chip->wbank = data & 15;
			}
			break;
		}
		
		case 0x08: {
			for (i = 0; i < 8; i++) {
				chip->chan[i].enable = (~data >> i) & 1;
				if (!chip->chan[i].enable) chip->chan[i].addr = chip->chan[i].start << (8 + 11);
			}
			break;
		}
	}
}

UINT8 RF5C68PCMRead(UINT16 offset)
{
#if defined FBA_DEBUG
	if (!DebugSnd_RF5C68Initted) bprintf(PRINT_ERROR, _T("RF5C68PCMRead called without init\n"));
#endif

	return chip->data[chip->wbank * 0x1000 + offset];
}

void RF5C68PCMWrite(UINT16 offset, UINT8 data)
{
#if defined FBA_DEBUG
	if (!DebugSnd_RF5C68Initted) bprintf(PRINT_ERROR, _T("RF5C68PCMWrite called without init\n"));
#endif

	chip->data[(chip->wbank * 0x1000) + offset] = data;
}

#undef NUM_CHANNELS
