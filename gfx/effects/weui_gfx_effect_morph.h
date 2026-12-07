#ifndef __WEUI_GFX_EFFECT_MORPH_H
#define __WEUI_GFX_EFFECT_MORPH_H

#include "def_types.h"
#include "weui_gfx_effect_types.h"

typedef struct {
	WeUi_Gfx_ColorPoint_t From;
	WeUi_Gfx_ColorPoint_t To;
} WeUi_Gfx_MorphPair_t;

typedef struct {
	WeUi_Gfx_Point_t Origin;
	u16 Width;
	u16 Height;
	WeUi_Gfx_ColorRaw_t Background;
	u8 ParticleSize; /* Square side in pixels; zero selects one pixel. */
} WeUi_Gfx_MorphArea_t;

/* Paint pre-paired particles over the drawing frame. The caller restores the background. */
void WeUi_Gfx_Morph_Draw(const WeUi_Gfx_MorphPair_t* pcPairs, size_t count, float progress);

/* A NULL area samples the entire display against black. Scratch belongs to the caller. */
RET_STATE_t WeUi_Gfx_Effect_Morph(WeUi_Gfx_Effect_RenderCb_t incoming, u16 frames,
								  const WeUi_Gfx_MorphArea_t* pcArea,
								  WeUi_Gfx_MorphPair_t* pScratch, u16 capacity);

#endif /* __WEUI_GFX_EFFECT_MORPH_H */
