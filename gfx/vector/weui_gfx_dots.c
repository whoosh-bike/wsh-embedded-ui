#include "weui_gfx_dots.h"

#include <math.h>
#include <string.h>

#include "weui_gfx_adapter.h"
#include "weui_gfx_transform.h"

#if WEUI_USE_COMPONENT__DOTS

/* A cell's trail in 0..255, a level 1/16 of it: the sixteenths below a level still count, so a
 * trail that falls between two levels lands on the lower one only when it is all but there */
#define WEUI_GFX_DOTS_HEAT_MAX	 255
#define WEUI_GFX_DOTS_HEAT_LEVEL (WEUI_GFX_DOTS_HEAT_MAX / WEUI_GFX_DOTS_LEVEL_MAX)

/* A dot's edge is one pixel wide, whatever the dot's size */
#define WEUI_GFX_DOTS_EDGE 0.5f

/* A diamond for the square's area: its vertex reach against the square's half size */
#define WEUI_GFX_DOTS_DIAMOND_REACH 1.15f

/* A heart from two lobes and a point, in shares of the dot's half size, y down */
#define WEUI_GFX_DOTS_HEART_LOBE_X	0.42f
#define WEUI_GFX_DOTS_HEART_LOBE_Y	(-0.42f)
#define WEUI_GFX_DOTS_HEART_LOBE_R	0.46f
#define WEUI_GFX_DOTS_HEART_BASE_Y	(-0.42f)
#define WEUI_GFX_DOTS_HEART_BASE_X	0.86f
#define WEUI_GFX_DOTS_HEART_POINT_Y 0.95f

/* The colour a cell's dot is drawn at, per coverage step of its stamp */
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

/* The dot's stamp: the share of each pixel it covers, a nibble */
static void WeUi_Gfx_Dots_Stamp(u8* pcMask, u8 size, const WeUi_Gfx_DotsCfg_t* pcCfg) {
	const float half	 = (float)size * .5f;
	const float radius	 = half * (float)pcCfg->Corner / 255.0f;
	const float straight = half - radius;
	const float centre	 = half - .5f;
	/* A diamond for its area: the same as the square's, its corners a little past the middle */
	const float reach	 = half * WEUI_GFX_DOTS_DIAMOND_REACH;

	for (u8 y = 0; y < size; y++)
		for (u8 x = 0; x < size; x++) {
			const float dx = (float)x - centre;
			const float dy = (float)y - centre;
			/* Distance to the edge, positive outside: the cover of a pixel is its fall from that */
			float d;
			switch (pcCfg->Shape) {
				case WEUI_GFX_DOTS_CIRCLE:
					d = sqrtf(dx * dx + dy * dy) - half;
					break;
				case WEUI_GFX_DOTS_DIAMOND:
					d = (fabsf(dx) + fabsf(dy) - reach) * (float)M_SQRT1_2;
					break;
				case WEUI_GFX_DOTS_TRIANGLE: {
					/* Point up: the width at a height grows from nothing at the apex to the base */
					const float u = dx / half, v = dy / half;
					d = fmaxf(fabsf(u) - (v + 1.0f) * .5f, v - 1.0f) * half;
					break;
				}
				case WEUI_GFX_DOTS_HEART: {
					/* Two lobes over a triangle: the nearer of the shapes is the outline */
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
					/* A rounded box: the nearest side where the pixel is inside it, and the
					 * corner's arc where it is past both */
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

/* A cell's brightness, 0..LEVEL_MAX, from its 5-6-5 colour's luma through the pass's curve */
static u8 WeUi_Gfx_Dots_Luma(u16 colour) {
	const u32 red	= (u32)((colour >> 11) & 0x1Fu) * 255u / 31u;
	const u32 green = (u32)((colour >> 5) & 0x3Fu) * 255u / 63u;
	const u32 blue	= (u32)(colour & 0x1Fu) * 255u / 31u;

	return (u8)((red * 77u + green * 150u + blue * 29u) >> 8);
}

/* The luma of a colour to a level, a gamma the caller chose: below 1 lifts what is dim */
static void WeUi_Gfx_Dots_Curve(WeUi_Gfx_Dots_t* pDots, float gamma) {
	for (u32 luma = 0; luma < NUM_ELEMENTS(pDots->Level); luma++) {
		const float share  = powf((float)luma / 255.0f, gamma);
		pDots->Level[luma] = (u8)(share * (float)WEUI_GFX_DOTS_LEVEL_MAX + .5f);
	}
}

/* The cell's colour, MonoShare of the way to the mono one */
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

/**
 * A dot's box in the target: filled with the shades through the stamp, or with black when there
 * are none. Clipped to what the target holds - a dot at the panel's edge loses the pixels past it.
 */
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
			pRow[x - left] = pcShades[pcCover[x - x0]];
	}
}

/* A box added to the list, merged with every one near it: a panel takes a rectangle as one
 * window, so two dots a pixel apart are worth one */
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
		i		  = 0; /* the grown one may now reach those passed over */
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

/* A dot's box in the target, cut to what it holds: a dot at the panel's edge loses the pixels
 * past it */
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
	/* No level is 255: every cell is drawn on the first frame after this */
	memset(pDots->Drawn, 0xFF, sizeof(pDots->Drawn));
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
	/* The grid is centred in the target, and so are its cells' dots in the cells */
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
			const u8 source	 = pDots->Level[WeUi_Gfx_Dots_Luma(colour)];
			const u8 target	 = (u8)(source * WEUI_GFX_DOTS_HEAT_LEVEL);

			/* The cell's colour is the one it showed last: a trail fades in that, not in the
			 * black the picture has left behind */
			const u16 shade = source > 0 ? WeUi_Gfx_Dots_Mix(colour, mono, pcCfg->MonoShare)
										 : pDots->Colour[cell];

			u8 heat = pDots->Heat[cell];
			if (fall < 1.0f)
				heat = (u8)((float)heat * fall);
			if (target > heat)
				heat = target;
			pDots->Heat[cell] = heat;

			const u8 level =
				(u8)(((u16)heat * WEUI_GFX_DOTS_LEVEL_MAX + WEUI_GFX_DOTS_HEAT_MAX / 2) /
					 WEUI_GFX_DOTS_HEAT_MAX);
			if (level == pDots->Drawn[cell] && shade == pDots->Colour[cell])
				continue;

			pDots->Drawn[cell]	= level;
			pDots->Colour[cell] = shade;

			const u8 size = level >= pcCfg->BrightAt ? pcCfg->DotBright : pcCfg->Dot;
			const s16 cx  = (s16)(pDots->OriginX + (s16)column * pcCfg->Pitch + pcCfg->Pitch / 2);
			const s16 cy  = (s16)(pDots->OriginY + (s16)row * pcCfg->Pitch + pcCfg->Pitch / 2);
			const s16 x0  = (s16)(cx - size / 2);
			const s16 y0  = (s16)(cy - size / 2);

			/* The biggest box first: a dot that shrinks leaves no ring of its old size */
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

#endif /* WEUI_USE_COMPONENT__DOTS */
