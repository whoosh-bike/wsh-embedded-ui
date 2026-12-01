#ifndef __WEUI_GFX_DOTS_H
#define __WEUI_GFX_DOTS_H

#include "weui_gfx_fill.h"

/**
 * @file weui_gfx_dots.h
 * @brief A picture shown as a panel of dots, with a phosphor trail between the frames.
 *
 * The source is a small grid of cells - a cell a dot - and the caller makes it however it likes:
 * a scene built in the grid's own coordinates, an image, anything. The grid is the picture at the
 * panel's scale divided by a pitch: 466 px across at a 16 px pitch is 29x29 cells, 841 of them
 * instead of 217 156 pixels. What the caller draws costs a cell a pixel, and what reaches the
 * panel is a dot for every cell that changed - the black between the dots is never touched, so a
 * still picture costs nothing at all.
 *
 * A cell's level is its colour's brightness, kept in 0..WEUI_GFX_DOTS_LEVEL_MAX, through
 * Cfg.Gamma: below 1 it lifts what is dim, so a thin line or a small sparkle that covers little
 * of its cell still lights a dot. It falls by Cfg.Decay levels a second, and the cell shows the
 * brighter of its level and that trail: a fast move or a change of pose leaves a fading tail on
 * the cells it passed.
 *
 * A dot keeps the cell's own colour, so a coloured picture stays coloured. MonoShare paints every
 * dot Mono instead, a share of the way there.
 *
 * A dot is a rounded square - Corner 0 for a square, the maximum for a circle - at Dot across,
 * or DotBright across from BrightAt up: a bright cell's dot swells. Both fit in Pitch, so dots
 * never overlap.
 *
 * The shapes light the share of their cell that they cover, and that is the brightness the eye
 * gets: a square all of it, a rounded one 0.9, a circle 0.78, a diamond 0.64, a triangle and a
 * heart about a half. A smaller shape therefore reads dimmer at the same level - the level is
 * per cell, the ink is per shape.
 *
 * A dot is always upright: a picture that turns turns inside the grid, the stamps do not. A
 * panel of real LEDs would not turn either, and the grid keeps its own frame the same way.
 *
 * The frame is the caller's, in the format of its choosing, and so is clearing it: the pass
 * writes the dots it changed and nothing else. The rectangle it returns is what to send to the
 * panel - not the whole screen.
 */

/** @brief Cells of a grid across and down, at most: the pass keeps a cell's numbers in RAM */
#ifndef WEUI_GFX_DOTS_CELLS_MAX
#define WEUI_GFX_DOTS_CELLS_MAX 64
#endif /* WEUI_GFX_DOTS_CELLS_MAX */

/** @brief Pixels across a dot, at most */
#ifndef WEUI_GFX_DOTS_DOT_MAX
#define WEUI_GFX_DOTS_DOT_MAX 32
#endif /* WEUI_GFX_DOTS_DOT_MAX */

/** @brief Brightness levels a dot is drawn at: 0 is off, this the brightest */
#define WEUI_GFX_DOTS_LEVEL_MAX 15

/** @brief Steps a dot's edge is drawn in, as a share of its level: a stamp is a nibble a pixel */
#define WEUI_GFX_DOTS_COVER_MAX 15

/** @brief A dot's shape; Corner rounds a square's corners off */
typedef enum {
	WEUI_GFX_DOTS_SQUARE = 0, /**< a square, Corner 0 for sharp corners and 255 for a circle */
	WEUI_GFX_DOTS_CIRCLE,
	WEUI_GFX_DOTS_DIAMOND,
	WEUI_GFX_DOTS_TRIANGLE, /**< pointing up */
	WEUI_GFX_DOTS_HEART,
	WEUI_GFX_DOTS_SHAPES,
} WEUI_GFX_DOTS_SHAPE_t;

typedef struct {
	u8 Columns;
	u8 Rows;
	u8 Pitch;	  /**< panel px from one dot's centre to the next */
	u8 Dot;		  /**< px across a dot at the levels below BrightAt */
	u8 DotBright; /**< px across it from BrightAt up */
	u8 BrightAt;  /**< the first level with the bigger dot */
	u8 Shape;	  /**< WEUI_GFX_DOTS_SHAPE_t */
	u8 Corner;	  /**< a square's corners: the share of its half size rounded off */
	u8 MonoShare; /**< 0 the cell's own colour, 255 Mono */
	/**
	 * The cell's brightness curve: 1 draws the level as the colour's luma, below it lifts what
	 * is dim - a thin line or a small spot covers little of its cell and would barely light it
	 * otherwise. 0.5 is a strong lift, 0.7 a gentle one
	 */
	float Gamma;
	WeUi_Gfx_Color_t Mono;
	float Decay; /**< levels a second the trail loses */
} WeUi_Gfx_DotsCfg_t;

/** @brief What the pass keeps: the caller holds one, a cell its trail */
typedef struct {
	WeUi_Gfx_DotsCfg_t Cfg;
	u16 CellsNum;
	s16 OriginX; /**< the first cell's dot's corner in the target, px */
	s16 OriginY;
	u8 Level[256]; /**< a colour's luma through Cfg.Gamma */
	u8 Heat[WEUI_GFX_DOTS_CELLS_MAX * WEUI_GFX_DOTS_CELLS_MAX];
	u8 Drawn[WEUI_GFX_DOTS_CELLS_MAX * WEUI_GFX_DOTS_CELLS_MAX];
	/** The colour the cell last showed: a trail fades in it after the picture has left */
	u16 Colour[WEUI_GFX_DOTS_CELLS_MAX * WEUI_GFX_DOTS_CELLS_MAX];
	u8 Mask[2][WEUI_GFX_DOTS_DOT_MAX * WEUI_GFX_DOTS_DOT_MAX];
} WeUi_Gfx_Dots_t;

/**
 * @brief The pass set up: the dot stamps cut to the configuration and every cell waiting to be
 *        drawn. The first frame writes every cell, so the grid's frame is the dots' - the
 *        corners the dots never reach are the caller's to clear.
 * @return RET_STATE_ERR_PARAM for a grid over WEUI_GFX_DOTS_CELLS_MAX or empty, a dot bigger
 *         than its pitch or than WEUI_GFX_DOTS_DOT_MAX, DotBright below Dot, BrightAt past the
 *         top level, or a decay or gamma not above zero.
 */
RET_STATE_t WeUi_Gfx_Dots_Init(WeUi_Gfx_Dots_t* pDots, const WeUi_Gfx_DotsCfg_t* pcCfg);

/** @brief Nothing lit, no trail, every cell drawn again: the frame the caller has is new */
void WeUi_Gfx_Dots_Reset(WeUi_Gfx_Dots_t* pDots);

/**
 * @brief The grid a frame on: the trail falls, each cell takes the brighter of its level and
 *        the trail, and the cells whose level or colour changed are stamped into the target.
 * @param pcGrid the grid's cells, WEUI_GFX_TARGET_RGB565 pixels, gridStride a row
 * @param dt seconds on; 0 leaves the trail as it is
 * @param pRects where on the panel the stamps went, the target's rectangle cut to what it
 *        holds: boxes nearer than a pitch are given as one, and past `max` they merge anyway -
 *        what a panel wants to send, not the whole of it. `*pNum` is 0 when none changed.
 * @return RET_STATE_ERR_PARAM for a missing grid, target or list, `max` 0, or a target whose
 *         format is not 5-6-5
 */
RET_STATE_t WeUi_Gfx_Dots_Frame(WeUi_Gfx_Dots_t* pDots, const u16* pcGrid, u32 gridStride, float dt,
								const WeUi_Gfx_Target_t* pcTarget, WeUi_Gfx_ClipRect_t* pRects,
								u8 max, u8* pNum);

#endif /* __WEUI_GFX_DOTS_H */
