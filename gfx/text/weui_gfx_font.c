#include "weui_gfx_font.h"

#if WEUI_USE_COMPONENT__FONT

/* The pack is built little-endian and read in place: the masks are where the linker put them */
_Static_assert(sizeof(WeUi_Gfx_Font_t) <= 64, "the font handle is meant to stay small");

static u32 WeUi_Gfx_Font_Green(WeUi_Gfx_Color_t colour) {
#if defined(WEUI_LIB_COLOR_SCHEME__RGB)
	return colour.G;
#else
	return colour.R;
#endif /* defined(WEUI_LIB_COLOR_SCHEME__RGB) */
}

static u32 WeUi_Gfx_Font_Blue(WeUi_Gfx_Color_t colour) {
#if defined(WEUI_LIB_COLOR_SCHEME__RGB)
	return colour.B;
#else
	return colour.R;
#endif /* defined(WEUI_LIB_COLOR_SCHEME__RGB) */
}

/* A colour dimmed by a share: on one known background this is the whole blend, done once */
static u16 WeUi_Gfx_Font_Shade(WeUi_Gfx_Color_t colour, u8 share) {
	const u32 red	= (u32)colour.R * share / 255u * 31u / 255u;
	const u32 green = WeUi_Gfx_Font_Green(colour) * share / 255u * 63u / 255u;
	const u32 blue	= WeUi_Gfx_Font_Blue(colour) * share / 255u * 31u / 255u;
	return (u16)((red << 11) | (green << 5) | blue);
}

static u16 WeUi_Gfx_Font_Blend(u16 under, WeUi_Gfx_Color_t colour, u8 share) {
	const u32 rest = 255u - share;
	const u32 red =
		(((u32)(under >> 11) & 0x1Fu) * 255u / 31u * rest + (u32)colour.R * share) / 255u;
	const u32 green =
		(((u32)(under >> 5) & 0x3Fu) * 255u / 63u * rest + WeUi_Gfx_Font_Green(colour) * share) /
		255u;
	const u32 blue =
		(((u32)under & 0x1Fu) * 255u / 31u * rest + WeUi_Gfx_Font_Blue(colour) * share) / 255u;
	return (u16)(((red * 31u / 255u) << 11) | ((green * 63u / 255u) << 5) | (blue * 31u / 255u));
}

/* The panel takes a pixel high byte first: the value is kept in host order here */
static inline u16 WeUi_Gfx_Font_Read(const WeUi_Gfx_Target_t* pcTarget, u16 stored) {
	return pcTarget->Format == WEUI_GFX_TARGET_RGB565_BE ? (u16)((stored >> 8) | (stored << 8))
														 : stored;
}

static inline u16 WeUi_Gfx_Font_Store(const WeUi_Gfx_Target_t* pcTarget, u16 value) {
	return pcTarget->Format == WEUI_GFX_TARGET_RGB565_BE ? (u16)((value >> 8) | (value << 8))
														 : value;
}

RET_STATE_t WeUi_Gfx_Font_Load(WeUi_Gfx_Font_t* pFont, const void* pPack, size_t size) {
	if (pFont == NULL || pPack == NULL || size < sizeof(WeUi_Gfx_Font_Head_t))
		return RET_STATE_ERR_PARAM;

	const WeUi_Gfx_Font_Head_t* pcHead = pPack;
	if (memcmp(pcHead->Magic, "WFNT", 4) != 0 || pcHead->Version != WEUI_GFX_FONT_VERSION ||
		pcHead->Glyphs == 0 || pcHead->Line == 0)
		return RET_STATE_ERR_PARAM;

	const size_t records = (size_t)pcHead->Glyphs * sizeof(WeUi_Gfx_FontGlyph_t);
	const size_t wanted =
		sizeof(WeUi_Gfx_Font_Head_t) + records + pcHead->BitsSize + pcHead->ExtSize;
	if (wanted != size)
		return RET_STATE_ERR_PARAM;

	pFont->pcGlyphs = (const WeUi_Gfx_FontGlyph_t*)((const u8*)pPack + sizeof(*pcHead));
	pFont->pBits	= (const u8*)pFont->pcGlyphs + records;
	pFont->pExt		= pFont->pBits + pcHead->BitsSize;
	pFont->Glyphs	= pcHead->Glyphs;
	pFont->Line		= pcHead->Line;
	pFont->Ascent	= pcHead->Ascent;
	pFont->Scale	= 1;
	return RET_STATE_SUCCESS;
}

const WeUi_Gfx_FontGlyph_t* WeUi_Gfx_Font_Glyph(const WeUi_Gfx_Font_t* pcFont, u32 code) {
	if (pcFont == NULL || pcFont->Glyphs == 0)
		return NULL;

	u16 low = 0, high = (u16)(pcFont->Glyphs - 1);
	while (low <= high) {
		const u16 middle = (u16)((low + high) / 2u);
		const u32 at	 = pcFont->pcGlyphs[middle].Code;
		if (at == code)
			return &pcFont->pcGlyphs[middle];
		if (at < code)
			low = (u16)(middle + 1);
		else if (middle == 0)
			break;
		else
			high = (u16)(middle - 1);
	}
	return NULL;
}

void WeUi_Gfx_Font_SetScale(WeUi_Gfx_Font_t* pFont, u8 scale) {
	if (pFont == NULL || scale == 0 || scale == pFont->Scale)
		return;
	pFont->Line *= scale;
	pFont->Ascent *= scale;
	pFont->Scale = scale;
}

u16 WeUi_Gfx_Font_Advance(const WeUi_Gfx_Font_t* pcFont, u32 code) {
	const WeUi_Gfx_FontGlyph_t* pcGlyph = WeUi_Gfx_Font_Glyph(pcFont, code);
	return pcGlyph ? (u16)(pcGlyph->Adv * (pcFont ? pcFont->Scale : 1)) : 0;
}

u32 WeUi_Gfx_Font_Utf8(const char** ppText) {
	const u8* pcAt = (const u8*)*ppText;
	const u8 lead  = pcAt[0];
	u32 length	   = 1;
	u32 code	   = lead;

	if (lead >= 0xF0) {
		length = 4;
		code   = lead & 0x07u;
	} else if (lead >= 0xE0) {
		length = 3;
		code   = lead & 0x0Fu;
	} else if (lead >= 0xC0) {
		length = 2;
		code   = lead & 0x1Fu;
	} else if (lead >= 0x80) {
		/* A continuation byte where a lead belongs: one replacement mark, then read on */
		*ppText += 1;
		return 0xFFFDu;
	}

	for (u32 i = 1; i < length; i++) {
		if ((pcAt[i] & 0xC0u) != 0x80u) {
			*ppText += i;
			return 0xFFFDu;
		}
		code = (code << 6) | (pcAt[i] & 0x3Fu);
	}

	*ppText += length;
	return code;
}

u8 WeUi_Gfx_Font_Level(const WeUi_Gfx_Font_t* pcFont, const WeUi_Gfx_FontGlyph_t* pcGlyph, s16 x,
					   s16 y) {
	if (x < 0 || y < 0 || x >= pcGlyph->W || y >= pcGlyph->H)
		return 0;

	const u32 at	= (u32)y * (u32)pcGlyph->W + (u32)x;
	const u8 packed = pcFont->pBits[pcGlyph->BitsAt + at / 2u];
	return (at % 2u) == 0 ? (packed >> 4) : (packed & 0x0Fu);
}

/* The mask a growth of Scale: each panel pixel asks where in the mask it came from */
static RET_STATE_t WeUi_Gfx_Font_DrawGrown(const WeUi_Gfx_Font_t* pcFont,
										   const WeUi_Gfx_FontGlyph_t* pcGlyph,
										   const WeUi_Gfx_Target_t* pcTarget, s16 x, s16 y,
										   WeUi_Gfx_Color_t colour, u8 alpha, u8 scale) {
	const WeUi_Gfx_ClipRect_t* pcRect = &pcTarget->Rect;
	const s16 left					  = (s16)(x + pcGlyph->Ox * scale);
	const s16 top					  = (s16)(y + pcGlyph->Oy * scale);
	const s16 from					  = GET_MAX(left, pcRect->X0);
	const s16 to					  = GET_MIN((s16)(left + pcGlyph->W * scale), pcRect->X1);
	const s16 up					  = GET_MAX(top, pcRect->Y0);
	const s16 down					  = GET_MIN((s16)(top + pcGlyph->H * scale), pcRect->Y1);

	for (s16 py = up; py < down; py++) {
		u16* pPixel =
			pcTarget->pBuf + (u32)(py - pcRect->Y0) * pcTarget->Stride + (u32)(from - pcRect->X0);
		for (s16 px = from; px < to; px++, pPixel++) {
			/* The block stays a block: the mask's own levels are what softens the edge */
			const u8 level = WeUi_Gfx_Font_Level(pcFont, pcGlyph, (s16)((px - left) / scale),
												 (s16)((py - top) / scale));
			if (level == 0)
				continue;
			const u8 share = (u8)((u32)level * alpha / 15u);
			*pPixel		   = WeUi_Gfx_Font_Store(
				pcTarget,
				WeUi_Gfx_Font_Blend(WeUi_Gfx_Font_Read(pcTarget, *pPixel), colour, share));
		}
	}
	return RET_STATE_SUCCESS;
}

RET_STATE_t WeUi_Gfx_Font_Draw(const WeUi_Gfx_Font_t* pcFont, const WeUi_Gfx_FontGlyph_t* pcGlyph,
							   const WeUi_Gfx_Target_t* pcTarget, s16 x, s16 y,
							   WeUi_Gfx_Color_t colour, u8 alpha, bool onBlack) {
	if (pcFont == NULL || pcGlyph == NULL || pcTarget == NULL || pcTarget->pBuf == NULL ||
		(pcTarget->Format != WEUI_GFX_TARGET_RGB565 &&
		 pcTarget->Format != WEUI_GFX_TARGET_RGB565_BE) ||
		alpha == 0 || pcGlyph->W <= 0 || pcGlyph->H <= 0)
		return RET_STATE_ERR_PARAM;

	if (pcFont->Scale > 1)
		return WeUi_Gfx_Font_DrawGrown(pcFont, pcGlyph, pcTarget, x, y, colour, alpha,
									   pcFont->Scale);

	const WeUi_Gfx_ClipRect_t* pcRect = &pcTarget->Rect;
	const s16 left					  = (s16)(x + pcGlyph->Ox);
	const s16 top					  = (s16)(y + pcGlyph->Oy);

	/* Sixteen ready colours: over black, or a plate, a pixel is a lookup and a store, with no
	 * blending at all. Over a picture 32 bits carry the three channels, so the blend needs no
	 * division either */
	u16 shades[16];
	for (u32 level = 0; level < 16; level++)
		shades[level] = WeUi_Gfx_Font_Shade(colour, (u8)(level * alpha / 15u));

	const u32 fg   = ((u32)colour.R >> 3) << 11 | (WeUi_Gfx_Font_Green(colour) >> 2) << 5 |
					 (WeUi_Gfx_Font_Blue(colour) >> 3);
	const u32 fg32 = (fg | (fg << 16)) & 0x07E0F81Fu;

	for (s16 row = 0; row < pcGlyph->H; row++) {
		const s16 py = (s16)(top + row);
		if (py < pcRect->Y0 || py >= pcRect->Y1)
			continue;

		const u8* pcRow = &pcFont->pExt[pcGlyph->ExtAt + (u32)row * 2u];
		if (pcRow[0] > pcRow[1])
			continue;

		const s16 from = GET_MAX((s16)(left + pcRow[0]), pcRect->X0);
		const s16 to   = GET_MIN((s16)(left + pcRow[1] + 1), pcRect->X1);
		if (from >= to)
			continue;

		/* The rows are one continuous stream of nibbles: no byte padding between them */
		const u8* pcBits = &pcFont->pBits[pcGlyph->BitsAt];
		u16* pPixel =
			pcTarget->pBuf + (u32)(py - pcRect->Y0) * pcTarget->Stride + (u32)(from - pcRect->X0);
		for (s16 px = from; px < to; px++, pPixel++) {
			const u32 at	= (u32)row * (u32)pcGlyph->W + (u32)(px - left);
			const u8 packed = pcBits[at >> 1];
			const u8 level	= (at & 1u) ? (packed & 0x0Fu) : (packed >> 4);
			if (level == 0)
				continue;

			if (onBlack || *pPixel == 0 || (level == 15 && alpha == 255)) {
				*pPixel = WeUi_Gfx_Font_Store(pcTarget, shades[level]);
				continue;
			}

			const u32 a4 = ((u32)(level + (level >> 3)) * ((u32)alpha + 1u) + 128u) >> 8;
			if (a4 == 0)
				continue;
			if (a4 >= 16u) {
				*pPixel = WeUi_Gfx_Font_Store(pcTarget, shades[15]);
				continue;
			}
			u32 d	= WeUi_Gfx_Font_Read(pcTarget, *pPixel);
			d		= (d | (d << 16)) & 0x07E0F81Fu;
			d		= ((d * (16u - a4) + fg32 * a4 + 0x01004008u) >> 4) & 0x07E0F81Fu;
			*pPixel = WeUi_Gfx_Font_Store(pcTarget, (u16)(d | (d >> 16)));
		}
	}
	return RET_STATE_SUCCESS;
}

/* A turned glyph: every pixel of its turned box asks the mask where it came from, bilinearly */
RET_STATE_t WeUi_Gfx_Font_DrawTurned(const WeUi_Gfx_Font_t* pcFont,
									 const WeUi_Gfx_FontGlyph_t* pcGlyph,
									 const WeUi_Gfx_Target_t* pcTarget, float x, float y,
									 WeUi_Gfx_Color_t colour, u8 alpha, float cx, float cy,
									 float cos, float sin) {
	if (pcFont == NULL || pcGlyph == NULL || pcTarget == NULL || pcTarget->pBuf == NULL ||
		(pcTarget->Format != WEUI_GFX_TARGET_RGB565 &&
		 pcTarget->Format != WEUI_GFX_TARGET_RGB565_BE) ||
		alpha == 0 || pcGlyph->W <= 0 || pcGlyph->H <= 0)
		return RET_STATE_ERR_PARAM;

	const float scale = (float)(pcFont->Scale ? pcFont->Scale : 1);
	const float left  = x + (float)pcGlyph->Ox * scale;
	const float top	  = y + (float)pcGlyph->Oy * scale;
	const float w = (float)pcGlyph->W * scale, h = (float)pcGlyph->H * scale;

	/* The turned box: the four corners about the centre, the box round them */
	float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
	const float cx4[4] = {left, left + w, left + w, left};
	const float cy4[4] = {top, top, top + h, top + h};
	for (u32 i = 0; i < 4; i++) {
		const float dx = cx4[i] - cx, dy = cy4[i] - cy;
		const float rx = cx + dx * cos - dy * sin, ry = cy + dx * sin + dy * cos;
		x0 = GET_MIN(x0, rx), x1 = GET_MAX(x1, rx);
		y0 = GET_MIN(y0, ry), y1 = GET_MAX(y1, ry);
	}

	const WeUi_Gfx_ClipRect_t* pcRect = &pcTarget->Rect;
	const s16 from					  = (s16)GET_MAX((s16)(x0 - 1), pcRect->X0);
	const s16 to					  = (s16)GET_MIN((s16)(x1 + 2), pcRect->X1);
	const s16 up					  = (s16)GET_MAX((s16)(y0 - 1), pcRect->Y0);
	const s16 down					  = (s16)GET_MIN((s16)(y1 + 2), pcRect->Y1);

	for (s16 py = up; py < down; py++) {
		u16* pPixel =
			pcTarget->pBuf + (u32)(py - pcRect->Y0) * pcTarget->Stride + (u32)(from - pcRect->X0);
		for (s16 px = from; px < to; px++, pPixel++) {
			/* Back to the glyph's own frame: about the centre the other way */
			const float dx = (float)px + 0.5f - cx, dy = (float)py + 0.5f - cy;
			const float sx = (cx + dx * cos + dy * sin - left) / scale;
			const float sy = (cy - dx * sin + dy * cos - top) / scale;
			if (sx < -1.0f || sy < -1.0f || sx > (float)pcGlyph->W || sy > (float)pcGlyph->H)
				continue;

			/* A turned glyph is resampled, not picked: the nearest mask pixel alone would
			 * give a letter its stair-steps back at every angle but a right one */
			const float fx = sx - 0.5f, fy = sy - 0.5f;
			const s16 ix = (s16)floorf(fx), iy = (s16)floorf(fy);
			const float tx = fx - (float)ix, ty = fy - (float)iy;
			const float a = (float)WeUi_Gfx_Font_Level(pcFont, pcGlyph, ix, iy);
			const float b = (float)WeUi_Gfx_Font_Level(pcFont, pcGlyph, (s16)(ix + 1), iy);
			const float c = (float)WeUi_Gfx_Font_Level(pcFont, pcGlyph, ix, (s16)(iy + 1));
			const float d =
				(float)WeUi_Gfx_Font_Level(pcFont, pcGlyph, (s16)(ix + 1), (s16)(iy + 1));
			const float top	   = a + (b - a) * tx;
			const float bottom = c + (d - c) * tx;
			const u8 level	   = (u8)(top + (bottom - top) * ty + 0.5f);
			if (level == 0)
				continue;
			const u8 share = (u8)((u32)level * alpha / 15u);
			*pPixel		   = WeUi_Gfx_Font_Store(
				pcTarget,
				WeUi_Gfx_Font_Blend(WeUi_Gfx_Font_Read(pcTarget, *pPixel), colour, share));
		}
	}
	return RET_STATE_SUCCESS;
}

/* The caller decides when the reveal is in a hurry; twice the normal pace is the library's
 * default, calmer than the four times it was before */
#define WEUI_GFX_FONT_TEXT_HURRY_MUL 2u
#define WEUI_GFX_FONT_TEXT_INTRO_US	 240000u
#define WEUI_GFX_FONT_TEXT_OUTRO_US	 280000u

bool WeUi_Gfx_Font_IsCjk(u32 code) {
	return (code >= 0x3040u && code <= 0x30FFu) || (code >= 0x4E00u && code <= 0x9FFFu) ||
		   (code >= 0xAC00u && code <= 0xD7AFu);
}

static s16 WeUi_Gfx_FontText_SpanWidth(const WeUi_Gfx_FontTextBox_t* pcBox, s16 y, u16 line) {
	if (pcBox->Shape != WEUI_GFX_FONT_TEXT_SHAPE_CIRCLE)
		return (s16)GET_MAX(16, pcBox->Width - 2 * pcBox->Margin);

	const float radius = (float)pcBox->Width / 2.0f;
	const float dy	   = (float)y + (float)line / 2.0f - radius;
	const float inside = GET_MAX(0.0f, radius * radius - dy * dy);
	const float half   = sqrtf(inside);
	return (s16)GET_MAX(16.0f, 2.0f * half - 2.0f * (float)pcBox->Margin);
}

/* A sliding block is wrapped once to the central column: a line keeps its breaks and its X
 * wherever the slide takes it, so the row above the centre is as wide as the row at it */
static s16 WeUi_Gfx_FontText_ColumnWidth(const WeUi_Gfx_FontTextBox_t* pcBox) {
	return (s16)GET_MAX(16, pcBox->Width - 2 * pcBox->Margin);
}

static u16 WeUi_Gfx_FontText_LineWidth(const WeUi_Gfx_Font_t* pcFont, const char* pcText,
									   const char* pcEnd) {
	u16 width		 = 0;
	const char* pcAt = pcText;
	while (pcAt < pcEnd) {
		const u32 code = WeUi_Gfx_Font_Utf8(&pcAt);
		width		   = (u16)(width + WeUi_Gfx_Font_Advance(pcFont, code));
	}
	return width;
}

static const char* WeUi_Gfx_FontText_LineEnd(const WeUi_Gfx_Font_t* pcFont, const char* pcText,
											 s16 width, const char** ppNext) {
	const char* pcAt		 = pcText;
	const char* pcBreak		 = NULL;
	const char* pcAfterSpace = NULL;
	u16 pen					 = 0;
	bool any				 = false;

	while (*pcAt) {
		const char* pcChar = pcAt;
		const u32 code	   = WeUi_Gfx_Font_Utf8(&pcAt);
		if (code == '\n') {
			pcBreak		 = pcChar;
			pcAfterSpace = pcAt;
			break;
		}
		if (pcChar == pcText && (code == ' ' || code == 0xA0u)) {
			pcText = pcAt;
			continue;
		}

		const u16 adv = WeUi_Gfx_Font_Advance(pcFont, code);
		if (any && pen + adv > (u16)width) {
			const char* pcCut = pcBreak ? pcBreak : pcChar;
			const char* pcGo  = pcAfterSpace ? pcAfterSpace : pcChar;
			while (*pcGo == ' ')
				pcGo++;
			if (ppNext)
				*ppNext = pcGo;
			return pcCut;
		}

		pen = (u16)(pen + adv);
		any = true;
		if (code == ' ' && adv) {
			pcBreak		 = pcChar;
			pcAfterSpace = pcAt;
		} else if (WeUi_Gfx_Font_IsCjk(code)) {
			pcBreak		 = pcAt;
			pcAfterSpace = pcAt;
		}
	}

	if (ppNext)
		*ppNext = pcAt;
	return pcAt;
}

static u16 WeUi_Gfx_FontText_CountLines(const WeUi_Gfx_FontTextBox_t* pcBox,
										const WeUi_Gfx_Font_t* pcFont, const char* pcText, s16 top,
										bool column) {
	u16 lines		 = 0;
	const char* pcAt = pcText;
	while (*pcAt) {
		const char* pcNext = NULL;
		const s16 y		   = (s16)(top + lines * (pcFont->Line + pcBox->LineGap));
		const s16 width	   = column ? WeUi_Gfx_FontText_ColumnWidth(pcBox)
									: WeUi_Gfx_FontText_SpanWidth(pcBox, y, pcFont->Line);
		const char* pcEnd  = WeUi_Gfx_FontText_LineEnd(pcFont, pcAt, width, &pcNext);
		if (pcEnd == pcAt)
			break;
		pcAt = pcNext;
		lines++;
		if (lines == WEUI_GFX_FONT_TEXT_GLYPHS_MAX)
			break;
	}
	return lines ? lines : 1;
}

static s16 WeUi_Gfx_FontText_BodyTop(const WeUi_Gfx_FontTextBox_t* pcBox,
									 const WeUi_Gfx_Font_t* pcFont, const char* pcText) {
	s16 top = pcBox->TopMin;
	for (u32 round = 0; round < 3; round++) {
		const u16 lines = WeUi_Gfx_FontText_CountLines(pcBox, pcFont, pcText, top, false);
		const s16 block = (s16)(lines * pcFont->Line + (lines - 1) * pcBox->LineGap);
		s16 next		= (s16)((pcBox->Height - block) / 2);
		next			= GET_MAX(next, pcBox->TopMin);
		if (next - top < 2 && top - next < 2)
			break;
		top = next;
	}
	return top;
}

bool WeUi_Gfx_FontText_Fits(const WeUi_Gfx_FontTextBox_t* pcBox, const char* pcBody) {
	if (pcBox == NULL || pcBox->pcBodyFont == NULL || pcBody == NULL || pcBody[0] == '\0')
		return false;

	const s16 top	= WeUi_Gfx_FontText_BodyTop(pcBox, pcBox->pcBodyFont, pcBody);
	const u16 lines = WeUi_Gfx_FontText_CountLines(pcBox, pcBox->pcBodyFont, pcBody, top, false);
	const s16 block = (s16)(lines * pcBox->pcBodyFont->Line + (lines - 1) * pcBox->LineGap);
	const s16 room	= (s16)(pcBox->Height - 2 * pcBox->TopMin);
	return block <= room;
}

static u16 WeUi_Gfx_FontText_PlaceLine(WeUi_Gfx_FontText_t* pText, const WeUi_Gfx_Font_t* pcFont,
									   const char* pcLine, const char* pcEnd, s16 y, u16 at,
									   bool* pCut) {
	const u16 width	 = WeUi_Gfx_FontText_LineWidth(pcFont, pcLine, pcEnd);
	float pen		 = (float)(pText->Box.Width - width) / 2.0f;
	const char* pcAt = pcLine;
	u16 word		 = at;
	u8 inWord		 = 0;
	bool inside		 = false;

	while (pcAt < pcEnd && at < WEUI_GFX_FONT_TEXT_GLYPHS_MAX) {
		const u32 code		   = WeUi_Gfx_Font_Utf8(&pcAt);
		pText->Glyphs[at].Code = code;
		pText->Glyphs[at].X	   = (s16)lroundf(pen);
		pText->Glyphs[at].Y	   = y;

		if (code == ' ') {
			inside = false;
			inWord = 0;
		} else if (!inside || WeUi_Gfx_Font_IsCjk(code)) {
			word   = at;
			inside = true;
			inWord = 0;
		} else if (inWord < 12) {
			inWord++;
		}
		pText->Glyphs[at].Start	 = pText->Box.WordReveal ? word : at;
		pText->Glyphs[at].InWord = pText->Box.WordReveal ? inWord : 0;

		pen += WeUi_Gfx_Font_Advance(pcFont, code);
		at++;
	}
	if (pCut)
		*pCut = pcAt < pcEnd;
	return at;
}

bool WeUi_Gfx_FontText_Show(WeUi_Gfx_FontText_t* pText, const WeUi_Gfx_FontTextBox_t* pcBox,
							const char* pcTitle, const char* pcBody, u64 nowUs) {
	if (pText == NULL || pcBox == NULL || pcBox->pcBodyFont == NULL || pcBody == NULL ||
		pcBody[0] == '\0')
		return false;

	pText->Box		= *pcBox;
	pText->GlyphNum = 0;
	pText->Active	= false;

	const WeUi_Gfx_Font_t* pcBodyFont = pcBox->pcBodyFont;
	const WeUi_Gfx_Font_t* pcTitleFont =
		pcBox->pcTitleFont ? pcBox->pcTitleFont : pcBox->pcBodyFont;

	/* The caller chooses the layout: one column and a slide, or the chords of the rows. The
	 * library only measures with Fits(), it does not decide which one a reply should use */
	const bool scroll = pcBox->Scroll;
	const s16 bodyTop = scroll ? (s16)(pcBox->Height / 2 - pcBodyFont->Line / 2)
							   : WeUi_Gfx_FontText_BodyTop(pcBox, pcBodyFont, pcBody);

	const s16 lineStep = (s16)(pcBodyFont->Line + pcBox->LineGap);
	const s16 titleY   = (s16)(bodyTop - pcTitleFont->Line - pcBox->LineGap);
	u16 at			   = 0;

	if (pcTitle && pcTitle[0]) {
		const char* pcEnd = pcTitle + strlen(pcTitle);
		at = WeUi_Gfx_FontText_PlaceLine(pText, pcTitleFont, pcTitle, pcEnd, titleY, at, NULL);
	}
	pText->TitleNum = at;

	u16 lines		 = 0;
	bool truncated	 = false;
	const char* pcAt = pcBody;
	while (*pcAt && at < WEUI_GFX_FONT_TEXT_GLYPHS_MAX) {
		const char* pcNext = NULL;
		const s16 y		   = (s16)(bodyTop + lines * lineStep);
		const s16 width	   = scroll ? WeUi_Gfx_FontText_ColumnWidth(pcBox)
									: WeUi_Gfx_FontText_SpanWidth(pcBox, y, pcBodyFont->Line);
		const char* pcEnd  = WeUi_Gfx_FontText_LineEnd(pcBodyFont, pcAt, width, &pcNext);
		if (pcEnd == pcAt)
			break;

		bool cut = false;
		at		 = WeUi_Gfx_FontText_PlaceLine(pText, pcBodyFont, pcAt, pcEnd, y, at, &cut);
		lines++;
		if (cut) {
			truncated = true;
			break;
		}
		pcAt = pcNext;
	}

	if (at == pText->TitleNum)
		return false;

	u16 steps = 0;
	for (u16 i = 0; i < at; i++)
		steps = GET_MAX(steps, (u16)(pText->Glyphs[i].Start + 1));

	pText->GlyphNum	  = at;
	pText->ClockUs	  = 0;
	pText->WallUs	  = 0;
	pText->LastTickUs = nowUs;
	pText->SpanUs	  = (u64)steps * pcBox->StepUs;
	pText->DoneUs	  = pText->SpanUs + pcBox->FadeUs * 3u;
	pText->DoneWallUs = 0;
	pText->HoldWallUs = 0;
	pText->TargetUs	  = 0;
	pText->Scroll	  = 0;
	pText->ScrollMax  = scroll && lines > 0 ? (s16)((lines - 1) * lineStep) : 0;
	pText->Scrolling  = scroll;
	pText->Truncated  = truncated || *pcAt != '\0';
	pText->Active	  = true;
	return true;
}

void WeUi_Gfx_FontText_Hide(WeUi_Gfx_FontText_t* pText) {
	if (pText == NULL)
		return;
	pText->Active	= false;
	pText->GlyphNum = 0;
}

bool WeUi_Gfx_FontText_Active(const WeUi_Gfx_FontText_t* pcText) {
	return pcText != NULL && pcText->Active;
}

bool WeUi_Gfx_FontText_Visible(const WeUi_Gfx_FontText_t* pcText) {
	return pcText != NULL && pcText->Active && pcText->ClockUs > 0;
}

/* When the hold that ends the block starts: the later of the reveal's end and the last Stay(),
 * which is where the sound the text goes with stopped */
static u64 WeUi_Gfx_FontText_HoldAt(const WeUi_Gfx_FontText_t* pcText) {
	return GET_MAX(pcText->DoneWallUs, pcText->HoldWallUs);
}

bool WeUi_Gfx_FontText_Expired(const WeUi_Gfx_FontText_t* pcText) {
	if (pcText == NULL || !pcText->Active)
		return true;
	if (pcText->DoneWallUs == 0)
		return false;
	return pcText->LastTickUs > WeUi_Gfx_FontText_HoldAt(pcText) + pcText->Box.HoldUs;
}

void WeUi_Gfx_FontText_Stay(WeUi_Gfx_FontText_t* pText, u64 nowUs) {
	if (pText == NULL || !pText->Active)
		return;
	pText->HoldWallUs = nowUs;
}

/* When a glyph starts, on the reveal's clock: a word's letters share a start, a beat apart */
static u64 WeUi_Gfx_FontText_Started(const WeUi_Gfx_FontText_t* pcText,
									 const WeUi_Gfx_FontTextGlyph_t* pcGlyph) {
	const u64 stagger = pcText->Box.WordReveal ? pcText->Box.StepUs / 4u : 0;
	return (u64)pcGlyph->Start * pcText->Box.StepUs + (u64)pcGlyph->InWord * stagger;
}

/* The title is laid out first, so it is the glyphs before TitleNum that use its font */
static const WeUi_Gfx_Font_t* WeUi_Gfx_FontText_GlyphFont(const WeUi_Gfx_FontText_t* pcText,
														  u16 idx) {
	return idx < pcText->TitleNum && pcText->Box.pcTitleFont ? pcText->Box.pcTitleFont
															 : pcText->Box.pcBodyFont;
}

/* The slide is a function of the reveal's clock, not of the frames it was ticked on: a hold
 * keeps it still, a hurrying clock catches up, and a long frame lands where it belongs */
static s16 WeUi_Gfx_FontText_ScrollAt(const WeUi_Gfx_FontText_t* pcText) {
	if (!pcText->Scrolling || pcText->ScrollMax <= 0 || pcText->TitleNum >= pcText->GlyphNum)
		return 0;

	const u16 first = pcText->TitleNum;
	u16 row			= 0;
	u64 rowStart	= WeUi_Gfx_FontText_Started(pcText, &pcText->Glyphs[first]);
	s16 rowY		= pcText->Glyphs[first].Y;
	u64 nextStart	= 0;

	for (u16 i = (u16)(first + 1); i < pcText->GlyphNum; i++) {
		if (pcText->Glyphs[i].Y == rowY)
			continue;

		const u64 began = WeUi_Gfx_FontText_Started(pcText, &pcText->Glyphs[i]);
		if (began > pcText->ClockUs) {
			nextStart = began;
			break;
		}
		row++;
		rowStart = began;
		rowY	 = pcText->Glyphs[i].Y;
	}

	if (row == 0)
		return 0;

	/* A row that arrives before the one before it settles takes what is left: the block never
	 * has to run backwards to put the new row at the centre. The slide is a wall-clock beat, so
	 * a stretched reveal stretches its span on the reveal's own clock too */
	u64 slideUs = pcText->Box.ScrollUs ? pcText->Box.ScrollUs : WEUI_GFX_FONT_TEXT_SCROLL_US;
	if (pcText->TargetUs && pcText->DoneUs)
		slideUs = slideUs * pcText->TargetUs / pcText->DoneUs;
	if (nextStart > rowStart && nextStart - rowStart < slideUs)
		slideUs = nextStart - rowStart;
	if (slideUs == 0)
		slideUs = 1;

	const u64 age  = pcText->ClockUs > rowStart ? pcText->ClockUs - rowStart : 0;
	const float u  = age >= slideUs ? 1.0f : (float)age / (float)slideUs;
	const float k  = u * u * (3.0f - 2.0f * u);
	const s16 step = (s16)(pcText->Box.pcBodyFont->Line + pcText->Box.LineGap);
	s16 scroll	   = (s16)lroundf(((float)row - 1.0f + k) * (float)step);

	if (scroll > pcText->ScrollMax)
		scroll = pcText->ScrollMax;
	return scroll < 0 ? 0 : scroll;
}

void WeUi_Gfx_FontText_SetSpan(WeUi_Gfx_FontText_t* pText, u64 spanUs) {
	if (pText == NULL || !pText->Active)
		return;
	pText->TargetUs = spanUs;
}

void WeUi_Gfx_FontText_Tick(WeUi_Gfx_FontText_t* pText, WEUI_GFX_FONT_TEXT_PACE_t pace, u64 nowUs) {
	if (pText == NULL || !pText->Active)
		return;

	const u64 dt	  = nowUs > pText->LastTickUs ? nowUs - pText->LastTickUs : 0;
	pText->LastTickUs = nowUs;
	if (pace == WEUI_GFX_FONT_TEXT_PACE_HOLD)
		return;

	/* A known sound sets the pace: the own span is what the character rate gives, the target
	 * is how long the sound lasts, so the last word settles with the voice */
	u64 step = dt;
	if (pText->TargetUs && pText->DoneUs) {
		step = dt * pText->DoneUs / pText->TargetUs;
		if (step == 0 && dt != 0)
			step = 1;
	}

	pText->WallUs += dt;
	pText->ClockUs +=
		pace == WEUI_GFX_FONT_TEXT_PACE_HURRY ? step * WEUI_GFX_FONT_TEXT_HURRY_MUL : step;
	if (pText->ClockUs >= pText->DoneUs && pText->DoneWallUs == 0)
		pText->DoneWallUs = nowUs;
	if (pText->ClockUs > pText->DoneUs)
		pText->ClockUs = pText->DoneUs;

	pText->Scroll = WeUi_Gfx_FontText_ScrollAt(pText);
}

/* The whole block comes up and goes away on the wall clock: the words are revealed inside it,
 * and the same share dims the character behind it */
static float WeUi_Gfx_FontText_BlockShare(const WeUi_Gfx_FontText_t* pcText) {
	float inShare = 1.0f;
	if (pcText->WallUs < WEUI_GFX_FONT_TEXT_INTRO_US) {
		const float u = (float)pcText->WallUs / (float)WEUI_GFX_FONT_TEXT_INTRO_US;
		inShare		  = u * u * (3.0f - 2.0f * u);
	}

	float outShare = 1.0f;
	if (pcText->DoneWallUs != 0 && pcText->Box.HoldUs > WEUI_GFX_FONT_TEXT_OUTRO_US) {
		const u64 from	= WeUi_Gfx_FontText_HoldAt(pcText);
		const u64 held	= pcText->LastTickUs > from ? pcText->LastTickUs - from : 0;
		const u64 start = pcText->Box.HoldUs - WEUI_GFX_FONT_TEXT_OUTRO_US;
		if (held >= pcText->Box.HoldUs)
			outShare = 0.0f;
		else if (held > start) {
			const float u = (float)(pcText->Box.HoldUs - held) / (float)WEUI_GFX_FONT_TEXT_OUTRO_US;
			outShare	  = u * u * (3.0f - 2.0f * u);
		}
	}
	return inShare * outShare;
}

float WeUi_Gfx_FontText_DimShare(const WeUi_Gfx_FontText_t* pcText) {
	if (!WeUi_Gfx_FontText_Visible(pcText))
		return 0.0f;
	return WeUi_Gfx_FontText_BlockShare(pcText);
}

static WeUi_Gfx_Color_t WeUi_Gfx_FontText_MixCol(WeUi_Gfx_Color_t a, WeUi_Gfx_Color_t b,
												 u8 shareB) {
	const u32 inv		 = 255u - shareB;
	WeUi_Gfx_Color_t out = {
		.R = (u8)(((u32)a.R * inv + (u32)b.R * shareB) / 255u),
#if defined(WEUI_LIB_COLOR_SCHEME__RGB)
		.G = (u8)(((u32)a.G * inv + (u32)b.G * shareB) / 255u),
		.B = (u8)(((u32)a.B * inv + (u32)b.B * shareB) / 255u),
#endif /* defined(WEUI_LIB_COLOR_SCHEME__RGB) */
	};
	return out;
}

bool WeUi_Gfx_FontText_GlyphAt(const WeUi_Gfx_FontText_t* pcText, u16 idx, WeUi_Gfx_Color_t bodyCol,
							   WeUi_Gfx_Color_t activeCol, const WeUi_Gfx_Font_t** ppcFont,
							   const WeUi_Gfx_FontGlyph_t** ppcGlyph, s16* pX, s16* pY,
							   WeUi_Gfx_Color_t* pCol, u8* pAlpha) {
	if (pcText == NULL || !pcText->Active || idx >= pcText->GlyphNum)
		return false;

	const WeUi_Gfx_FontTextGlyph_t* pcG = &pcText->Glyphs[idx];
	const u64 started					= WeUi_Gfx_FontText_Started(pcText, pcG);
	if (pcText->ClockUs < started)
		return false;

	const WeUi_Gfx_Font_t* pcFont = WeUi_Gfx_FontText_GlyphFont(pcText, idx);

	/* The row's place above the centre is what dims it: every letter of the row takes the same
	 * share, whatever its own rise; rows past the fade zone are not put into the frame */
	u8 rowShare = 255;
	if (pcText->Scrolling) {
		const float step = (float)(pcText->Box.pcBodyFont->Line + pcText->Box.LineGap);
		const float middle =
			idx >= pcText->TitleNum
				? (float)pcText->Box.Height / 2.0f +
					  (float)(pcG->Y - pcText->Glyphs[pcText->TitleNum].Y) - (float)pcText->Scroll
				: (float)pcG->Y + (float)pcFont->Line / 2.0f - (float)pcText->Scroll;
		const float above = GET_MAX(0.0f, (float)pcText->Box.Height / 2.0f - middle);
		const float share = 1.0f - above / ((float)WEUI_GFX_FONT_TEXT_FADE_ROWS * step);
		if (share <= 0.0f)
			return false;
		rowShare = (u8)lroundf(GET_MIN(share, 1.0f) * 255.0f);
	}

	const WeUi_Gfx_FontGlyph_t* pcMask = WeUi_Gfx_Font_Glyph(pcFont, pcG->Code);
	if (pcMask == NULL || pcMask->W <= 0 || pcMask->H <= 0)
		return false;

	const u64 age	 = pcText->ClockUs - started;
	const u64 fadeUs = pcText->Box.FadeUs ? pcText->Box.FadeUs : 1;
	u8 alpha		 = 255;
	s16 dy			 = 0;
	if (age < fadeUs) {
		const u32 u	  = (u32)(age * 255u / fadeUs);
		alpha		  = (u8)(u * u * (765u - 2u * u) / (255u * 255u));
		const u32 inv = 255u - u;
		const u32 cub = inv * inv * inv / (255u * 255u);
		dy			  = (s16)(((u32)pcText->Box.RisePx * cub + 127u) / 255u);
	}

	WeUi_Gfx_Color_t col = bodyCol;
	const u64 glowSpan	 = fadeUs * 3u;
	if (age < fadeUs) {
		col = activeCol;
	} else if (age < glowSpan) {
		const u8 settle = (u8)((age - fadeUs) * 255u / (glowSpan - fadeUs));
		col				= WeUi_Gfx_FontText_MixCol(activeCol, bodyCol, settle);
	}

	if (pcText->DoneWallUs != 0 && pcText->Box.HoldUs > WEUI_GFX_FONT_TEXT_OUTRO_US) {
		const u64 from	= WeUi_Gfx_FontText_HoldAt(pcText);
		const u64 held	= pcText->LastTickUs > from ? pcText->LastTickUs - from : 0;
		const u64 start = pcText->Box.HoldUs - WEUI_GFX_FONT_TEXT_OUTRO_US;
		if (held >= pcText->Box.HoldUs)
			return false;
		if (held > start) {
			const u32 rem = (u32)((pcText->Box.HoldUs - held) * 255u / WEUI_GFX_FONT_TEXT_OUTRO_US);
			const u32 outA = rem * rem * (765u - 2u * rem) / (255u * 255u);
			alpha		   = (u8)((u32)alpha * outA / 255u);
			dy			   = (s16)(dy - (s16)((255u - outA) * 4u / 255u));
		}
	}

	const u8 blockShare = (u8)lroundf(WeUi_Gfx_FontText_BlockShare(pcText) * 255.0f);
	alpha				= (u8)(((u32)alpha * blockShare + 127u) / 255u);
	if (alpha == 0)
		return false;
	if (rowShare != 255) {
		alpha = (u8)(((u32)alpha * rowShare + 127u) / 255u);
		if (alpha == 0)
			return false;
	}

	*ppcFont  = pcFont;
	*ppcGlyph = pcMask;
	*pX		  = pcG->X;
	*pY		  = (s16)(pcG->Y + dy - (pcText->Scrolling ? pcText->Scroll : 0));
	*pCol	  = col;
	*pAlpha	  = alpha;
	return true;
}

void WeUi_Gfx_FontText_Draw(const WeUi_Gfx_FontText_t* pcText, const WeUi_Gfx_Target_t* pcTarget,
							WeUi_Gfx_Color_t bodyCol, WeUi_Gfx_Color_t activeCol, bool onBlack) {
	if (pcText == NULL || !pcText->Active || pcTarget == NULL)
		return;

	for (u16 i = 0; i < pcText->GlyphNum; i++) {
		const WeUi_Gfx_Font_t* pcFont	   = NULL;
		const WeUi_Gfx_FontGlyph_t* pcMask = NULL;
		s16 x = 0, y = 0;
		WeUi_Gfx_Color_t col;
		u8 alpha = 0;
		if (!WeUi_Gfx_FontText_GlyphAt(pcText, i, bodyCol, activeCol, &pcFont, &pcMask, &x, &y,
									   &col, &alpha))
			continue;

		(void)WeUi_Gfx_Font_Draw(pcFont, pcMask, pcTarget, x, y, col, alpha, onBlack);
	}
}

#endif /* WEUI_USE_COMPONENT__FONT */
