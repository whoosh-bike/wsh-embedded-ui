#include "weui_gfx_dots.h"
#include "mathlib_common.h"
#include "weui_gfx_adapter.h"
#include "weui_gfx_transform.h"

#if WEUI_USE_COMPONENT__DOTS

#define WEUI_GFX_DOTS_HEAT_MAX	 65535
#define WEUI_GFX_DOTS_HEAT_LEVEL (WEUI_GFX_DOTS_HEAT_MAX / WEUI_GFX_DOTS_LEVEL_MAX)
#define WEUI_GFX_DOTS_EDGE		 0.5f

#define WEUI_GFX_DOTS_DIAMOND_REACH 1.15f

#define WEUI_GFX_DOTS_HEART_LOBE_X	0.42f
#define WEUI_GFX_DOTS_HEART_LOBE_Y	(-0.42f)
#define WEUI_GFX_DOTS_HEART_LOBE_R	0.46f
#define WEUI_GFX_DOTS_HEART_BASE_Y	(-0.42f)
#define WEUI_GFX_DOTS_HEART_BASE_X	0.86f
#define WEUI_GFX_DOTS_HEART_POINT_Y 0.95f

static inline float Clamp01(float v) {
	return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static inline float SmoothStep(float a, float b, float u) {
	const float x = Clamp01((u - a) / (b - a));
	return x * x * (3.0f - 2.0f * x);
}

static inline float DotHash(u32 n) {
	n ^= n >> 16;
	n *= 0x7feb352du;
	n ^= n >> 15;
	n *= 0x846ca68bu;
	n ^= n >> 16;
	return (float)(n >> 8) * (1.0f / 16777216.0f);
}

static inline float WrapAngle(float a) {
	while (a > M_PIf)
		a -= 2.0f * M_PIf;
	while (a < -M_PIf)
		a += 2.0f * M_PIf;
	return a;
}

static void WeUi_Gfx_Dots_Shades(u16* pShades, u16 colour, u8 level, bool be) {
	for (u8 cover = 0; cover <= WEUI_GFX_DOTS_COVER_MAX; cover++) {
		const u32 share = (u32)level * cover;
		const u32 full	= (u32)WEUI_GFX_DOTS_LEVEL_MAX * WEUI_GFX_DOTS_COVER_MAX;
		const u32 red	= (u32)((colour >> 11) & 0x1Fu) * share / full;
		const u32 green = (u32)((colour >> 5) & 0x3Fu) * share / full;
		const u32 blue	= (u32)(colour & 0x1Fu) * share / full;
		const u16 px	= (u16)(red << 11 | green << 5 | blue);
		pShades[cover]	= be ? __builtin_bswap16(px) : px;
	}
}

static void WeUi_Gfx_Dots_Stamp(u8* pcMask, u8 size, const WeUi_Gfx_DotsCfg_t* pcCfg) {
	const float half	 = (float)size * .5f;
	const float radius	 = half * (float)pcCfg->Corner / 255.0f;
	const float straight = half - radius;
	const float centre	 = half - .5f;
	const float reach	 = half * WEUI_GFX_DOTS_DIAMOND_REACH;

	for (u8 y = 0; y < size; y++)
		for (u8 x = 0; x < size; x++) {
			const float dx = (float)x - centre;
			const float dy = (float)y - centre;
			float d;
			switch (pcCfg->Shape) {
				case WEUI_GFX_DOTS_CIRCLE:
					d = sqrtf(dx * dx + dy * dy) - half;
					break;
				case WEUI_GFX_DOTS_DIAMOND:
					d = (fabsf(dx) + fabsf(dy) - reach) * (float)M_SQRT1_2;
					break;
				case WEUI_GFX_DOTS_TRIANGLE: {
					const float u = dx / half, v = dy / half;
					d = fmaxf(fabsf(u) - (v + 1.0f) * .5f, v - 1.0f) * half;
					break;
				}
				case WEUI_GFX_DOTS_HEART: {
					const float u = dx / half, v = dy / half;
					const float lx	  = u + WEUI_GFX_DOTS_HEART_LOBE_X;
					const float rx	  = u - WEUI_GFX_DOTS_HEART_LOBE_X;
					const float ly	  = v - WEUI_GFX_DOTS_HEART_LOBE_Y;
					const float lobes = fminf(sqrtf(lx * lx + ly * ly), sqrtf(rx * rx + ly * ly)) -
										WEUI_GFX_DOTS_HEART_LOBE_R;
					const float rise  = WEUI_GFX_DOTS_HEART_POINT_Y - WEUI_GFX_DOTS_HEART_BASE_Y;
					const float arm	  = sqrtf(
						WEUI_GFX_DOTS_HEART_BASE_X * WEUI_GFX_DOTS_HEART_BASE_X + rise * rise);
					const float base = WEUI_GFX_DOTS_HEART_BASE_Y - v;
					const float left =
						(WEUI_GFX_DOTS_HEART_BASE_X * (v - WEUI_GFX_DOTS_HEART_BASE_Y) -
						 rise * (u + WEUI_GFX_DOTS_HEART_BASE_X)) /
						arm;
					const float right =
						(WEUI_GFX_DOTS_HEART_BASE_X * (v - WEUI_GFX_DOTS_HEART_BASE_Y) +
						 rise * (u - WEUI_GFX_DOTS_HEART_BASE_X)) /
						arm;
					d = fminf(lobes, fmaxf(base, fmaxf(left, right))) * half;
					break;
				}
				default: {
					const float qx	 = fabsf(dx) - straight;
					const float qy	 = fabsf(dy) - straight;
					const float outX = fmaxf(qx, 0.0f);
					const float outY = fmaxf(qy, 0.0f);
					d = sqrtf(outX * outX + outY * outY) + fminf(fmaxf(qx, qy), 0.0f) - radius;
					break;
				}
			}

			float cover				  = WEUI_GFX_DOTS_EDGE - d;
			cover					  = fminf(fmaxf(cover, 0.0f), 1.0f);
			pcMask[(u32)y * size + x] = (u8)(cover * (float)WEUI_GFX_DOTS_COVER_MAX + .5f);
		}
}

static u8 WeUi_Gfx_Dots_Luma(u16 colour) {
	const u32 red	= (u32)((colour >> 11) & 0x1Fu) * 255u / 31u;
	const u32 green = (u32)((colour >> 5) & 0x3Fu) * 255u / 63u;
	const u32 blue	= (u32)(colour & 0x1Fu) * 255u / 31u;

	return (u8)((red * 77u + green * 150u + blue * 29u) >> 8);
}

static void WeUi_Gfx_Dots_Curve(WeUi_Gfx_Dots_t* pDots, float gamma) {
	for (u32 luma = 0; luma < NUM_ELEMENTS(pDots->Level); luma++) {
		const float share  = powf((float)luma / 255.0f, gamma);
		pDots->Level[luma] = (u8)(share * (float)WEUI_GFX_DOTS_LEVEL_MAX + .5f);
	}
}

static u16 WeUi_Gfx_Dots_Mix(u16 colour, u16 mono, u8 share) {
	if (share == 0)
		return colour;

	const u32 rest = 255u - share;
	const u32 red =
		((u32)((colour >> 11) & 0x1Fu) * rest + (u32)((mono >> 11) & 0x1Fu) * share) / 255u;
	const u32 green =
		((u32)((colour >> 5) & 0x3Fu) * rest + (u32)((mono >> 5) & 0x3Fu) * share) / 255u;
	const u32 blue = ((u32)(colour & 0x1Fu) * rest + (u32)(mono & 0x1Fu) * share) / 255u;

	return (u16)(red << 11 | green << 5 | blue);
}

static u16 WeUi_Gfx_Dots_Mono565(const WeUi_Gfx_DotsCfg_t* pcCfg) {
	return WeUi_Gfx_Adapter_RawTo565(WeUi_Gfx_Transform_Color2Bytes(pcCfg->Mono));
}

static void WeUi_Gfx_Dots_Box(const WeUi_Gfx_Target_t* pcTarget, s16 x0, s16 y0, u8 size,
							  const u16* pcShades, const u8* pcMask) {
	const WeUi_Gfx_ClipRect_t* pcRect = &pcTarget->Rect;
	const s16 x1					  = (s16)(x0 + size);
	const s16 y1					  = (s16)(y0 + size);
	const s16 left					  = GET_MAX(x0, pcRect->X0);
	const s16 right					  = GET_MIN(x1, pcRect->X1);

	if (left >= right)
		return;
	for (s16 y = GET_MAX(y0, pcRect->Y0); y < GET_MIN(y1, pcRect->Y1); y++) {
		u16* pRow =
			pcTarget->pBuf + (u32)(y - pcRect->Y0) * pcTarget->Stride + (u32)(left - pcRect->X0);
		if (pcShades == NULL) {
			memset(pRow, 0, (size_t)(right - left) * sizeof(u16));
			continue;
		}

		const u8* pcCover = &pcMask[(u32)(y - y0) * size];
		for (s16 x = left; x < right; x++)
			if (pcCover[x - x0])
				pRow[x - left] = pcShades[pcCover[x - x0]];
	}
}

static void WeUi_Gfx_Dots_Add(WeUi_Gfx_ClipRect_t* pRects, u8* pNum, u8 max,
							  WeUi_Gfx_ClipRect_t box, s32 gap) {
	if (box.X0 >= box.X1 || box.Y0 >= box.Y1)
		return;

	for (u8 i = 0; i < *pNum;) {
		const WeUi_Gfx_ClipRect_t* pc = &pRects[i];
		if (pc->X0 > box.X1 + gap || box.X0 > pc->X1 + gap || pc->Y0 > box.Y1 + gap ||
			box.Y0 > pc->Y1 + gap) {
			i++;
			continue;
		}

		box.X0	  = GET_MIN(box.X0, pc->X0);
		box.Y0	  = GET_MIN(box.Y0, pc->Y0);
		box.X1	  = GET_MAX(box.X1, pc->X1);
		box.Y1	  = GET_MAX(box.Y1, pc->Y1);
		pRects[i] = pRects[--*pNum];
		i		  = 0;
	}

	if (*pNum == max) {
		box.X0	  = GET_MIN(box.X0, pRects[0].X0);
		box.Y0	  = GET_MIN(box.Y0, pRects[0].Y0);
		box.X1	  = GET_MAX(box.X1, pRects[0].X1);
		box.Y1	  = GET_MAX(box.Y1, pRects[0].Y1);
		pRects[0] = pRects[--*pNum];
	}

	pRects[(*pNum)++] = box;
}

static WeUi_Gfx_ClipRect_t WeUi_Gfx_Dots_BoxOf(const WeUi_Gfx_Target_t* pcTarget, s16 cx, s16 cy,
											   u8 size) {
	const s16 x0 = (s16)(cx - size / 2);
	const s16 y0 = (s16)(cy - size / 2);

	return (WeUi_Gfx_ClipRect_t){
		.X0 = (WeUi_Gfx_PtPos_t)GET_MAX(x0, pcTarget->Rect.X0),
		.Y0 = (WeUi_Gfx_PtPos_t)GET_MAX(y0, pcTarget->Rect.Y0),
		.X1 = (WeUi_Gfx_PtPos_t)GET_MIN((s16)(x0 + size), pcTarget->Rect.X1),
		.Y1 = (WeUi_Gfx_PtPos_t)GET_MIN((s16)(y0 + size), pcTarget->Rect.Y1),
	};
}

RET_STATE_t WeUi_Gfx_Dots_Init(WeUi_Gfx_Dots_t* pDots, const WeUi_Gfx_DotsCfg_t* pcCfg) {
	if (pDots == NULL || pcCfg == NULL || pcCfg->Columns == 0 || pcCfg->Rows == 0)
		return RET_STATE_ERR_PARAM;
	if (pcCfg->Columns > WEUI_GFX_DOTS_CELLS_MAX || pcCfg->Rows > WEUI_GFX_DOTS_CELLS_MAX)
		return RET_STATE_ERR_PARAM;
	if (pcCfg->Dot < 2 || pcCfg->Dot > pcCfg->Pitch || pcCfg->DotBright < pcCfg->Dot ||
		pcCfg->DotBright > pcCfg->Pitch || pcCfg->DotBright > WEUI_GFX_DOTS_DOT_MAX)
		return RET_STATE_ERR_PARAM;
	if (pcCfg->BrightAt > WEUI_GFX_DOTS_LEVEL_MAX || pcCfg->Decay < 0.0f || pcCfg->Gamma <= 0.0f ||
		pcCfg->Shape >= WEUI_GFX_DOTS_SHAPES)
		return RET_STATE_ERR_PARAM;

	memset(pDots, 0, sizeof(*pDots));
	pDots->Cfg		= *pcCfg;
	pDots->CellsNum = (u16)pcCfg->Columns * pcCfg->Rows;

	WeUi_Gfx_Dots_Curve(pDots, pcCfg->Gamma);

	WeUi_Gfx_Dots_Stamp(pDots->Mask[0], pcCfg->Dot, pcCfg);
	if (pcCfg->DotBright == pcCfg->Dot)
		memcpy(pDots->Mask[1], pDots->Mask[0], sizeof(pDots->Mask[0]));
	else
		WeUi_Gfx_Dots_Stamp(pDots->Mask[1], pcCfg->DotBright, pcCfg);

	WeUi_Gfx_Dots_Reset(pDots);
	return RET_STATE_SUCCESS;
}

void WeUi_Gfx_Dots_Reset(WeUi_Gfx_Dots_t* pDots) {
	memset(pDots->Heat, 0, sizeof(pDots->Heat));
	memset(pDots->Colour, 0, sizeof(pDots->Colour));
	memset(pDots->Drawn, 0xFF, sizeof(pDots->Drawn));
}

float WeUi_Gfx_Dots_TrailDecay(float seconds) {
	/* A cell's level rounds to zero at a thirtieth of its heat, so the whole fall is ln(30) */
	return seconds > 0.0f ? logf(30.0f) / seconds : 1000.0f;
}

static u8 AdvanceLight(const WeUi_Gfx_Dots_t* dots, u16 colour, u16 mono, float fall, u16* heat,
					   u16* shade) {
	const u8 source = dots->Level[WeUi_Gfx_Dots_Luma(colour)];
	if (source)
		*shade = WeUi_Gfx_Dots_Mix(colour, mono, dots->Cfg.MonoShare);
	const u16 cooled = fall < 1.0f ? (u16)(*heat * fall) : *heat;
	*heat			 = GET_MAX(cooled, (u16)(source * WEUI_GFX_DOTS_HEAT_LEVEL));
	return (u8)(((u32)*heat * WEUI_GFX_DOTS_LEVEL_MAX + WEUI_GFX_DOTS_HEAT_MAX / 2) /
				WEUI_GFX_DOTS_HEAT_MAX);
}

RET_STATE_t WeUi_Gfx_Dots_Frame(WeUi_Gfx_Dots_t* pDots, const u16* pcGrid, u32 gridStride, float dt,
								const WeUi_Gfx_Target_t* pcTarget, WeUi_Gfx_ClipRect_t* pRects,
								u8 max, u8* pNum) {
	if (pDots == NULL || pcGrid == NULL || pcTarget == NULL || pRects == NULL || pNum == NULL ||
		max == 0)
		return RET_STATE_ERR_PARAM;
	if (pcTarget->Format != WEUI_GFX_TARGET_RGB565 && pcTarget->Format != WEUI_GFX_TARGET_RGB565_BE)
		return RET_STATE_ERR_PARAM;

	const WeUi_Gfx_DotsCfg_t* pcCfg = &pDots->Cfg;
	const bool be					= pcTarget->Format == WEUI_GFX_TARGET_RGB565_BE;
	const u16 mono					= WeUi_Gfx_Dots_Mono565(pcCfg);
	const s16 wide					= (s16)(pcCfg->Columns * pcCfg->Pitch);
	const s16 high					= (s16)(pcCfg->Rows * pcCfg->Pitch);
	pDots->OriginX =
		(s16)(pcTarget->Rect.X0 + ((pcTarget->Rect.X1 - pcTarget->Rect.X0) - wide) / 2);
	pDots->OriginY =
		(s16)(pcTarget->Rect.Y0 + ((pcTarget->Rect.Y1 - pcTarget->Rect.Y0) - high) / 2);

	const float fall = dt > 0.0f ? expf(-dt * pcCfg->Decay) : 1.0f;
	u16 shades[WEUI_GFX_DOTS_COVER_MAX + 1];
	*pNum = 0;

	for (u8 row = 0; row < pcCfg->Rows; row++)
		for (u8 column = 0; column < pcCfg->Columns; column++) {
			const u32 cell	 = (u32)row * pcCfg->Columns + column;
			const u16 colour = pcGrid[(u32)row * gridStride + column];
			u16 shade		 = pDots->Colour[cell];
			const u8 level	 = AdvanceLight(pDots, colour, mono, fall, &pDots->Heat[cell], &shade);
			if (level == pDots->Drawn[cell] && shade == pDots->Colour[cell])
				continue;

			pDots->Drawn[cell]	= level;
			pDots->Colour[cell] = shade;

			const u8 size = level >= pcCfg->BrightAt ? pcCfg->DotBright : pcCfg->Dot;
			const s16 cx  = (s16)(pDots->OriginX + (s16)column * pcCfg->Pitch + pcCfg->Pitch / 2);
			const s16 cy  = (s16)(pDots->OriginY + (s16)row * pcCfg->Pitch + pcCfg->Pitch / 2);
			const s16 x0  = (s16)(cx - size / 2);
			const s16 y0  = (s16)(cy - size / 2);

			const u8 biggest = pcCfg->DotBright;
			WeUi_Gfx_Dots_Box(pcTarget, (s16)(cx - biggest / 2), (s16)(cy - biggest / 2), biggest,
							  NULL, NULL);
			if (level > 0) {
				WeUi_Gfx_Dots_Shades(shades, pDots->Colour[cell], level, be);
				WeUi_Gfx_Dots_Box(pcTarget, x0, y0, size, shades,
								  pDots->Mask[size == pcCfg->DotBright ? 1 : 0]);
			}

			WeUi_Gfx_Dots_Add(pRects, pNum, max, WeUi_Gfx_Dots_BoxOf(pcTarget, cx, cy, biggest),
							  pcCfg->Pitch);
		}

	return RET_STATE_SUCCESS;
}

#if WEUI_USE_COMPONENT__MORPH

static u8 TrailLevel(const WeUi_Gfx_DotsTrail_t* pcTrail, u16 cell) {
	return (u8)(((u32)pcTrail->Heat[cell] * WEUI_GFX_DOTS_LEVEL_MAX + WEUI_GFX_DOTS_HEAT_MAX / 2) /
				WEUI_GFX_DOTS_HEAT_MAX);
}

static void AdvanceTrail(const WeUi_Gfx_Dots_t* pcDots, const u16* pcGrid,
						 WeUi_Gfx_DotsTrail_t* pTrail, float fall) {
	const u16 mono = WeUi_Gfx_Dots_Mono565(&pcDots->Cfg);
	for (u16 cell = 0; cell < pcDots->CellsNum; cell++)
		AdvanceLight(pcDots, pcGrid[cell], mono, fall, &pTrail->Heat[cell], &pTrail->Colour[cell]);
}

static WeUi_Gfx_Point_t CellCentre(const WeUi_Gfx_Dots_t* pcDots, u16 cell) {
	const s16 pitch = pcDots->Cfg.Pitch;
	return (WeUi_Gfx_Point_t){
		pcDots->OriginX + (cell % pcDots->Cfg.Columns) * pitch + pitch / 2,
		pcDots->OriginY + (cell / pcDots->Cfg.Columns) * pitch + pitch / 2,
	};
}

static void OrderCellsByAxis(WeUi_Gfx_DotsMorph_t* pMorph, const WeUi_Gfx_Dots_t* pcDots,
							 const u16* pcCells, u16 count, float dirX, float dirY, u16* pOrdered) {
	if (count == 0)
		return;
	if (count == 1) {
		pOrdered[0] = pcCells[0];
		return;
	}

	u16 bins[257];
	memset(bins, 0, sizeof(bins));

	const float cols = (float)pcDots->Cfg.Columns;
	const float rows = (float)pcDots->Cfg.Rows;
	float* keys		 = pMorph->Keys;
	float lo = 1e9f, hi = -1e9f;

	for (u16 i = 0; i < count; i++) {
		const u16 c		   = pcCells[i];
		const float x	   = (float)(c % pcDots->Cfg.Columns) / cols - 0.5f;
		const float y	   = (float)(c / pcDots->Cfg.Columns) / rows - 0.5f;
		const float along  = x * dirX + y * dirY;
		const float across = -x * dirY + y * dirX;
		const float k	   = along + 0.35f * across;
		keys[i]			   = k;
		if (k < lo)
			lo = k;
		if (k > hi)
			hi = k;
	}

	const float scale = hi > lo ? 255.0f / (hi - lo) : 0.0f;
	for (u16 i = 0; i < count; i++) {
		const u16 b = (u16)((keys[i] - lo) * scale);
		bins[b + 1]++;
	}
	for (u16 b = 1; b <= 256; b++)
		bins[b] += bins[b - 1];
	for (u16 i = 0; i < count; i++) {
		const u16 b			= (u16)((keys[i] - lo) * scale);
		pOrdered[bins[b]++] = pcCells[i];
	}
}

static WeUi_Gfx_PointF_t CollectLitCells(const WeUi_Gfx_Dots_t* pcDots,
										 const WeUi_Gfx_DotsTrail_t* pcTrail, u16* pOutCells,
										 u16* pOutCount, u8* pOutLeft, u8* pOutRight) {
	u16 n	 = 0;
	u8 left	 = pcDots->Cfg.Columns;
	u8 right = 0;
	float sx = 0.0f;
	float sy = 0.0f;

	for (u16 cell = 0; cell < pcDots->CellsNum; cell++) {
		if (!TrailLevel(pcTrail, cell))
			continue;
		pOutCells[n++]	= cell;
		const u8 column = (u8)(cell % pcDots->Cfg.Columns);
		const u8 row	= (u8)(cell / pcDots->Cfg.Columns);
		left			= GET_MIN(left, column);
		right			= GET_MAX(right, column);
		sx += (float)column;
		sy += (float)row;
	}

	*pOutCount = n;
	if (pOutLeft)
		*pOutLeft = left;
	if (pOutRight)
		*pOutRight = right;

	if (n == 0)
		return (WeUi_Gfx_PointF_t){(float)pcDots->Cfg.Columns * 0.5f,
								   (float)pcDots->Cfg.Rows * 0.5f};

	return (WeUi_Gfx_PointF_t){sx / (float)n, sy / (float)n};
}

static void MakePairSignature(WeUi_Gfx_DotsPair_t* pPair, const WeUi_Gfx_Dots_t* pcDots,
							  const WeUi_Gfx_DotsMorph_t* pcMorph, u16 index, u16 totalRanks) {
	const u16 refCell = pPair->From != WEUI_GFX_DOTS_CELL_NONE ? pPair->From : pPair->To;
	const float nx =
		((float)(refCell % pcDots->Cfg.Columns) + 0.5f) / (float)pcDots->Cfg.Columns - 0.5f;
	const float ny =
		((float)(refCell / pcDots->Cfg.Columns) + 0.5f) / (float)pcDots->Cfg.Rows - 0.5f;

	const u32 h		   = (u32)index * 7919u + pcMorph->Nonce * 104729u + (u32)refCell * 31u;
	const float jitter = DotHash(h) - 0.5f;

	const float flockSign = (pcMorph->Nonce & 1u) ? 1.0f : -1.0f;
	const float smoothCurl =
		flockSign * (0.65f + 0.35f * sinf(nx * 3.5f + ny * 2.5f)) + 0.14f * jitter;
	const float clampedCurl = GET_MAX(-1.0f, GET_MIN(1.0f, smoothCurl));
	pPair->Curl				= (s8)(clampedCurl * 127.0f);

	const float smoothBulge = Clamp01(0.5f + 0.38f * cosf(ny * 3.2f - nx * 2.0f) + 0.12f * jitter);
	pPair->Bulge			= (u8)(smoothBulge * 255.0f + 0.5f);

	const float rankShare = totalRanks > 1 ? (float)index / (float)(totalRanks - 1) : 0.5f;
	const float delay	  = Clamp01(0.90f * rankShare + 0.10f * (jitter + 0.5f));
	pPair->Delay		  = (u8)(delay * 255.0f + 0.5f);
}

static void MatchClouds(WeUi_Gfx_DotsMorph_t* pMorph, const WeUi_Gfx_Dots_t* pcDots) {
	const float baseAngle = (float)(pMorph->Nonce & 7u) * (M_PIf * 0.25f);
	const float srcDirX	  = cosf(baseAngle);
	const float srcDirY	  = sinf(baseAngle);
	const float dstAngle  = baseAngle + 2.3561945f;
	const float dstDirX	  = cosf(dstAngle);
	const float dstDirY	  = sinf(dstAngle);

	OrderCellsByAxis(pMorph, pcDots, pMorph->Sources, pMorph->SourceCount, srcDirX, srcDirY,
					 pMorph->Order);
	memcpy(pMorph->Sources, pMorph->Order, pMorph->SourceCount * sizeof(u16));
	OrderCellsByAxis(pMorph, pcDots, pMorph->Targets, pMorph->TargetCount, dstDirX, dstDirY,
					 pMorph->Order);
	memcpy(pMorph->Targets, pMorph->Order, pMorph->TargetCount * sizeof(u16));

	const u16 srcN = pMorph->SourceCount;
	const u16 dstN = pMorph->TargetCount;
	pMorph->Count  = 0;

	if (srcN == 0 && dstN == 0)
		return;

	if (srcN == 0) {
		const u16 centerCell =
			(u16)((pcDots->Cfg.Rows / 2) * pcDots->Cfg.Columns + (pcDots->Cfg.Columns / 2));
		for (u16 i = 0; i < dstN; i++) {
			WeUi_Gfx_DotsPair_t pair = {
				.From  = centerCell,
				.To	   = pMorph->Targets[i],
				.Flags = WEUI_GFX_DOTS_PAIR_SPLIT,
			};
			MakePairSignature(&pair, pcDots, pMorph, i, dstN);
			pMorph->Pairs[pMorph->Count++] = pair;
		}
		return;
	}

	if (dstN == 0) {
		const u16 centerCell = pMorph->Sources[srcN / 2];
		for (u16 j = 0; j < srcN; j++) {
			WeUi_Gfx_DotsPair_t pair = {
				.From  = pMorph->Sources[j],
				.To	   = centerCell,
				.Flags = WEUI_GFX_DOTS_PAIR_MERGE,
			};
			MakePairSignature(&pair, pcDots, pMorph, j, srcN);
			pMorph->Pairs[pMorph->Count++] = pair;
		}
		return;
	}

	if (srcN >= dstN) {
		u8* used = pMorph->Used;
		memset(used, 0, srcN);

		for (u16 i = 0; i < dstN; i++) {
			const u16 j				 = (u16)(((u32)i * 2u + 1u) * srcN / (2u * dstN));
			used[j]					 = 1;
			WeUi_Gfx_DotsPair_t pair = {
				.From  = pMorph->Sources[j],
				.To	   = pMorph->Targets[i],
				.Flags = 0,
			};
			MakePairSignature(&pair, pcDots, pMorph, i, dstN);
			pMorph->Pairs[pMorph->Count++] = pair;
		}

		for (u16 j = 0; j < srcN; j++) {
			if (used[j])
				continue;
			u16 i = (u16)((u32)j * dstN / srcN);
			if (i >= dstN)
				i = dstN - 1;
			WeUi_Gfx_DotsPair_t pair = {
				.From  = pMorph->Sources[j],
				.To	   = pMorph->Targets[i],
				.Flags = WEUI_GFX_DOTS_PAIR_MERGE,
			};
			MakePairSignature(&pair, pcDots, pMorph, i, dstN);
			pMorph->Pairs[pMorph->Count++] = pair;
		}
		return;
	}

	u8* used = pMorph->Used;
	memset(used, 0, dstN);

	for (u16 j = 0; j < srcN; j++) {
		const u16 i				 = (u16)(((u32)j * 2u + 1u) * dstN / (2u * srcN));
		used[i]					 = 1;
		WeUi_Gfx_DotsPair_t pair = {
			.From  = pMorph->Sources[j],
			.To	   = pMorph->Targets[i],
			.Flags = 0,
		};
		MakePairSignature(&pair, pcDots, pMorph, i, dstN);
		pMorph->Pairs[pMorph->Count++] = pair;
	}

	for (u16 i = 0; i < dstN; i++) {
		if (used[i])
			continue;
		u16 j = (u16)((u32)i * srcN / dstN);
		if (j >= srcN)
			j = srcN - 1;
		WeUi_Gfx_DotsPair_t pair = {
			.From  = pMorph->Sources[j],
			.To	   = pMorph->Targets[i],
			.Flags = WEUI_GFX_DOTS_PAIR_SPLIT,
		};
		MakePairSignature(&pair, pcDots, pMorph, i, dstN);
		pMorph->Pairs[pMorph->Count++] = pair;
	}
}

void WeUi_Gfx_Dots_MorphStart(WeUi_Gfx_DotsMorph_t* pMorph, const WeUi_Gfx_Dots_t* pcDots,
							  const u16* pcGrid) {
	const size_t bytes	   = pcDots->CellsNum * sizeof(pcDots->Colour[0]);
	const size_t heatBytes = pcDots->CellsNum * sizeof(pcDots->Heat[0]);
	memcpy(pMorph->SourceTrail.Heat, pcDots->Heat, heatBytes);
	memcpy(pMorph->SourceTrail.Colour, pcDots->Colour, bytes);
	if (pcGrid) {
		memset(pMorph->TargetTrail.Heat, 0, heatBytes);
		memset(pMorph->TargetTrail.Colour, 0, bytes);
		AdvanceTrail(pcDots, pcGrid, &pMorph->TargetTrail, 1.0f);
	} else {
		memcpy(pMorph->TargetTrail.Heat, pcDots->Heat, heatBytes);
		memcpy(pMorph->TargetTrail.Colour, pcDots->Colour, bytes);
	}

	pMorph->Nonce = pMorph->Nonce * 1664525u + 1013904223u;
	memset(pMorph->ToSeen, 0, sizeof(pMorph->ToSeen));

	pMorph->SourceCentre = CollectLitCells(pcDots, &pMorph->SourceTrail, pMorph->Sources,
										   &pMorph->SourceCount, NULL, NULL);
	pMorph->TargetCentre = CollectLitCells(pcDots, &pMorph->TargetTrail, pMorph->Targets,
										   &pMorph->TargetCount, &pMorph->Left, &pMorph->Right);

	for (u16 i = 0; i < pMorph->TargetCount; i++) {
		const u16 c = pMorph->Targets[i];
		pMorph->ToSeen[c >> 3] |= (u8)(1u << (c & 7u));
	}

	if (pcGrid == NULL) {
		/* Field-only mode (touch swipe or shake on the same character): bind each lit cell to
		 * itself so no cross-side colour or symmetric ghost dot can ever appear */
		pMorph->Count = 0;
		for (u16 i = 0; i < pMorph->TargetCount; i++) {
			const u16 c					   = pMorph->Targets[i];
			pMorph->Pairs[pMorph->Count++] = (WeUi_Gfx_DotsPair_t){
				.From  = c,
				.To	   = c,
				.Flags = 0,
			};
		}
	} else {
		MatchClouds(pMorph, pcDots);
	}

	pMorph->Started	   = false;
	pMorph->LiveSource = false;
	pMorph->Previous   = (WeUi_Gfx_ClipRect_t){0};
}

void WeUi_Gfx_Dots_MorphUpdate(WeUi_Gfx_DotsMorph_t* pMorph, const WeUi_Gfx_Dots_t* pcDots,
							   const u16* pcFromGrid, const u16* pcToGrid, float dt) {
	const float fall = dt > 0.0f ? expf(-dt * pcDots->Cfg.Decay) : 1.0f;
	if (pcFromGrid) {
		AdvanceTrail(pcDots, pcFromGrid, &pMorph->SourceTrail, fall);
		pMorph->LiveSource = true;
	}

	if (pcToGrid == NULL)
		return;

	AdvanceTrail(pcDots, pcToGrid, &pMorph->TargetTrail, fall);

	for (u16 cell = 0; cell < pcDots->CellsNum; cell++) {
		if ((pMorph->ToSeen[cell >> 3] & (1u << (cell & 7u))) ||
			!TrailLevel(&pMorph->TargetTrail, cell))
			continue;

		pMorph->ToSeen[cell >> 3] |= (u8)(1u << (cell & 7u));
		if (pMorph->Count < WEUI_GFX_DOTS_PAIRS) {
			if (!pMorph->LiveSource) {
				pMorph->Pairs[pMorph->Count++] = (WeUi_Gfx_DotsPair_t){
					.From  = cell,
					.To	   = cell,
					.Flags = 0,
				};
			} else if (pMorph->SourceCount > 0) {
				const u16 srcIdx = (u16)((u32)cell * pMorph->SourceCount / pcDots->CellsNum);
				WeUi_Gfx_DotsPair_t pair = {
					.From = pMorph->Sources[srcIdx < pMorph->SourceCount ? srcIdx
																		 : pMorph->SourceCount - 1],
					.To	  = cell,
					.Flags = WEUI_GFX_DOTS_PAIR_SPLIT,
				};
				MakePairSignature(&pair, pcDots, pMorph, pMorph->Count,
								  GET_MAX(1u, pMorph->TargetCount));
				pMorph->Pairs[pMorph->Count++] = pair;
			}
		}
	}
}

static void MorphInclude(WeUi_Gfx_ClipRect_t* pBounds, WeUi_Gfx_ClipRect_t box) {
	if (box.X0 >= box.X1 || box.Y0 >= box.Y1)
		return;
	if (pBounds->X0 == pBounds->X1) {
		*pBounds = box;
		return;
	}
	pBounds->X0 = GET_MIN(pBounds->X0, box.X0);
	pBounds->Y0 = GET_MIN(pBounds->Y0, box.Y0);
	pBounds->X1 = GET_MAX(pBounds->X1, box.X1);
	pBounds->Y1 = GET_MAX(pBounds->Y1, box.Y1);
}

/* 1. Direct (Elastic Slingshot): particles pull back slightly at launch, shoot straight across,
 * and overshoot their target before snapping back like a plucked string */
WeUi_Gfx_PointF_t WeUi_Gfx_Dots_PathDirect(const WeUi_Gfx_DotsFlight_t* pcFlight,
										   const void* pcContext) {
	(void)pcContext;
	const float u	   = pcFlight->LocalTime;
	const float dx	   = (float)(pcFlight->To.X - pcFlight->From.X);
	const float dy	   = (float)(pcFlight->To.Y - pcFlight->From.Y);
	const float spring = -0.38f * pcFlight->Spread * sinf(2.0f * M_PIf * u) * expf(-2.2f * u);
	return (WeUi_Gfx_PointF_t){
		dx * spring,
		dy * spring,
	};
}

/* 0. Arc (Coherent Flock Swoop): the entire cloud lifts off as a sweeping bird flock along a
 * wide parabolic arc around the screen before diving into the new figure */
WeUi_Gfx_PointF_t WeUi_Gfx_Dots_PathArc(const WeUi_Gfx_DotsFlight_t* pcFlight,
										const void* pcContext) {
	(void)pcContext;
	const float pitch = (float)pcFlight->Config->Pitch;
	const float dx	  = (float)(pcFlight->To.X - pcFlight->From.X);
	const float dy	  = (float)(pcFlight->To.Y - pcFlight->From.Y);
	const float d	  = sqrtf(dx * dx + dy * dy);

	const float minSweep = 5.5f * pitch;
	const float sweep =
		pcFlight->Spread * fmaxf(minSweep, fminf(12.0f * pitch, d * 0.95f + minSweep));
	float nx = -dy;
	float ny = dx;
	if (d > 1.0f) {
		nx /= d;
		ny /= d;
	} else {
		nx = 0.707f;
		ny = -0.707f;
	}

	const float arc	 = pcFlight->Curl * sweep * pcFlight->Pulse;
	const float lift = pcFlight->Spread * (2.6f * pitch * pcFlight->Bulge) * pcFlight->Pulse;
	return (WeUi_Gfx_PointF_t){
		nx * arc,
		ny * arc - lift,
	};
}

/* 2. Wave (Figure-8 / Double Sine Ribbon): particles weave in a wide vertical + horizontal
 * figure-8 wave across the screen */
WeUi_Gfx_PointF_t WeUi_Gfx_Dots_PathWave(const WeUi_Gfx_DotsFlight_t* pcFlight,
										 const void* pcContext) {
	(void)pcContext;
	const float pitch = (float)pcFlight->Config->Pitch;
	const float u	  = pcFlight->LocalTime;
	const float phase = (2.0f * M_PIf) * (1.5f * u + 0.75f * pcFlight->RowShare);
	const float waveY =
		pcFlight->Spread * (7.5f * pitch * pcFlight->Bulge) * sinf(phase) * pcFlight->Pulse;
	const float waveX =
		pcFlight->Spread * (5.0f * pitch * pcFlight->Curl) * sinf(2.0f * phase) * pcFlight->Pulse;
	return (WeUi_Gfx_PointF_t){
		waveX,
		waveY,
	};
}

/* 3. Orbit (Galaxy Vortex): particles spin around the centre of mass by a full 2*pi revolution
 * plus a pulse-modulated swirl so that at e = 1.0 every dot lands on its exact target angle a1
 * and radius r1 without any jump or pop-in under the cloud */
WeUi_Gfx_PointF_t WeUi_Gfx_Dots_PathOrbit(const WeUi_Gfx_DotsFlight_t* pcFlight,
										  const void* pcContext) {
	(void)pcContext;
	const float pitch = (float)pcFlight->Config->Pitch;
	const float e	  = pcFlight->Phase;
	const float s	  = pcFlight->Pulse;

	const float fcx = pcFlight->FromCentre.X;
	const float fcy = pcFlight->FromCentre.Y;
	const float tcx = pcFlight->ToCentre.X;
	const float tcy = pcFlight->ToCentre.Y;

	const float fx0 = (float)pcFlight->From.X - fcx;
	const float fy0 = (float)pcFlight->From.Y - fcy;
	const float tx1 = (float)pcFlight->To.X - tcx;
	const float ty1 = (float)pcFlight->To.Y - tcy;

	const float a0 = atan2f(fy0, fx0);
	const float r0 = sqrtf(fx0 * fx0 + fy0 * fy0);
	const float a1 = atan2f(ty1, tx1);
	const float r1 = sqrtf(tx1 * tx1 + ty1 * ty1);

	const float cx		 = fcx + (tcx - fcx) * e;
	const float cy		 = fcy + (tcy - fcy) * e;
	const float sign	 = pcFlight->Curl >= 0.0f ? 1.0f : -1.0f;
	/* Exact 2*pi full turn lands at a1 when e=1; extra spread twist uses s = sin(pi*e) which is 0 at both ends */
	const float fullTurn = sign * (2.0f * M_PIf);
	const float da		 = WrapAngle(a1 - a0) + fullTurn;
	const float ang		 = a0 + da * e + sign * (0.95f * pcFlight->Spread) * s;
	const float rad = r0 + (r1 - r0) * e + pcFlight->Spread * pcFlight->Bulge * (5.2f * pitch) * s;

	const float x	 = cx + cosf(ang) * rad;
	const float y	 = cy + sinf(ang) * rad;
	const float linX = (float)pcFlight->From.X + (float)(pcFlight->To.X - pcFlight->From.X) * e;
	const float linY = (float)pcFlight->From.Y + (float)(pcFlight->To.Y - pcFlight->From.Y) * e;

	return (WeUi_Gfx_PointF_t){
		x - linX,
		y - linY,
	};
}

/* Where a ray from the cell along IMU gravity reaches the panel edge (the earth), with a
 * natural multi-layered heap depth and lateral scatter so fallen dots pile up like sand */
static WeUi_Gfx_PointF_t RebirthGround(const WeUi_Gfx_DotsFlight_t* pcFlight) {
	const float columns = (float)pcFlight->Config->Columns;
	const float rows	= (float)pcFlight->Config->Rows;
	const float pitch	= (float)pcFlight->Config->Pitch;
	float gx			= pcFlight->GravityX;
	float gy			= pcFlight->GravityY;
	const float gLen	= sqrtf(gx * gx + gy * gy);
	if (gLen > 1e-3f) {
		gx /= gLen;
		gy /= gLen;
	} else {
		gx = 0.0f;
		gy = 1.0f;
	}

	const float tangentX = -gy;
	const float tangentY = gx;

	const float sx = pcFlight->SourceColumnShare;
	const float sy = pcFlight->SourceRowShare;
	/* The display is a circle: the earth is where the gravity ray leaves it, not the square grid */
	const float centreX = (float)pcFlight->From.X + (0.5f - sx) * columns * pitch;
	const float centreY = (float)pcFlight->From.Y + (0.5f - sy) * rows * pitch;
	const float radius	= 0.5f * fminf(columns, rows) * pitch;
	const float px		= (float)pcFlight->From.X - centreX;
	const float py		= (float)pcFlight->From.Y - centreY;
	const float along	= px * gx + py * gy;
	const float disc	= along * along - (px * px + py * py - radius * radius);

	float t = 0.0f;
	if (disc > 0.0f) {
		t = -along + sqrtf(disc);
	} else {
		/* A corner cell can sit outside the circle: fall back to the square's edge */
		t = 1e9f;
		if (gx > 1e-4f)
			t = GET_MIN(t, (1.0f - sx) / gx);
		else if (gx < -1e-4f)
			t = GET_MIN(t, -sx / gx);
		if (gy > 1e-4f)
			t = GET_MIN(t, (1.0f - sy) / gy);
		else if (gy < -1e-4f)
			t = GET_MIN(t, -sy / gy);
		if (!(t < 1e9f) || t < 0.0f)
			t = 0.0f;
		t *= pitch;
	}
	if (!(t > 0.0f))
		t = 0.0f;

	const u32 seed		  = (u32)pcFlight->SourceCell * 7919u + (u32)pcFlight->TargetCell * 104729u;
	const float heapLayer = DotHash(seed);
	const float sideRoll  = (DotHash(seed ^ 0x9e3779b9u) - 0.5f) * 2.0f;

	const float edgeInset = (float)pcFlight->Config->Dot * 0.5f + heapLayer * 2.4f * pitch;
	const float scatter	  = (pcFlight->Curl * 1.8f + sideRoll * 1.4f) * pitch;

	return (WeUi_Gfx_PointF_t){
		(float)pcFlight->From.X + t * gx - gx * edgeInset + tangentX * scatter,
		(float)pcFlight->From.Y + t * gy - gy * edgeInset + tangentY * scatter,
	};
}

WeUi_Gfx_PointF_t WeUi_Gfx_Dots_PathRebirth(const WeUi_Gfx_DotsFlight_t* pcFlight,
											const void* pcContext) {
	(void)pcContext;
	const float p	  = pcFlight->Progress;
	const float pitch = (float)pcFlight->Config->Pitch;
	float gx		  = pcFlight->GravityX;
	float gy		  = pcFlight->GravityY;
	const float gLen  = sqrtf(gx * gx + gy * gy);
	if (gLen > 1e-3f) {
		gx /= gLen;
		gy /= gLen;
	} else {
		gx = 0.0f;
		gy = 1.0f;
	}
	const float tangentX = -gy;
	const float tangentY = gx;

	const WeUi_Gfx_PointF_t ground = RebirthGround(pcFlight);
	const WeUi_Gfx_PointF_t from   = {
		(float)pcFlight->From.X,
		(float)pcFlight->From.Y,
	};
	const WeUi_Gfx_PointF_t to = {
		(float)pcFlight->To.X,
		(float)pcFlight->To.Y,
	};

	const u32 seed		  = (u32)pcFlight->SourceCell * 40503u + (u32)pcFlight->TargetCell * 31u;
	const float jitter	  = DotHash(seed);
	const float fallDelay = 0.10f * jitter;
	const float fallSpan  = 0.32f;
	const float riseStart = 0.56f + 0.12f * (1.0f - jitter);
	const float riseSpan  = 1.0f - riseStart;

	WeUi_Gfx_PointF_t pos;
	if (p < fallDelay) {
		const float shake = sinf(p / GET_MAX(0.01f, fallDelay) * (2.0f * M_PIf)) * 0.35f * pitch;
		pos.X			  = from.X + tangentX * shake * pcFlight->Curl;
		pos.Y			  = from.Y + tangentY * shake * pcFlight->Curl;
	} else if (p < fallDelay + fallSpan) {
		const float s = (p - fallDelay) / fallSpan;
		float a;
		if (s < 0.76f) {
			const float k = s / 0.76f;
			a			  = k * k;
		} else {
			const float k	   = (s - 0.76f) / 0.24f;
			const float bounce = 4.0f * k * (1.0f - k) * (0.14f + 0.08f * pcFlight->Bulge);
			a				   = 1.0f - bounce;
		}
		const float sideArc = sinf(M_PIf * s) * pcFlight->Curl * 1.4f * pitch;
		pos.X				= from.X + (ground.X - from.X) * a + tangentX * sideArc;
		pos.Y				= from.Y + (ground.Y - from.Y) * a + tangentY * sideArc;
	} else if (p < riseStart) {
		const float s =
			(p - (fallDelay + fallSpan)) / GET_MAX(0.01f, riseStart - (fallDelay + fallSpan));
		const float settle = sinf(M_PIf * s) * 0.28f * pitch * pcFlight->Curl;
		pos.X			   = ground.X + tangentX * settle;
		pos.Y			   = ground.Y + tangentY * settle;
	} else {
		const float r	 = Clamp01((p - riseStart) / GET_MAX(0.01f, riseSpan));
		const float tail = 1.0f - r;
		const float s	 = 1.0f - tail * tail * tail * (1.0f + 1.5f * r);
		const float arc	 = sinf(M_PIf * s) * pcFlight->Curl * (2.2f * pitch * pcFlight->Bulge);
		pos.X			 = ground.X + (to.X - ground.X) * s + tangentX * arc;
		pos.Y			 = ground.Y + (to.Y - ground.Y) * s + tangentY * arc;
	}

	const float e	 = pcFlight->Phase;
	const float linX = from.X + (to.X - from.X) * e;
	const float linY = from.Y + (to.Y - from.Y) * e;
	return (WeUi_Gfx_PointF_t){
		pos.X - linX,
		pos.Y - linY,
	};
}

#define DOTS_SHAKE_SECONDS	1.75f
#define DOTS_STROKE_SECONDS 0.55f
#define DOTS_TOUCH_RADIUS	3.2f

/* The fall and return are time-scaled by the caller's tempo: durations and velocities stretch
 * by it, accelerations by its square. 1 is the library's original speed. */
#define DOTS_SHAKE_GRAVITY	  1150.0f
#define DOTS_SHAKE_DAMPING	  1.8f
#define DOTS_SPRING_STIFFNESS 28.0f
#define DOTS_SPRING_DAMPING	  8.0f
#define DOTS_SPRING_RELAX	  3.0f

void WeUi_Gfx_Dots_FieldSetGravity(WeUi_Gfx_DotsField_t* pField, float gx, float gy) {
	const float len = sqrtf(gx * gx + gy * gy);
	if (len > 1e-3f) {
		pField->GravityX = gx / len;
		pField->GravityY = gy / len;
	} else {
		pField->GravityX = 0.0f;
		pField->GravityY = 1.0f;
	}
}

void WeUi_Gfx_Dots_FieldSetTempo(WeUi_Gfx_DotsField_t* pField, float tempo) {
	pField->ShakeTempo = tempo > 0.0f ? tempo : 1.0f;
}

/* On shake: shatter the character and let all pixels crumble and fall down to the bottom of the
 * display along the IMU gravity vector, pile up at the rim, and then spring back up */
void WeUi_Gfx_Dots_FieldShake(WeUi_Gfx_DotsField_t* pField, float strength) {
	if (!(strength > 0.0f))
		return;
	if (pField->GravityX == 0.0f && pField->GravityY == 0.0f)
		pField->GravityY = 1.0f;

	pField->Strength	= GET_MIN(strength, 1.5f);
	pField->ShakeSeed	= pField->ShakeSeed * 1664525u + 1013904223u;
	pField->ShakeLife	= 1.0f;
	pField->ShakeReturn = true;

	const float gx	  = pField->GravityX;
	const float gy	  = pField->GravityY;
	const float perpX = -gy;
	const float perpY = gx;
	const float tempo = pField->ShakeTempo > 0.0f ? pField->ShakeTempo : 1.0f;
	const float power = 180.0f * (0.75f + 0.50f * pField->Strength) / tempo;

	for (u16 cell = 0; cell < WEUI_GFX_DOTS_CELLS_MAX * WEUI_GFX_DOTS_CELLS_MAX; cell++) {
		const float r1 = DotHash((u32)cell * 7919u ^ pField->ShakeSeed) - 0.5f;
		const float r2 = DotHash((u32)cell * 104729u ^ (pField->ShakeSeed + 31u));

		/* Shatter sideways + initial downward drop velocity */
		const float sideVel = r1 * 2.2f * power;
		const float downVel = (0.35f + 1.15f * r2) * power;

		pField->VelX[cell] += perpX * sideVel + gx * downVel;
		pField->VelY[cell] += perpY * sideVel + gy * downVel;
	}
	pField->SpringActive = true;
}

void WeUi_Gfx_Dots_FieldTouch(WeUi_Gfx_DotsField_t* pField, s16 x0, s16 y0, s16 x1, s16 y1) {
	const float dx		 = (float)x1 - (float)x0;
	const float dy		 = (float)y1 - (float)y0;
	const float lengthSq = dx * dx + dy * dy;
	if (lengthSq < 1.0f)
		return;
	pField->Strokes[pField->Next] = (WeUi_Gfx_DotsStroke_t){
		.Start =
			{
				x0,
				y0,
			},
		.End =
			{
				x1,
				y1,
			},
		.InvLengthSq = 1.0f / lengthSq,
		.Life		 = 1.0f,
	};
	pField->Next		 = (pField->Next + 1) % WEUI_GFX_DOTS_TOUCH_SEGMENTS;
	pField->SpringActive = true;
}

#define DOTS_FIELD_STEP 0.02f

static bool FieldStepOnce(WeUi_Gfx_DotsField_t* pField, const WeUi_Gfx_Dots_t* pcDots, float dt) {
	if (pField->ShakeLife > 0.0f) {
		const float tempo = pField->ShakeTempo > 0.0f ? pField->ShakeTempo : 1.0f;
		pField->ShakeLife = GET_MAX(0.0f, pField->ShakeLife - dt / (DOTS_SHAKE_SECONDS * tempo));
	}

	bool active		   = pField->ShakeLife > 0.0f;
	bool strokesActive = false;
	for (u8 i = 0; i < WEUI_GFX_DOTS_TOUCH_SEGMENTS; i++) {
		WeUi_Gfx_DotsStroke_t* stroke = &pField->Strokes[i];
		if (stroke->Life > 0.0f) {
			stroke->Life = GET_MAX(0.0f, stroke->Life - dt / DOTS_STROKE_SECONDS);
			active |= stroke->Life > 0.0f;
		}
		strokesActive |= stroke->Life > 0.72f;
	}

	if (!pField->SpringActive && !active)
		return false;

	if (pField->GravityX == 0.0f && pField->GravityY == 0.0f)
		pField->GravityY = 1.0f;

	const bool falling	  = pField->ShakeLife > 0.45f;
	const float tempo	  = pField->ShakeTempo > 0.0f ? pField->ShakeTempo : 1.0f;
	const bool slowReturn = pField->ShakeReturn && !falling;
	const float gravAccel = falling ? DOTS_SHAKE_GRAVITY / (tempo * tempo) : 0.0f;
	const float stiffness =
		falling ? 0.0f
				: (slowReturn ? DOTS_SPRING_STIFFNESS / (tempo * tempo) : DOTS_SPRING_STIFFNESS);
	const float damping =
		expf(-dt * (falling ? DOTS_SHAKE_DAMPING / tempo
							: (slowReturn ? DOTS_SPRING_DAMPING / tempo : DOTS_SPRING_DAMPING)));
	const float relax = expf(-dt * (slowReturn ? DOTS_SPRING_RELAX / tempo : DOTS_SPRING_RELAX));
	const float gx	  = pField->GravityX;
	const float gy	  = pField->GravityY;

	const float pitch	 = (float)pcDots->Cfg.Pitch;
	const float radius	 = DOTS_TOUCH_RADIUS * pitch;
	const float radiusSq = radius * radius;
	const bool rimActive = pField->ShakeLife > 0.35f;
	const float panelW	 = (float)pcDots->Cfg.Columns * pitch;
	const float panelH	 = (float)pcDots->Cfg.Rows * pitch;
	const float centreX	 = (float)pcDots->OriginX + panelW * 0.5f;
	const float centreY	 = (float)pcDots->OriginY + panelH * 0.5f;

	bool stillMoving = false;
	for (u16 cell = 0; cell < pcDots->CellsNum; cell++) {
		float ox = pField->OffsetX[cell];
		float oy = pField->OffsetY[cell];
		float vx = pField->VelX[cell];
		float vy = pField->VelY[cell];

		const WeUi_Gfx_Point_t centre = CellCentre(pcDots, cell);
		const float px				  = (float)centre.X + ox;
		const float py				  = (float)centre.Y + oy;

		if (strokesActive)
			for (u8 i = 0; i < WEUI_GFX_DOTS_TOUCH_SEGMENTS; i++) {
				const WeUi_Gfx_DotsStroke_t* stroke = &pField->Strokes[i];
				if (stroke->Life <= 0.72f)
					continue;

				const float dx	   = (float)(stroke->End.X - stroke->Start.X);
				const float dy	   = (float)(stroke->End.Y - stroke->Start.Y);
				const float sx	   = px - (float)stroke->Start.X;
				const float sy	   = py - (float)stroke->Start.Y;
				const float proj   = (sx * dx + sy * dy) * stroke->InvLengthSq;
				const float t	   = Clamp01(proj);
				const float rx	   = sx - t * dx;
				const float ry	   = sy - t * dy;
				const float distSq = rx * rx + ry * ry;
				if (distSq >= radiusSq)
					continue;

				const float dist	= sqrtf(distSq) + 0.5f;
				const float falloff = 1.0f - distSq / radiusSq;
				const float weight	= falloff * falloff * (stroke->Life - 0.72f) * 3.5f;
				const float jitter	= (DotHash((u32)cell * 131u + i) - 0.5f) * pitch * 0.8f;

				const float pushX = (rx / dist) * (1.8f * pitch) + dx * 0.45f + jitter;
				const float pushY = (ry / dist) * (1.8f * pitch) + dy * 0.45f - jitter;

				ox += weight * pushX * 0.35f;
				oy += weight * pushY * 0.35f;
				vx += weight * pushX * 6.5f;
				vy += weight * pushY * 6.5f;
				pField->SpringActive = true;
			}

		if (rimActive) {
			const float rxp		  = px - centreX;
			const float ryp		  = py - centreY;
			const float distSq	  = rxp * rxp + ryp * ryp;
			/* Per-dot pile depth near the bottom rim so fallen pcDots form a multi-layered heap */
			const float pileLayer = DotHash((u32)cell * 40503u ^ pField->ShakeSeed);
			const float maxRad	  = panelW * (0.36f + 0.11f * pileLayer);

			if (distSq > maxRad * maxRad) {
				const float dist = sqrtf(distSq);
				const float nx	 = rxp / dist;
				const float ny	 = ryp / dist;
				const float over = dist - maxRad;

				ox -= nx * over;
				oy -= ny * over;

				const float vn = vx * nx + vy * ny;
				if (vn > 0.0f) {
					vx = (vx - 1.32f * vn * nx) * 0.65f;
					vy = (vy - 1.32f * vn * ny) * 0.65f;
				}
			}
		}

		if (!falling && ox == 0.0f && oy == 0.0f && vx == 0.0f && vy == 0.0f)
			continue;

		if (falling) {
			const float weight =
				0.75f + 0.55f * DotHash((u32)cell * 2654435761u ^ pField->ShakeSeed);
			vx = (vx + gx * gravAccel * weight * dt) * damping;
			vy = (vy + gy * gravAccel * weight * dt) * damping;
		} else {
			const float distSq	  = ox * ox + oy * oy;
			const float rankStiff = 0.80f + 0.45f * DotHash((u32)cell * 977u);
			const float nonLinearK =
				stiffness * rankStiff * (0.75f + 0.90f * distSq / (distSq + 400.0f));
			const float curlK = 0.20f * nonLinearK * ((cell & 1u) ? 1.0f : -1.0f) *
								(pField->ShakeLife > 0.0f ? pField->ShakeLife * 2.0f : 0.0f);

			vx = (vx - (nonLinearK * ox - curlK * oy) * dt) * damping;
			vy = (vy - (nonLinearK * oy + curlK * ox) * dt) * damping;
		}

		ox += vx * dt;
		oy += vy * dt;

		/* Explicit damping leaves a slow mode near rest: relax the offset as well, so a
		 * touched or shaken light comes to rest instead of ringing for seconds */
		if (!falling) {
			ox *= relax;
			oy *= relax;
			vx *= relax;
			vy *= relax;
		}

		if (!falling && ox * ox + oy * oy < 0.15f && vx * vx + vy * vy < 1.5f) {
			ox = oy = vx = vy = 0.0f;
		} else {
			stillMoving = true;
		}

		pField->OffsetX[cell] = ox;
		pField->OffsetY[cell] = oy;
		pField->VelX[cell]	  = vx;
		pField->VelY[cell]	  = vy;
	}

	pField->SpringActive = stillMoving;
	if (!stillMoving)
		pField->ShakeReturn = false;
	return active || stillMoving;
}

bool WeUi_Gfx_Dots_FieldStep(WeUi_Gfx_DotsField_t* pField, const WeUi_Gfx_Dots_t* pcDots,
							 float dt) {
	if (!pField || !pcDots)
		return false;

	bool active = pField->SpringActive;
	if (!(dt > 0.0f))
		return active || pField->ShakeLife > 0.0f;

	while (dt > 0.0f) {
		const float step = GET_MIN(dt, DOTS_FIELD_STEP);
		dt -= step;
		if (!FieldStepOnce(pField, pcDots, step)) {
			active = false;
			break;
		}
		active = true;
	}

	return active;
}

static WeUi_Gfx_PointF_t FieldOffset(const WeUi_Gfx_DotsField_t* pcField, u16 cell) {
	const u16 safeCell = cell < WEUI_GFX_DOTS_CELLS_MAX * WEUI_GFX_DOTS_CELLS_MAX ? cell : 0;
	return (WeUi_Gfx_PointF_t){
		pcField->OffsetX[safeCell],
		pcField->OffsetY[safeCell],
	};
}

RET_STATE_t WeUi_Gfx_Dots_MorphFrameWith(WeUi_Gfx_Dots_t* pDots, WeUi_Gfx_DotsMorph_t* pMorph,
										 u8 progress, const WeUi_Gfx_DotsMotion_t* pcMotion,
										 const WeUi_Gfx_Target_t* pcTarget,
										 WeUi_Gfx_ClipRect_t* pRects, u8 max, u8* pNum) {
	if (!pDots || !pMorph || !pcTarget || !pcTarget->pBuf || !pRects || !max || !pNum ||
		(pcTarget->Format != WEUI_GFX_TARGET_RGB565 &&
		 pcTarget->Format != WEUI_GFX_TARGET_RGB565_BE))
		return RET_STATE_ERR_PARAM;
	*pNum = 0;
	if (!pMorph->Started) {
		if (!progress && !pMorph->LiveSource && !(pcMotion && pcMotion->Field))
			return RET_STATE_SUCCESS;
		for (u16 i = 0; i < pDots->CellsNum; i++) {
			if (!pDots->Drawn[i] || pDots->Drawn[i] > WEUI_GFX_DOTS_LEVEL_MAX)
				continue;
			WeUi_Gfx_Point_t pt = CellCentre(pDots, i);
			MorphInclude(&pMorph->Previous,
						 WeUi_Gfx_Dots_BoxOf(pcTarget, pt.X, pt.Y, pDots->Cfg.DotBright));
		}
		pMorph->Started = true;
	}

	WeUi_Gfx_ClipRect_t damage = pMorph->Previous;
	for (s16 y = damage.Y0; y < damage.Y1; y++) {
		u16* row = (u16*)pcTarget->pBuf + (u32)(y - pcTarget->Rect.Y0) * pcTarget->Stride +
				   (damage.X0 - pcTarget->Rect.X0);
		memset(row, 0, (size_t)(damage.X1 - damage.X0) * sizeof(*row));
	}
	pMorph->Previous = (WeUi_Gfx_ClipRect_t){0};
	const bool be	 = pcTarget->Format == WEUI_GFX_TARGET_RGB565_BE;

	const bool fieldDisplacing =
		pcMotion && pcMotion->Field &&
		(pcMotion->Field->SpringActive || pcMotion->Field->ShakeLife > 0.0f);
	if (progress == 255 && !fieldDisplacing) {
		for (u16 cell = 0; cell < pDots->CellsNum; cell++) {
			const u8 level	   = TrailLevel(&pMorph->TargetTrail, cell);
			pDots->Drawn[cell] = level;
			if (!level)
				continue;

			const WeUi_Gfx_Point_t centre = CellCentre(pDots, cell);
			const u8 size = level >= pDots->Cfg.BrightAt ? pDots->Cfg.DotBright : pDots->Cfg.Dot;
			u16 shades[WEUI_GFX_DOTS_COVER_MAX + 1];
			WeUi_Gfx_Dots_Shades(shades, pMorph->TargetTrail.Colour[cell], level, be);
			WeUi_Gfx_Dots_Box(pcTarget, centre.X - size / 2, centre.Y - size / 2, size, shades,
							  pDots->Mask[size == pDots->Cfg.DotBright]);
			MorphInclude(&pMorph->Previous,
						 WeUi_Gfx_Dots_BoxOf(pcTarget, centre.X, centre.Y, size));
		}

		memcpy(pDots->Heat, pMorph->TargetTrail.Heat,
			   (size_t)pDots->CellsNum * sizeof(pDots->Heat[0]));
		memcpy(pDots->Colour, pMorph->TargetTrail.Colour,
			   (size_t)pDots->CellsNum * sizeof(pDots->Colour[0]));

		MorphInclude(&damage, pMorph->Previous);
		if (damage.X0 < damage.X1) {
			pRects[0] = damage;
			*pNum	  = 1;
		}
		return RET_STATE_SUCCESS;
	}

	const WeUi_Gfx_Point_t centre = {
		pDots->OriginX + pDots->Cfg.Columns * pDots->Cfg.Pitch / 2,
		pDots->OriginY + pDots->Cfg.Rows * pDots->Cfg.Pitch / 2,
	};
	const WeUi_Gfx_PointF_t fromCentrePx = {
		(float)pDots->OriginX + (pMorph->SourceCentre.X + 0.5f) * (float)pDots->Cfg.Pitch,
		(float)pDots->OriginY + (pMorph->SourceCentre.Y + 0.5f) * (float)pDots->Cfg.Pitch,
	};
	const WeUi_Gfx_PointF_t toCentrePx = {
		(float)pDots->OriginX + (pMorph->TargetCentre.X + 0.5f) * (float)pDots->Cfg.Pitch,
		(float)pDots->OriginY + (pMorph->TargetCentre.Y + 0.5f) * (float)pDots->Cfg.Pitch,
	};

	const float stagger	 = pcMotion ? GET_MAX(0.0f, GET_MIN(0.85f, pcMotion->Stagger)) : 0.0f;
	const float maxDelay = stagger * 255.0f;
	const float span	 = GET_MAX(1.0f, 255.0f - maxDelay);
	const float spread =
		(pcMotion && pcMotion->Spread > 0.0f) ? GET_MIN(pcMotion->Spread, 2.5f) : 1.0f;

	for (u16 i = 0; i < pMorph->Count; i++) {
		const WeUi_Gfx_DotsPair_t pair = pMorph->Pairs[i];
		const bool isSplit			   = (pair.Flags & WEUI_GFX_DOTS_PAIR_SPLIT) != 0;
		const bool isMerge			   = (pair.Flags & WEUI_GFX_DOTS_PAIR_MERGE) != 0;
		const u16 sourceCell		   = pair.From != WEUI_GFX_DOTS_CELL_NONE ? pair.From : pair.To;
		const u16 targetCell		   = pair.To != WEUI_GFX_DOTS_CELL_NONE ? pair.To : sourceCell;

		const u8 srcLvlRaw	 = TrailLevel(&pMorph->SourceTrail, sourceCell);
		const u8 dstLvlRaw	 = TrailLevel(&pMorph->TargetTrail, targetCell);
		const bool rebirth	 = pcMotion && pcMotion->Rebirth;
		/* Never copy source brightness or colour into an unlit pcTarget cell: if dstLvlRaw is 0
		 * or this is a merging extra dot, it must fade to 0; during rebirth, extra source dots
		 * fade out and new split dots spawn while the pile recolours on the ground */
		const u8 sourceLevel = isSplit ? 0 : srcLvlRaw;
		const u8 targetLevel = isMerge ? 0 : dstLvlRaw;

		const u16 sourceColour = srcLvlRaw ? pMorph->SourceTrail.Colour[sourceCell]
										   : pMorph->TargetTrail.Colour[targetCell];
		const u16 targetColour = dstLvlRaw ? pMorph->TargetTrail.Colour[targetCell]
										   : pMorph->SourceTrail.Colour[sourceCell];

		const float delay = maxDelay * ((float)pair.Delay / 255.0f);
		const float u	  = Clamp01(((float)progress - delay) / span);
		const float tail  = 1.0f - u;
		/* Steep quintic S-spring: slow tension at launch, fast mid-flight snap, long exponential brake */
		const float u2	  = u * u;
		const float t2	  = tail * tail;
		const float e	  = u < 0.5f ? 16.0f * u2 * u2 * u : 1.0f - 16.0f * t2 * t2 * tail;
		const float pulse = sinf(M_PIf * e);

		const float groundShift = Clamp01(((float)progress / 255.0f - 0.38f) / 0.22f);
		const float baseT		= rebirth ? groundShift : e;
		const float baseLevel	= (float)sourceLevel + (float)(targetLevel - sourceLevel) * baseT;
		const float boosted		= baseLevel * (1.0f + 0.25f * pulse);
		const u8 level			= (u8)GET_MIN((float)WEUI_GFX_DOTS_LEVEL_MAX, boosted + 0.5f);
		if (!level)
			continue;

		const u8 mix =
			!srcLvlRaw ? 255 : (!dstLvlRaw ? 0 : (u8)(255.0f * (rebirth ? groundShift : e) + 0.5f));
		const WeUi_Gfx_Point_t from = CellCentre(pDots, sourceCell);
		const WeUi_Gfx_Point_t to	= CellCentre(pDots, targetCell);
		WeUi_Gfx_PointF_t pos		= {
			(float)from.X + (float)(to.X - from.X) * e,
			(float)from.Y + (float)(to.Y - from.Y) * e,
		};

		if (rebirth ? (progress > 0 && progress < 255) : (e > 0.0f && e < 1.0f)) {
			const WeUi_Gfx_DotsFlight_t flight = {
				.From		= from,
				.To			= to,
				.FromCentre = fromCentrePx,
				.ToCentre	= toCentrePx,
				.SourceCell = sourceCell,
				.TargetCell = targetCell,
				.Phase		= e,
				.LocalTime	= u,
				.Progress	= (float)progress / 255.0f,
				.Pulse		= pulse,
				.Spread		= spread,
				.Curl		= (float)pair.Curl / 127.0f,
				.Bulge		= 0.6f + 0.8f * ((float)pair.Bulge / 255.0f),
				.ColumnShare =
					((float)(targetCell % pDots->Cfg.Columns) + 0.5f) / pDots->Cfg.Columns,
				.RowShare = ((float)(targetCell / pDots->Cfg.Columns) + 0.5f) / pDots->Cfg.Rows,
				.SourceColumnShare =
					((float)(sourceCell % pDots->Cfg.Columns) + 0.5f) / pDots->Cfg.Columns,
				.SourceRowShare =
					((float)(sourceCell / pDots->Cfg.Columns) + 0.5f) / pDots->Cfg.Rows,
				.GravityX = (pcMotion && pcMotion->Field) ? pcMotion->Field->GravityX : 0.0f,
				.GravityY = (pcMotion && pcMotion->Field) ? pcMotion->Field->GravityY : 1.0f,
				.Centre	  = centre,
				.Config	  = &pDots->Cfg,
			};
			WeUi_Gfx_DotsPath_t path =
				pcMotion && pcMotion->Path ? pcMotion->Path : WeUi_Gfx_Dots_PathArc;
			WeUi_Gfx_PointF_t offset = path(&flight, pcMotion ? pcMotion->Context : NULL);
			pos.X += offset.X;
			pos.Y += offset.Y;
		}
		if (pcMotion && pcMotion->Field) {
			WeUi_Gfx_PointF_t offset = FieldOffset(pcMotion->Field, targetCell);
			pos.X += offset.X;
			pos.Y += offset.Y;
		}
		const float margin = pDots->Cfg.DotBright;
		if (!(pos.X >= pcTarget->Rect.X0 - margin && pos.X < pcTarget->Rect.X1 + margin &&
			  pos.Y >= pcTarget->Rect.Y0 - margin && pos.Y < pcTarget->Rect.Y1 + margin))
			continue;
		const s16 x = (s16)lroundf(pos.X), y = (s16)lroundf(pos.Y);
		const u8 size = level >= pDots->Cfg.BrightAt ? pDots->Cfg.DotBright : pDots->Cfg.Dot;
		u16 shades[WEUI_GFX_DOTS_COVER_MAX + 1];
		WeUi_Gfx_Dots_Shades(shades, WeUi_Gfx_Dots_Mix(sourceColour, targetColour, mix), level, be);
		WeUi_Gfx_Dots_Box(pcTarget, x - size / 2, y - size / 2, size, shades,
						  pDots->Mask[size == pDots->Cfg.DotBright]);
		MorphInclude(&pMorph->Previous, WeUi_Gfx_Dots_BoxOf(pcTarget, x, y, size));
	}
	MorphInclude(&damage, pMorph->Previous);
	if (damage.X0 < damage.X1) {
		pRects[0] = damage;
		*pNum	  = 1;
	}

	if (progress == 255) {
		memcpy(pDots->Heat, pMorph->TargetTrail.Heat,
			   (size_t)pDots->CellsNum * sizeof(pDots->Heat[0]));
		memcpy(pDots->Colour, pMorph->TargetTrail.Colour,
			   (size_t)pDots->CellsNum * sizeof(pDots->Colour[0]));
		for (u16 i = 0; i < pDots->CellsNum; i++)
			pDots->Drawn[i] = TrailLevel(&pMorph->TargetTrail, i);
	}
	return RET_STATE_SUCCESS;
}

RET_STATE_t WeUi_Gfx_Dots_MorphFrame(WeUi_Gfx_Dots_t* pDots, WeUi_Gfx_DotsMorph_t* pMorph,
									 u8 progress, const WeUi_Gfx_Target_t* pcTarget,
									 WeUi_Gfx_ClipRect_t* pRects, u8 max, u8* pNum) {
	return WeUi_Gfx_Dots_MorphFrameWith(pDots, pMorph, progress, NULL, pcTarget, pRects, max, pNum);
}

#endif /* WEUI_USE_COMPONENT__MORPH */

#endif /* WEUI_USE_COMPONENT__DOTS */
