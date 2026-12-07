#include "weui_gfx_effect_morph.h"
#include "weui_gfx_adapter.h"
#include "weui_gfx_effect_runner.h"
#include "weui_gfx_transform.h"
#include <math.h>

#if WEUI_USE_COMPONENT__MORPH

typedef struct {
	WeUi_Gfx_MorphArea_t Area;
	WeUi_Gfx_MorphPair_t* Pairs;
	u16 Capacity;
	u16 Count;
} MorphRun_t;

static u8 Mix(u8 a, u8 b, float t) {
	return (u8)(a + (b - a) * t + 0.5f);
}

static void Draw(const WeUi_Gfx_MorphPair_t* pcPairs, size_t count, float progress,
				 const WeUi_Gfx_MorphArea_t* pcArea) {
	const s32 side = GET_MAX(pcArea->ParticleSize, 1);
	if (!pcPairs || !(progress >= 0 && progress <= 1))
		return;

	float t = progress * progress * (3 - 2 * progress);
	for (size_t i = 0; i < count; i++) {
		const WeUi_Gfx_ColorPoint_t a = pcPairs[i].From, b = pcPairs[i].To;
		WeUi_Gfx_ColorPoint_t p = a;
		p.Pt.X					= (s16)lroundf(a.Pt.X + (b.Pt.X - a.Pt.X) * t);
		p.Pt.Y					= (s16)lroundf(a.Pt.Y + (b.Pt.Y - a.Pt.Y) * t);
		p.Color.R				= Mix(a.Color.R, b.Color.R, t);
#if defined(WEUI_LIB_COLOR_SCHEME__RGB)
		p.Color.G = Mix(a.Color.G, b.Color.G, t);
		p.Color.B = Mix(a.Color.B, b.Color.B, t);
#endif
#if WEUI_LIB_COLOR_ALPHA_CHANNEL
		p.Color.A = Mix(a.Color.A, b.Color.A, t);
#endif
		const s32 left = p.Pt.X - side / 2, top = p.Pt.Y - side / 2;
		const s32 right	 = GET_MIN(left + side, pcArea->Origin.X + pcArea->Width);
		const s32 bottom = GET_MIN(top + side, pcArea->Origin.Y + pcArea->Height);
		for (s32 y = GET_MAX(top, pcArea->Origin.Y); y < bottom; y++) {
			p.Pt.Y = y;
			for (s32 x = GET_MAX(left, pcArea->Origin.X); x < right; x++) {
				p.Pt.X = x;
				WeUi_Gfx_Adapter_SetPixel(&p);
			}
		}
	}
}

void WeUi_Gfx_Morph_Draw(const WeUi_Gfx_MorphPair_t* pcPairs, size_t count, float progress) {
	const WeUi_Gfx_MorphArea_t area = {
		.Width	= WeUi_Gfx_Adapter_GetWidth(),
		.Height = WeUi_Gfx_Adapter_GetHeight(),
	};
	Draw(pcPairs, count, progress, &area);
}

/* Two scans give evenly spaced ink samples, including repeated points for the smaller shape. */
static u32 Sample(MorphRun_t* pRun, bool old, u32 total) {
	const WeUi_Gfx_MorphArea_t a = pRun->Area;
	u32 ink = 0, index = 0;

	for (s32 y = a.Origin.Y; y < a.Origin.Y + a.Height; y++) {
		for (s32 x = a.Origin.X; x < a.Origin.X + a.Width; x++) {
			WeUi_Gfx_Point_t pt = {
				x,
				y,
			};
			WeUi_Gfx_ColorRaw_t raw =
				old ? WeUi_Gfx_Adapter_GetPixelRaw_Aux(&pt) : WeUi_Gfx_Adapter_GetPixelRaw(&pt);
			if (raw == a.Background)
				continue;

			while (total && index < pRun->Count && (u64)index * total / pRun->Count == ink) {
				WeUi_Gfx_ColorPoint_t sample = {
					pt,
					WeUi_Gfx_Transform_Bytes2Color(raw),
				};
				if (old)
					pRun->Pairs[index].From = sample;
				else
					pRun->Pairs[index].To = sample;
				index++;
			}
			ink++;
		}
	}
	return ink;
}

static void Compose(const WeUi_Gfx_Effect_Ctx_t* pcCtx) {
	MorphRun_t* pRun = (MorphRun_t*)pcCtx->ParamsPtr;
	if (pcCtx->Frame == pcCtx->Frames)
		return;

	if (pcCtx->Frame == 1) {
		u32 from	= Sample(pRun, true, 0);
		u32 to		= Sample(pRun, false, 0);
		pRun->Count = GET_MIN(pRun->Capacity, GET_MAX(from, to));
		if (from)
			Sample(pRun, true, from);
		if (to)
			Sample(pRun, false, to);

		for (u16 i = 0; i < pRun->Count; i++) {
			WeUi_Gfx_MorphPair_t* pair = &pRun->Pairs[i];
			if (!from) {
				pair->From		 = pair->To;
				pair->From.Color = WeUi_Gfx_Transform_Bytes2Color(pRun->Area.Background);
			}
			if (!to) {
				pair->To	   = pair->From;
				pair->To.Color = WeUi_Gfx_Transform_Bytes2Color(pRun->Area.Background);
			}
		}
	}

	const WeUi_Gfx_MorphArea_t a = pRun->Area;
	for (s32 y = a.Origin.Y; y < a.Origin.Y + a.Height; y++)
		for (s32 x = a.Origin.X; x < a.Origin.X + a.Width; x++) {
			WeUi_Gfx_Point_t pt = {
				x,
				y,
			};
			WeUi_Gfx_Adapter_SetPixelRaw(&pt, a.Background);
		}

	Draw(pRun->Pairs, pRun->Count, pcCtx->Progress, &pRun->Area);
}

RET_STATE_t WeUi_Gfx_Effect_Morph(WeUi_Gfx_Effect_RenderCb_t incoming, u16 frames,
								  const WeUi_Gfx_MorphArea_t* pcArea,
								  WeUi_Gfx_MorphPair_t* pScratch, u16 capacity) {
	const u16 w = WeUi_Gfx_Adapter_GetWidth(), h = WeUi_Gfx_Adapter_GetHeight();
	MorphRun_t run = {
		.Area =
			{
				.Width	= w,
				.Height = h,
			},
		.Pairs	  = pScratch,
		.Capacity = capacity,
	};
	if (pcArea)
		run.Area = *pcArea;
	if (!pScratch || !capacity || !run.Area.Width || !run.Area.Height || run.Area.Origin.X < 0 ||
		run.Area.Origin.Y < 0 || run.Area.Origin.X + run.Area.Width > w ||
		run.Area.Origin.Y + run.Area.Height > h)
		return RET_STATE_ERR_PARAM;

	return WeUi_Gfx_Effect_RunTransition(Compose, frames, &run, incoming);
}

#endif /* WEUI_USE_COMPONENT__MORPH */
