#ifndef __WEUI_GFX_FONT_H
#define __WEUI_GFX_FONT_H

#include "weui_gfx_fill.h"

/**
 * @file weui_gfx_font.h
 * @brief A font baked on a host: one trimmed 4-bit mask per code point, in one read-only pack.
 *
 * A glyph keeps only its ink box: how wide and tall it is, where its left edge sits from the
 * pen and its top from the line's, how far the pen moves, two pixels of coverage in a byte, and
 * the first and last inked column of every row. Sixteen coverage levels are enough for text at
 * a readable size, and on a known background they are sixteen ready colours: a pixel is a
 * lookup and a store, never a blend. That is the whole reason the masks are baked here - an
 * outline tessellated and antialiased per frame costs orders of magnitude more.
 *
 * The pack is made by tools/font_bake.py from a TTF: the advances and the ink come from
 * HarfBuzz, so a missing script is added as a second font baked at the same cap height rather
 * than guessed at on the board. No font file is parsed here, and nothing is allocated.
 *
 * The board only walks the text: find the code point - the records are sorted, so a binary
 * search - place the mask at the pen, step the pen by the advance. Revealing a character is
 * its coverage times an alpha, which on a solid background is just another ready colour.
 */

/** @brief A colour from 0xRRGGBB, as the page writes it: #A78BFA is 0xA78BFA */
static inline WeUi_Gfx_Color_t WeUi_Gfx_Color_Hex(u32 rgb) {
	const WeUi_Gfx_Color_t colour = {
		.R = (u8)(rgb >> 16),
		.G = (u8)(rgb >> 8),
		.B = (u8)rgb,
	};
	return colour;
}

/** @brief The pack's first four bytes, then the version, so a stale file is refused */
#define WEUI_GFX_FONT_MAGIC	  0x544E4657u /* "WFNT" */
#define WEUI_GFX_FONT_VERSION 2u

/** @brief What the pack starts with: counts, the line box, and where the sections begin */
typedef struct {
	u8 Magic[4];
	u16 Version;
	u16 Glyphs;
	u16 Line;	/**< one line's height, the masks' boxes included */
	u16 Ascent; /**< from the line's top down to the baseline */
	u32 BitsSize;
	u32 ExtSize;
} WeUi_Gfx_Font_Head_t;

/** @brief One code point: its mask, its place from the pen and the line's top, its advance */
typedef struct {
	u32 Code;	/**< sorted ascending, so a code point is a binary search */
	u32 BitsAt; /**< into the pack's coverage section */
	u32 ExtAt;	/**< into the pack's column section, two bytes a row */
	u16 Adv;
	u8 W, H;
	s8 Ox, Oy;
} WeUi_Gfx_FontGlyph_t;

_Static_assert(sizeof(WeUi_Gfx_Font_Head_t) == 20, "the pack's header is not 20 bytes");
_Static_assert(sizeof(WeUi_Gfx_FontGlyph_t) == 20, "a glyph record is not 20 bytes");

/** @brief A font ready to draw: the three sections of the pack it points into */
typedef struct {
	const u8* pBits;
	const u8* pExt;
	const WeUi_Gfx_FontGlyph_t* pcGlyphs;
	u16 Glyphs;
	u16 Line;	/* in panel pixels: the mask's line times Scale */
	u16 Ascent; /* likewise */
	u8 Scale;	/* panel pixels a mask pixel takes; the masks are baked small and grown */
} WeUi_Gfx_Font_t;

/**
 * @brief Check a pack and point the font at its sections, without copying or allocating.
 * @return RET_STATE_ERR_PARAM for a null pack or a wrong size, magic or version
 */
RET_STATE_t WeUi_Gfx_Font_Load(WeUi_Gfx_Font_t* pFont, const void* pPack, size_t size);

/**
 * @brief Grow the font: a mask pixel takes scale panel pixels, sampled smoothly so the pixel
 *        grid shows with soft edges. Call once after Load: the line and the baseline are
 *        multiplied here, the advances and the draw follow.
 */
void WeUi_Gfx_Font_SetScale(WeUi_Gfx_Font_t* pFont, u8 scale);

/** @brief The record of a code point, or NULL when the pack has no glyph for it */
const WeUi_Gfx_FontGlyph_t* WeUi_Gfx_Font_Glyph(const WeUi_Gfx_Font_t* pcFont, u32 code);

/** @brief How far the pen moves for a code point; 0 when it is not in the pack */
u16 WeUi_Gfx_Font_Advance(const WeUi_Gfx_Font_t* pcFont, u32 code);

/**
 * @brief The next code point of a UTF-8 string, and how many bytes it took. A broken sequence
 *        gives one replacement byte rather than swallowing the rest of the string
 * @param ppText the cursor; it is moved past the character. `*ppText` must not be NULL
 */
u32 WeUi_Gfx_Font_Utf8(const char** ppText);

/**
 * @brief One glyph at the pen and the line's top. Coverage is a 0..15 nibble: on a background
 *        the caller knows to be one colour, `onBlack` makes it sixteen ready colours; anywhere
 *        else it is blended with what is under it.
 * @param alpha 0..255, so a character can come up gradually; 0 draws nothing
 * @param onBlack the target holds one colour and stays that colour behind the glyph
 * @return RET_STATE_ERR_PARAM for a format other than RGB565, otherwise SUCCESS
 */
RET_STATE_t WeUi_Gfx_Font_Draw(const WeUi_Gfx_Font_t* pcFont,
							   const WeUi_Gfx_FontGlyph_t* pcGlyph,
							   const WeUi_Gfx_Target_t* pcTarget, s16 x, s16 y,
							   WeUi_Gfx_Color_t colour, u8 alpha, bool onBlack);

/**
 * @brief The same glyph turned about a point of the panel, sampled with bilinear weights: the
 *        text follows the character's tilt. A glyph at an angle covers a bigger box, so the
 *        cost is about its box's growth - a quarter more at 45 degrees.
 * @param cos,sin the angle's cosine and sine, taken once for the whole line
 * @param cx,cy the point it turns about
 */
RET_STATE_t WeUi_Gfx_Font_DrawTurned(const WeUi_Gfx_Font_t* pcFont,
									 const WeUi_Gfx_FontGlyph_t* pcGlyph,
									 const WeUi_Gfx_Target_t* pcTarget, float x, float y,
									 WeUi_Gfx_Color_t colour, u8 alpha, float cx, float cy,
									 float cos, float sin);

/** @brief The coverage of one pixel of a glyph, 0..15; 0 outside its box */
u8 WeUi_Gfx_Font_Level(const WeUi_Gfx_Font_t* pcFont, const WeUi_Gfx_FontGlyph_t* pcGlyph, s16 x,
					   s16 y);

/** @brief True for CJK ideographs and kana where a line may break without a space */
bool WeUi_Gfx_Font_IsCjk(u32 code);

#ifndef WEUI_GFX_FONT_TEXT_GLYPHS_MAX
#define WEUI_GFX_FONT_TEXT_GLYPHS_MAX 1024
#endif

/** @brief One row's slide when a tall reply scrolls: long enough to read as a move, short
 *         enough that the next row is already in place when its first word has come up */
#ifndef WEUI_GFX_FONT_TEXT_SCROLL_US
#define WEUI_GFX_FONT_TEXT_SCROLL_US 200000u
#endif

/** @brief Rows above the centre fade out over this many line steps */
#ifndef WEUI_GFX_FONT_TEXT_FADE_ROWS
#define WEUI_GFX_FONT_TEXT_FADE_ROWS 3u
#endif

typedef enum {
	WEUI_GFX_FONT_TEXT_SHAPE_RECT = 0,
	WEUI_GFX_FONT_TEXT_SHAPE_CIRCLE,
} WEUI_GFX_FONT_TEXT_SHAPE_t;

typedef enum {
	WEUI_GFX_FONT_TEXT_PACE_HOLD = 0,
	WEUI_GFX_FONT_TEXT_PACE_SPEECH,
	WEUI_GFX_FONT_TEXT_PACE_HURRY,
} WEUI_GFX_FONT_TEXT_PACE_t;

typedef struct {
	const WeUi_Gfx_Font_t* pcTitleFont;
	const WeUi_Gfx_Font_t* pcBodyFont;
	WEUI_GFX_FONT_TEXT_SHAPE_t Shape;
	s16 Width;
	s16 Height;
	s16 Margin;
	s16 LineGap;
	s16 TopMin;
	u64 StepUs;
	u64 FadeUs;
	u64 HoldUs;
	u8 RisePx;
	bool WordReveal;
	bool Scroll;  /**< the caller asks for one column and a row at a time: the first row is at
				   *   the centre and the rows above fade. A reply that fits is laid out this
				   *   way too; WeUi_Gfx_FontText_Fits() helps choose the chord layout instead */
	u32 ScrollUs; /**< one row's slide; 0 for WEUI_GFX_FONT_TEXT_SCROLL_US */
} WeUi_Gfx_FontTextBox_t;

typedef struct {
	u32 Code;
	s16 X, Y;
	u16 Start;
	u8 InWord;
} WeUi_Gfx_FontTextGlyph_t;

typedef struct {
	WeUi_Gfx_FontTextBox_t Box;
	WeUi_Gfx_FontTextGlyph_t Glyphs[WEUI_GFX_FONT_TEXT_GLYPHS_MAX];
	u16 GlyphNum;
	u16 TitleNum;
	u64 ClockUs;
	u64 WallUs;
	u64 LastTickUs;
	u64 SpanUs;
	u64 DoneUs;
	u64 DoneWallUs;
	u64 HoldWallUs; /**< the last Stay(): the sound the text goes with was still going then */
	u64 TargetUs;	/**< the reveal finishes after this, 0 to keep its own pace */
	s16 Scroll;		/**< pixels the block has slid up; 0 for a reply that fits */
	s16 ScrollMax;	/**< the slide that brings the last row to the centre */
	bool Scrolling; /**< this reply is laid out as one column and slides by a row at a time */
	bool Truncated; /**< the body did not fit the glyph buffer; the tail was not laid out */
	bool Active;
} WeUi_Gfx_FontText_t;

/** @brief Lay out a title and body inside the box and reset the reveal clock */
bool WeUi_Gfx_FontText_Show(WeUi_Gfx_FontText_t* pText, const WeUi_Gfx_FontTextBox_t* pcBox,
							const char* pcTitle, const char* pcBody, u64 nowUs);

/**
 * @brief True when the body fits the box's chord layout without sliding. The caller chooses
 *        between that layout and Scroll; this only measures, it does not choose
 */
bool WeUi_Gfx_FontText_Fits(const WeUi_Gfx_FontTextBox_t* pcBox, const char* pcBody);

void WeUi_Gfx_FontText_Hide(WeUi_Gfx_FontText_t* pText);
bool WeUi_Gfx_FontText_Active(const WeUi_Gfx_FontText_t* pcText);
bool WeUi_Gfx_FontText_Visible(const WeUi_Gfx_FontText_t* pcText);
bool WeUi_Gfx_FontText_Expired(const WeUi_Gfx_FontText_t* pcText);

/** @brief Advance the reveal and outro clocks */
void WeUi_Gfx_FontText_Tick(WeUi_Gfx_FontText_t* pText, WEUI_GFX_FONT_TEXT_PACE_t pace, u64 nowUs);

/**
 * @brief Pace the reveal to a known sound: the last word settles after spanUs, not after the
 *        block's own 62 ms a character. The row slides keep their 200 ms on the wall clock.
 *        Call after Show(), once the sound's length is known; 0 returns to the own pace
 */
void WeUi_Gfx_FontText_SetSpan(WeUi_Gfx_FontText_t* pText, u64 spanUs);

/**
 * @brief Keep the block up: what it goes with - the voice reading the same words - is still
 *        going. The hold that ends the block starts at the last call of this rather than at the
 *        end of the reveal, so a reply does not leave before the sound does
 */
void WeUi_Gfx_FontText_Stay(WeUi_Gfx_FontText_t* pText, u64 nowUs);

/** @brief 0..1 share of how much the background scene should dim behind the text */
float WeUi_Gfx_FontText_DimShare(const WeUi_Gfx_FontText_t* pcText);

/** @brief Compute the current draw state of glyph idx; false if not yet revealed or invisible */
bool WeUi_Gfx_FontText_GlyphAt(const WeUi_Gfx_FontText_t* pcText, u16 idx, WeUi_Gfx_Color_t bodyCol,
							   WeUi_Gfx_Color_t activeCol, const WeUi_Gfx_Font_t** ppcFont,
							   const WeUi_Gfx_FontGlyph_t** ppcGlyph, s16* pX, s16* pY,
							   WeUi_Gfx_Color_t* pCol, u8* pAlpha);

/** @brief Draw the revealed glyphs directly to a target buffer */
void WeUi_Gfx_FontText_Draw(const WeUi_Gfx_FontText_t* pcText, const WeUi_Gfx_Target_t* pcTarget,
							WeUi_Gfx_Color_t bodyCol, WeUi_Gfx_Color_t activeCol, bool onBlack);

#endif /* __WEUI_GFX_FONT_H */
