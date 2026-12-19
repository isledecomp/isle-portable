#include "mxdisplaysurface.h"

#include "mxbitmap.h"
#include "mxdebug.h"
#include "mxmain.h"
#include "mxmisc.h"
#include "mxpalette.h"
#include "mxutilities.h"
#include "mxvideomanager.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_log.h>
#include <assert.h>
#ifdef MINIWIN
#include "miniwin/windows.h"
#else
#include <windows.h>
#endif

DECOMP_SIZE_ASSERT(MxDisplaySurface, 0xac);

// GLOBAL: LEGO1 0x1010215c
MxU32 g_unk0x1010215c = 0;

// FUNCTION: LEGO1 0x100ba500
MxDisplaySurface::MxDisplaySurface()
{
	Init();
}

// FUNCTION: LEGO1 0x100ba5a0
MxDisplaySurface::~MxDisplaySurface()
{
	Destroy();
}

// FUNCTION: LEGO1 0x100ba610
void MxDisplaySurface::Init()
{
	m_ddSurface1 = NULL;
	m_ddSurface2 = NULL;
	m_ddClipper = NULL;
	m_16bitPal = NULL;
	m_32bitPal = NULL;
	m_initialized = FALSE;
	memset(&m_surfaceDesc, 0, sizeof(m_surfaceDesc));
}

// FUNCTION: LEGO1 0x100ba640
// FUNCTION: BETA10 0x1013f506
void MxDisplaySurface::ClearScreen()
{
	MxS32 i;
	MxS32 backBuffers;
	DDSURFACEDESC desc;

	if (m_videoParam.Flags().GetFlipSurfaces()) {
		backBuffers = m_videoParam.GetBackBuffers() + 1;
	}
	else {
		backBuffers = 2;
	}

	MxS32 width = m_videoParam.GetRect().GetWidth();
	MxS32 height = m_videoParam.GetRect().GetHeight();

	memset(&desc, 0, sizeof(desc));
	desc.dwSize = sizeof(desc);
	if (m_ddSurface2->GetSurfaceDesc(&desc) != DD_OK) {
		return;
	}

	DDBLTFX ddBltFx = {};
	ddBltFx.dwSize = sizeof(DDBLTFX);
	ddBltFx.dwFillColor = 0xFF000000;

	for (MxS32 i = 0; i < backBuffers; i++) {
		if (m_ddSurface2->Blt(NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &ddBltFx) == DDERR_SURFACELOST) {
			m_ddSurface2->Restore();
			m_ddSurface2->Blt(NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &ddBltFx);
		}

		if (m_videoParam.Flags().GetFlipSurfaces()) {
			m_ddSurface1->Flip(NULL, DDFLIP_WAIT);
		}
		else {
			DDBLTFX data;
			memset(&data, 0, sizeof(data));
			data.dwSize = sizeof(data);
			data.dwDDFX = DDBLTFX_NOTEARING;

			if (m_ddSurface1->Blt(NULL, m_ddSurface2, NULL, 0, &data) == DDERR_SURFACELOST) {
				m_ddSurface1->Restore();
				m_ddSurface1->Blt(NULL, m_ddSurface2, NULL, 0, &data);
			}
		}
	}
}

// FUNCTION: LEGO1 0x100ba750
// FUNCTION: BETA10 0x1013f6df
MxU8 MxDisplaySurface::CountTotalBitsSetTo1(MxU32 p_param)
{
	MxU8 count = 0;

	for (; p_param; p_param >>= 1) {
		count += ((MxU8) p_param & 1);
	}

	return count;
}

// FUNCTION: LEGO1 0x100ba770
// FUNCTION: BETA10 0x1013f724
MxU8 MxDisplaySurface::CountContiguousBitsSetTo1(MxU32 p_param)
{
	MxU8 count = 0;

	for (; (p_param & 1) == 0; p_param >>= 1) {
		count++;
	}

	return count;
}

// FUNCTION: LEGO1 0x100ba790
// FUNCTION: BETA10 0x1013f759
MxResult MxDisplaySurface::Init(
	MxVideoParam& p_videoParam,
	LPDIRECTDRAWSURFACE p_ddSurface1,
	LPDIRECTDRAWSURFACE p_ddSurface2,
	LPDIRECTDRAWCLIPPER p_ddClipper
)
{
	MxResult result = SUCCESS;

	m_videoParam = p_videoParam;
	m_ddSurface1 = p_ddSurface1;
	m_ddSurface2 = p_ddSurface2;
	m_ddClipper = p_ddClipper;
	m_initialized = FALSE;

	memset(&m_surfaceDesc, 0, sizeof(m_surfaceDesc));
	m_surfaceDesc.dwSize = sizeof(m_surfaceDesc);

	if (m_ddSurface2->GetSurfaceDesc(&m_surfaceDesc)) {
		result = FAILURE;
	}

	return result;
}

// FUNCTION: LEGO1 0x100ba7f0
// FUNCTION: BETA10 0x1013f7f1
MxResult MxDisplaySurface::Create(MxVideoParam& p_videoParam)
{
	MxResult result = FAILURE;
	DDSURFACEDESC ddsd;
	LPDIRECTDRAW lpDirectDraw = MVideoManager()->GetDirectDraw();
	HWND hWnd = MxOmni::GetInstance()->GetWindowHandle();

	m_initialized = TRUE;
	m_videoParam = p_videoParam;

	if (!m_videoParam.Flags().GetFullScreen()) {
		m_videoParam.Flags().SetFlipSurfaces(FALSE);
	}

	if (!m_videoParam.Flags().GetFlipSurfaces()) {
		m_videoParam.SetBackBuffers(1);
	}
	else {
		MxU32 backBuffers = m_videoParam.GetBackBuffers();

		if (backBuffers < 1) {
			m_videoParam.SetBackBuffers(1);
		}
		else if (backBuffers > 2) {
			m_videoParam.SetBackBuffers(2);
		}

		m_videoParam.Flags().SetBackBuffers(TRUE);
	}

	if (m_videoParam.Flags().GetFullScreen()) {
		MxS32 width = m_videoParam.GetRect().GetWidth();
		MxS32 height = m_videoParam.GetRect().GetHeight();

		if (lpDirectDraw->SetCooperativeLevel(hWnd, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN)) {
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DirectDraw::SetCooperativeLevel failed");
			goto done;
		}

		memset(&ddsd, 0, sizeof(ddsd));
		ddsd.dwSize = sizeof(ddsd);

		if (lpDirectDraw->GetDisplayMode(&ddsd)) {
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DirectDraw::GetDisplayMode failed");
			goto done;
		}

		MxS32 bitdepth = !m_videoParam.Flags().Get16Bit() ? 8 : ddsd.ddpfPixelFormat.dwRGBBitCount;

		if (ddsd.dwWidth != width || ddsd.dwHeight != height || ddsd.ddpfPixelFormat.dwRGBBitCount != bitdepth) {
			if (lpDirectDraw->SetDisplayMode(width, height, bitdepth)) {
				SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DirectDraw::SetDisplayMode failed");
				goto done;
			}
		}
	}

	if (m_videoParam.Flags().GetFlipSurfaces()) {
		memset(&ddsd, 0, sizeof(ddsd));
		ddsd.dwSize = sizeof(ddsd);
		ddsd.dwBackBufferCount = m_videoParam.GetBackBuffers();
		ddsd.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
		ddsd.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_3DDEVICE | DDSCAPS_COMPLEX;

		if (lpDirectDraw->CreateSurface(&ddsd, &m_ddSurface1, NULL)) {
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DirectDraw::CreateSurface failed");
			goto done;
		}

		ddsd.ddsCaps.dwCaps = DDSCAPS_BACKBUFFER;

		if (m_ddSurface1->GetAttachedSurface(&ddsd.ddsCaps, &m_ddSurface2)) {
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DirectDrawSurface::GetAttachedSurface failed");
			goto done;
		}
	}
	else {
		memset(&ddsd, 0, sizeof(ddsd));
		ddsd.dwSize = sizeof(ddsd);
		ddsd.dwFlags = DDSD_CAPS;
		ddsd.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;

		if (lpDirectDraw->CreateSurface(&ddsd, &m_ddSurface1, NULL)) {
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DirectDraw::CreateSurface failed");
			goto done;
		}

		memset(&ddsd, 0, sizeof(ddsd));
		ddsd.dwSize = sizeof(ddsd);
		ddsd.dwFlags = DDSD_HEIGHT | DDSD_WIDTH | DDSD_CAPS;
		ddsd.dwWidth = m_videoParam.GetRect().GetWidth();
		ddsd.dwHeight = m_videoParam.GetRect().GetHeight();
		ddsd.ddsCaps.dwCaps = DDSCAPS_3DDEVICE | DDSCAPS_OFFSCREENPLAIN;

		if (m_videoParam.Flags().GetBackBuffers()) {
			ddsd.ddsCaps.dwCaps |= DDSCAPS_VIDEOMEMORY;
		}
		else {
			ddsd.ddsCaps.dwCaps |= DDSCAPS_SYSTEMMEMORY;
		}

		if (lpDirectDraw->CreateSurface(&ddsd, &m_ddSurface2, NULL)) {
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DirectDraw::CreateSurface failed");
			goto done;
		}
	}

	memset(&m_surfaceDesc, 0, sizeof(m_surfaceDesc));
	m_surfaceDesc.dwSize = sizeof(m_surfaceDesc);

	if (!m_ddSurface2->GetSurfaceDesc(&m_surfaceDesc)) {
		if (!lpDirectDraw->CreateClipper(0, &m_ddClipper, NULL) && !m_ddClipper->SetHWnd(0, hWnd) &&
			!m_ddSurface1->SetClipper(m_ddClipper)) {
			result = SUCCESS;
		}
		else {
			SDL_LogError(
				SDL_LOG_CATEGORY_APPLICATION,
				"DirectDraw::CreateClipper or DirectDrawSurface::SetClipper failed"
			);
		}
	}

done:
	return result;
}

// FUNCTION: LEGO1 0x100baa90
// FUNCTION: BETA10 0x1013fd5c
void MxDisplaySurface::Destroy()
{
	if (m_initialized) {
		if (m_ddSurface2) {
			m_ddSurface2->Release();
		}

		if (m_ddSurface1) {
			m_ddSurface1->Release();
		}

		if (m_ddClipper) {
			m_ddClipper->Release();
		}
	}

	if (m_16bitPal) {
		delete[] m_16bitPal;
	}

	if (m_32bitPal) {
		delete[] m_32bitPal;
	}

	Init();
}

// FUNCTION: LEGO1 0x100baae0
// FUNCTION: BETA10 0x1013fe15
void MxDisplaySurface::SetPalette(MxPalette* p_palette)
{
#ifdef MINIWIN
	m_ddSurface1->SetPalette(p_palette->CreateNativePalette());
	m_ddSurface2->SetPalette(p_palette->CreateNativePalette());
#else
	if (m_surfaceDesc.ddpfPixelFormat.dwFlags & DDPF_PALETTEINDEXED8) {
		m_ddSurface1->SetPalette(p_palette->CreateNativePalette());
		m_ddSurface2->SetPalette(p_palette->CreateNativePalette());

		if (!m_videoParam.Flags().GetFullScreen()) {
			struct {
				WORD m_palVersion;
				WORD m_palNumEntries;
				PALETTEENTRY m_palPalEntry[256];
			} lpal = {0x300, 256};

			p_palette->GetEntries((LPPALETTEENTRY) lpal.m_palPalEntry);

			HPALETTE hpal = CreatePalette((LPLOGPALETTE) &lpal);
			HDC hdc = ::GetDC(0);
			SelectPalette(hdc, hpal, FALSE);
			RealizePalette(hdc);
			::ReleaseDC(NULL, hdc);
			DeleteObject(hpal);
		}
	}

	MxS32 bitCount = m_surfaceDesc.ddpfPixelFormat.dwRGBBitCount;
	if (bitCount == 8) {
		return;
	}

	if (bitCount == 16) {
		if (!m_16bitPal) {
			m_16bitPal = new MxU16[256];
		}
	}
	else {
		if (!m_32bitPal) {
			m_32bitPal = new MxU32[256];
		}
	}

	PALETTEENTRY palette[256];
	p_palette->GetEntries(palette);

	auto& fmt = m_surfaceDesc.ddpfPixelFormat;

	MxU8 cRed = CountContiguousBitsSetTo1(fmt.dwRBitMask);
	MxU8 tRed = CountTotalBitsSetTo1(fmt.dwRBitMask);
	MxU8 cGreen = CountContiguousBitsSetTo1(fmt.dwGBitMask);
	MxU8 tGreen = CountTotalBitsSetTo1(fmt.dwGBitMask);
	MxU8 cBlue = CountContiguousBitsSetTo1(fmt.dwBBitMask);
	MxU8 tBlue = CountTotalBitsSetTo1(fmt.dwBBitMask);

	MxU8 cAlpha = 0;
	MxU8 tAlpha = 0;
	if (bitCount == 32) {
		cAlpha = CountContiguousBitsSetTo1(fmt.dwRGBAlphaBitMask);
		tAlpha = CountTotalBitsSetTo1(fmt.dwRGBAlphaBitMask);
	}

	for (MxS32 i = 0; i < 256; i++) {
		MxU32 red = (palette[i].peRed >> (8 - tRed)) << cRed;
		MxU32 green = (palette[i].peGreen >> (8 - tGreen)) << cGreen;
		MxU32 blue = (palette[i].peBlue >> (8 - tBlue)) << cBlue;

		if (bitCount == 16) {
			m_16bitPal[i] = static_cast<MxU16>(red | green | blue);
		}
		else {
			MxU32 alpha = 0xFF;
			if (bitCount == 32 && tAlpha > 0) {
				alpha = (0xFF >> (8 - tAlpha)) << cAlpha;
			}
			m_32bitPal[i] = red | green | blue | alpha;
		}
	}
#endif
}

// FUNCTION: LEGO1 0x100bacc0
// FUNCTION: BETA10 0x1014012b
void MxDisplaySurface::VTable0x28(
	MxBitmap* p_bitmap,
	MxS32 p_left,
	MxS32 p_top,
	MxS32 p_right,
	MxS32 p_bottom,
	MxS32 p_width,
	MxS32 p_height
)
{
	if (!GetRectIntersection(
			p_bitmap->GetBmiWidth(),
			p_bitmap->GetBmiHeightAbs(),
			m_videoParam.GetRect().GetWidth(),
			m_videoParam.GetRect().GetHeight(),
			&p_left,
			&p_top,
			&p_right,
			&p_bottom,
			&p_width,
			&p_height
		)) {
		return;
	}
	DDSURFACEDESC ddsd;
	memset(&ddsd, 0, sizeof(ddsd));
	ddsd.dwSize = sizeof(ddsd);
	ddsd.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_CAPS;
	ddsd.dwWidth = p_width;
	ddsd.dwHeight = p_height;
#ifdef MINIWIN
	ddsd.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
	ddsd.ddpfPixelFormat.dwFlags = DDPF_PALETTEINDEXED8 | DDPF_RGB;
	ddsd.ddpfPixelFormat.dwRGBBitCount = 8;
#else
	ddsd.ddpfPixelFormat = m_surfaceDesc.ddpfPixelFormat;
#endif
	ddsd.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;

	LPDIRECTDRAWSURFACE tempSurface = nullptr;
	LPDIRECTDRAW draw = MVideoManager()->GetDirectDraw();
	HRESULT hr = draw->CreateSurface(&ddsd, &tempSurface, nullptr);
	if (hr != DD_OK || !tempSurface) {
		return;
	}

#ifdef MINIWIN
	MxBITMAPINFO* bmi = p_bitmap->GetBitmapInfo();
	if (bmi) {
		PALETTEENTRY pe[256];
		for (int i = 0; i < 256; i++) {
			pe[i].peRed = bmi->m_bmiColors[i].rgbRed;
			pe[i].peGreen = bmi->m_bmiColors[i].rgbGreen;
			pe[i].peBlue = bmi->m_bmiColors[i].rgbBlue;
			pe[i].peFlags = 0;
		}

		LPDIRECTDRAWPALETTE palette = nullptr;
		if (draw->CreatePalette(DDPCAPS_8BIT | DDPCAPS_ALLOW256, pe, &palette, NULL) == DD_OK && palette) {
			tempSurface->SetPalette(palette);
			palette->Release();
		}
	}
#endif

	if (m_surfaceDesc.ddpfPixelFormat.dwRGBBitCount != 32) {
		DDCOLORKEY colorKey;
		if (m_surfaceDesc.ddpfPixelFormat.dwRGBBitCount == 8) {
			colorKey.dwColorSpaceLowValue = colorKey.dwColorSpaceHighValue = 0x0;
		}
		else {
			colorKey.dwColorSpaceLowValue = colorKey.dwColorSpaceHighValue = RGB555_CREATE(0x1f, 0, 0x1f);
		}
		tempSurface->SetColorKey(DDCKEY_SRCBLT, &colorKey);
	}

	DDSURFACEDESC tempDesc;
	memset(&tempDesc, 0, sizeof(tempDesc));
	tempDesc.dwSize = sizeof(tempDesc);

	hr = tempSurface->Lock(NULL, &tempDesc, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL);
	if (hr == DDERR_SURFACELOST) {
		tempSurface->Restore();
		hr = tempSurface->Lock(NULL, &tempDesc, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL);
	}

	MxU8* data;

	if (hr != DD_OK) {
		tempSurface->Release();
		return;
	}

	data = p_bitmap->GetStart(p_left, p_top);

	MxS32 bytesPerPixel = tempDesc.ddpfPixelFormat.dwRGBBitCount / 8;
	MxU8* surface = (MxU8*) tempDesc.lpSurface;

	MxLong stride = (bytesPerPixel == 1) ? GetAdjustedStride(p_bitmap) : -p_width + GetAdjustedStride(p_bitmap);
	MxLong length = tempDesc.lPitch - (p_width * bytesPerPixel);

	for (MxS32 i = 0; i < p_height; i++) {
		if (bytesPerPixel == 1) {
			memcpy(surface, data, p_width);
			surface += length + p_width;
		}
		else if (bytesPerPixel == 2) {
			for (MxS32 j = 0; j < p_width; j++) {
				*(MxU16*) surface = m_16bitPal[*data++];
				surface += bytesPerPixel;
			}

			surface += length;
		}
		else {
			for (MxS32 j = 0; j < p_width; j++) {
				*(MxU32*) surface = m_32bitPal[*data++];
				surface += bytesPerPixel;
			}
			surface += length;
		}

		data += stride;
	}

	tempSurface->Unlock(NULL);

	if (m_videoParam.Flags().GetDoubleScaling()) {
		RECT destRect = {p_right, p_bottom, p_right + p_width * 2, p_bottom + p_height * 2};
		m_ddSurface2->Blt(&destRect, tempSurface, NULL, DDBLT_WAIT | DDBLT_KEYSRC, NULL);
	}
	else {
		m_ddSurface2->BltFast(p_right, p_bottom, tempSurface, NULL, DDBLTFAST_WAIT | DDBLTFAST_SRCCOLORKEY);
	}

	tempSurface->Release();
}

// FUNCTION: LEGO1 0x100bb1d0
// FUNCTION: BETA10 0x1014088e
void MxDisplaySurface::VTable0x30(
	MxBitmap* p_bitmap,
	MxS32 p_left,
	MxS32 p_top,
	MxS32 p_right,
	MxS32 p_bottom,
	MxS32 p_width,
	MxS32 p_height,
	MxBool p_RLE
)
{
	if (!GetRectIntersection(
			p_bitmap->GetBmiWidth(),
			p_bitmap->GetBmiHeightAbs(),
			m_videoParam.GetRect().GetWidth(),
			m_videoParam.GetRect().GetHeight(),
			&p_left,
			&p_top,
			&p_right,
			&p_bottom,
			&p_width,
			&p_height
		)) {
		return;
	}
	DDSURFACEDESC ddsd;
	memset(&ddsd, 0, sizeof(ddsd));
	ddsd.dwSize = sizeof(ddsd);
	ddsd.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_CAPS;
	ddsd.dwWidth = p_width;
	ddsd.dwHeight = p_height;
#ifdef MINIWIN
	ddsd.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
	ddsd.ddpfPixelFormat.dwFlags = DDPF_PALETTEINDEXED8 | DDPF_RGB;
	ddsd.ddpfPixelFormat.dwRGBBitCount = 8;
#else
	ddsd.ddpfPixelFormat = m_surfaceDesc.ddpfPixelFormat;
#endif
	ddsd.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;

	LPDIRECTDRAW draw = MVideoManager()->GetDirectDraw();
	LPDIRECTDRAWSURFACE tempSurface = nullptr;
	if (draw->CreateSurface(&ddsd, &tempSurface, nullptr) != DD_OK || !tempSurface) {
		return;
	}

#ifdef MINIWIN
	MxBITMAPINFO* bmi = p_bitmap->GetBitmapInfo();
	if (bmi) {
		PALETTEENTRY pe[256];
		for (int i = 1; i < 256; i++) {
			pe[i].peRed = bmi->m_bmiColors[i].rgbRed;
			pe[i].peGreen = bmi->m_bmiColors[i].rgbGreen;
			pe[i].peBlue = bmi->m_bmiColors[i].rgbBlue;
			pe[i].peFlags = 0;
		}

		LPDIRECTDRAWPALETTE palette = nullptr;
		if (draw->CreatePalette(DDPCAPS_8BIT | DDPCAPS_ALLOW256, pe, &palette, NULL) == DD_OK && palette) {
			tempSurface->SetPalette(palette);
			palette->Release();
		}
	}
#endif

	DDCOLORKEY colorKey;
	colorKey.dwColorSpaceLowValue = colorKey.dwColorSpaceHighValue = 0;
	tempSurface->SetColorKey(DDCKEY_SRCBLT, &colorKey);

	memset(&ddsd, 0, sizeof(ddsd));
	ddsd.dwSize = sizeof(ddsd);

	if (tempSurface->Lock(NULL, &ddsd, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL) != DD_OK) {
		tempSurface->Release();
		return;
	}

	MxU8* data = p_bitmap->GetStart(p_left, p_top);

	switch (ddsd.ddpfPixelFormat.dwRGBBitCount) {
	case 8: {
		MxU8* surface = (MxU8*) ddsd.lpSurface;
		if (p_RLE) {
			MxS32 size = p_bitmap->GetBmiHeader()->biSizeImage;
			DrawTransparentRLE(data, surface, size, p_width, p_height, ddsd.lPitch, 8);
		}
		else {
			MxLong stride = -p_width + GetAdjustedStride(p_bitmap);

			MxLong length = -p_width + ddsd.lPitch;
			for (MxS32 i = 0; i < p_height; i++) {
				for (MxS32 j = 0; p_width > j; j++) {
					if (*data != 0) {
						*surface = *data;
					}

					data++;
					surface++;
				}

				data += stride;
				surface += length;
			}
		}
		break;
	}
	case 16: {
		MxU8* surface = (MxU8*) ddsd.lpSurface;
		if (p_RLE) {
			MxS32 size = p_bitmap->GetBmiHeader()->biSizeImage;
			DrawTransparentRLE(data, surface, size, p_width, p_height, ddsd.lPitch, 16);
		}
		else {
			MxLong stride = -p_width + GetAdjustedStride(p_bitmap);

			MxLong length = -2 * p_width + ddsd.lPitch;
			MxS32 j;
			for (MxS32 i = 0; i < p_height; i++) {
				for (j = 0; p_width > j; j++) {
					if (*data != 0) {
						*(MxU16*) surface = m_16bitPal[*data];
					}

					data++;
					surface += 2;
				}

				data += stride;
				surface += length;
			}
		}
		break;
	}
	case 32: {
		MxU8* surface = (MxU8*) ddsd.lpSurface;
		MxLong stride = -p_width + GetAdjustedStride(p_bitmap);

		MxLong length = -4 * p_width + ddsd.lPitch;
		MxS32 j;
		for (MxS32 i = 0; i < p_height; i++) {
			for (j = 0; p_width > j; j++) {
				if (*data != 0) {
					*(MxU32*) surface = m_32bitPal[*data];
				}

				data++;
				surface += 4;
			}

			data += stride;
			surface += length;
		}
		break;
	}
	case 24: {
		if (m_32bitPal == NULL) {
			break;
		}

		MxU8* surface = (MxU8*) ddsd.lpSurface;
		MxLong stride = -p_width + GetAdjustedStride(p_bitmap);

		MxLong length = -3 * p_width + ddsd.lPitch;
		for (MxS32 i = 0; i < p_height; i++) {
			for (MxS32 j = 0; p_width > j; j++) {
				MxU32 pixel = *data != 0 ? m_32bitPal[*data] : 0;
				surface[0] = (MxU8) pixel;
				surface[1] = (MxU8) (pixel >> 8);
				surface[2] = (MxU8) (pixel >> 16);

				data++;
				surface += 3;
			}

			data += stride;
			surface += length;
		}
		break;
	}
	default:
		break;
	}

	tempSurface->Unlock(NULL);

	m_ddSurface2->BltFast(p_right, p_bottom, tempSurface, NULL, DDBLTFAST_WAIT | DDBLTFAST_SRCCOLORKEY);

	tempSurface->Release();
}

// FUNCTION: LEGO1 0x100bb500
// FUNCTION: BETA10 0x10140cd6
void MxDisplaySurface::DrawTransparentRLE(
	MxU8*& p_bitmapData,
	MxU8*& p_surfaceData,
	MxU32 p_bitmapSize,
	MxS32 p_width,
	MxS32 p_height,
	MxLong p_pitch,
	MxU8 p_bpp
)
{
	/* Assumes partial RLE for the bitmap: only the skipped pixels are compressed.
	The drawn pixels are uncompressed. The procedure is:
	1. Read 3 bytes from p_bitmapData. Skip this many pixels on the surface.
	2. Read 3 bytes from p_bitmapData. Draw this many pixels on the surface.
	3. Repeat until the end of p_bitmapData is reached. */

	MxU8* end = p_bitmapData + p_bitmapSize;
	MxU8* surfCopy = p_surfaceData; // unused?

	// The total number of pixels drawn or skipped
	MxU32 count = 0;

	// Used in both 8 and 16 bit branches
	MxU32 skipCount;
	MxU32 drawCount;
	MxU32 t;
	MxU32 rowRemainder;

	if (p_bpp == 16) {
		// DECOMP: why goto?
		goto sixteen_bit;
	}

	while (p_bitmapData < end) {
		skipCount = *p_bitmapData++;
		t = *p_bitmapData++;
		skipCount += t << 8;
		t = *p_bitmapData++;
		skipCount += t << 16;

		rowRemainder = p_width - count % p_width;
		count += skipCount;

		if (skipCount >= rowRemainder) {
			p_surfaceData += rowRemainder; // skip the rest of this row
			skipCount -= rowRemainder;
			p_surfaceData += p_pitch - p_width;               // seek to start of next row
			p_surfaceData += p_pitch * (skipCount / p_width); // skip entire rows if any
		}

		// skip any pixels at the start of this row
		p_surfaceData += skipCount % p_width;
		if (p_bitmapData >= end) {
			break;
		}

		drawCount = *p_bitmapData++;
		t = *p_bitmapData++;
		drawCount += t << 8;
		t = *p_bitmapData++;
		drawCount += t << 16;

		rowRemainder = p_width - count % p_width;
		count += drawCount;

		if (drawCount >= rowRemainder) {
			memcpy(p_surfaceData, p_bitmapData, rowRemainder);
			p_surfaceData += rowRemainder;
			p_bitmapData += rowRemainder;

			drawCount -= rowRemainder;

			// seek to start of bitmap on this screen row
			p_surfaceData += p_pitch - p_width;
			MxS32 rows = drawCount / p_width;

			for (MxU32 i = 0; i < rows; i++) {
				memcpy(p_surfaceData, p_bitmapData, p_width);
				p_bitmapData += p_width;
				p_surfaceData += p_pitch;
			}
		}

		MxS32 tail = drawCount % p_width;
		memcpy(p_surfaceData, p_bitmapData, tail);
		p_surfaceData += tail;
		p_bitmapData += tail;
	}
	return;

sixteen_bit:
	while (p_bitmapData < end) {
		skipCount = *p_bitmapData++;
		t = *p_bitmapData++;
		skipCount += t << 8;
		t = *p_bitmapData++;
		skipCount += t << 16;

		MxU32 rowRemainder = p_width - count % p_width;
		count += skipCount;

		if (skipCount >= rowRemainder) {
			p_surfaceData += 2 * rowRemainder;
			skipCount -= rowRemainder;
			p_surfaceData += p_pitch - 2 * p_width;
			p_surfaceData += p_pitch * (skipCount / p_width);
		}

		p_surfaceData += 2 * (skipCount % p_width);
		if (p_bitmapData >= end) {
			break;
		}

		drawCount = *p_bitmapData++;
		t = *p_bitmapData++;
		drawCount += t << 8;
		t = *p_bitmapData++;
		drawCount += t << 16;

		rowRemainder = p_width - count % p_width;
		count += drawCount;

		if (drawCount >= rowRemainder) {
			// memcpy
			for (MxU32 j = 0; j < rowRemainder; j++) {
				*((MxU16*) p_surfaceData) = m_16bitPal[*p_bitmapData++];
				p_surfaceData += 2;
			}

			drawCount -= rowRemainder;

			p_surfaceData += p_pitch - 2 * p_width;
			MxU32 rows = drawCount / p_width;

			for (MxU32 i = 0; i < rows; i++) {
				// memcpy
				for (MxS32 j = 0; j < p_width; j++) {
					*((MxU16*) p_surfaceData) = m_16bitPal[*p_bitmapData++];
					p_surfaceData += 2;
				}

				p_surfaceData += p_pitch - 2 * p_width;
			}
		}

		MxS32 tail = drawCount % p_width;
		// memcpy
		for (MxS32 j = 0; j < tail; j++) {
			*((MxU16*) p_surfaceData) = m_16bitPal[*p_bitmapData++];
			p_surfaceData += 2;
		}
	}
}

// FUNCTION: LEGO1 0x100bb850
// FUNCTION: BETA10 0x10141191
void MxDisplaySurface::VTable0x34(MxU8* p_pixels, MxS32 p_bpp, MxS32 p_width, MxS32 p_height, MxS32 p_x, MxS32 p_y)
{
	DDSURFACEDESC surfaceDesc;
	memset(&surfaceDesc, 0, sizeof(surfaceDesc));
	surfaceDesc.dwSize = sizeof(surfaceDesc);

	HRESULT result = m_ddSurface2->Lock(NULL, &surfaceDesc, DDLOCK_WAIT, NULL);

	if (result == DDERR_SURFACELOST) {
		m_ddSurface2->Restore();
		result = m_ddSurface2->Lock(NULL, &surfaceDesc, DDLOCK_WAIT, NULL);
	}

	if (result == DD_OK) {
		MxU8* pixels = p_pixels;

		switch (m_surfaceDesc.ddpfPixelFormat.dwRGBBitCount) {
		case 8: {
			if (p_bpp == 16) {
				MxTrace("16 bit source to 8 bit display NOT_IMPLEMENTED");
				assert(0);
				return;
			}

			MxU8* dst = (MxU8*) surfaceDesc.lpSurface + p_y * surfaceDesc.lPitch + p_x;
			MxLong stride = p_width;
			MxLong length = surfaceDesc.lPitch;

			while (p_height--) {
				memcpy(dst, pixels, p_width);
				pixels += stride;
				dst += length;
			}
			break;
		}
		case 16: {
			if (p_bpp == 16) {
				MxU8* dst = (MxU8*) surfaceDesc.lpSurface + p_y * surfaceDesc.lPitch + p_x;
				MxLong stride = p_width * 2;
				MxLong length = surfaceDesc.lPitch;

				while (p_height--) {
					memcpy(dst, pixels, 2 * p_width);
					pixels += stride;
					dst += length;
				}
			}
			else if (p_bpp == 8) {
				MxU8* dst = (MxU8*) surfaceDesc.lpSurface + p_y * surfaceDesc.lPitch + 2 * p_x;
				MxLong stride = p_width * 2;
				MxLong length = -2 * p_width + surfaceDesc.lPitch;

				for (MxS32 i = 0; i < p_height; i++) {
					for (MxS32 j = 0; j < p_width; j++) {
						*(MxU16*) dst = m_16bitPal[*pixels++];
						dst += 2;
					}

					pixels += stride;
					dst += length;
				}
			}
		}
		}

		m_ddSurface2->Unlock(surfaceDesc.lpSurface);
	}
}

// FUNCTION: LEGO1 0x100bba50
// FUNCTION: BETA10 0x10141498
void MxDisplaySurface::Display(MxS32 p_left, MxS32 p_top, MxS32 p_left2, MxS32 p_top2, MxS32 p_width, MxS32 p_height)
{
	if (m_videoParam.Flags().GetEnabled()) {
		if (m_videoParam.Flags().GetFlipSurfaces()) {
			if (g_unk0x1010215c < 2) {
				g_unk0x1010215c++;

				DDBLTFX ddbltfx = {};
				ddbltfx.dwSize = sizeof(ddbltfx);
				ddbltfx.dwFillColor = 0xFF000000;

				if (m_ddSurface2->Blt(NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &ddbltfx) != DD_OK) {
					OutputDebugString("MxDisplaySurface::Display error\n");
				}
			}
			m_ddSurface1->Flip(NULL, DDFLIP_WAIT);
		}
		else {
			MxPoint32 point(0, 0);
			ClientToScreen(MxOmni::GetInstance()->GetWindowHandle(), (LPPOINT) &point);

			p_left2 += m_videoParam.GetRect().GetLeft() + point.GetX();
			p_top2 += m_videoParam.GetRect().GetTop() + point.GetY();

			DDBLTFX data;
			MxRect32 a(MxPoint32(p_left, p_top), MxSize32(p_width + 1, p_height + 1));
			MxRect32 b(MxPoint32(p_left2, p_top2), MxSize32(p_width + 1, p_height + 1));

			memset(&data, 0, sizeof(data));
			data.dwSize = sizeof(data);
			data.dwDDFX = DDBLTFX_NOTEARING;

			if (m_ddSurface1->Blt((LPRECT) &b, m_ddSurface2, (LPRECT) &a, 0, &data) == DDERR_SURFACELOST) {
				m_ddSurface1->Restore();
				m_ddSurface1->Blt((LPRECT) &b, m_ddSurface2, (LPRECT) &a, 0, &data);
			}
		}
	}
}

// FUNCTION: LEGO1 0x100bbc10
// FUNCTION: BETA10 0x101416a6
void MxDisplaySurface::GetDC(HDC* p_hdc)
{
	if (m_ddSurface2 && !m_ddSurface2->GetDC(p_hdc)) {
		return;
	}

	*p_hdc = NULL;
}

// FUNCTION: LEGO1 0x100bbc40
// FUNCTION: BETA10 0x10141700
void MxDisplaySurface::ReleaseDC(HDC p_hdc)
{
	if (m_ddSurface2 && p_hdc) {
		m_ddSurface2->ReleaseDC(p_hdc);
	}
}

// FUNCTION: LEGO1 0x100bbc60
// FUNCTION: BETA10 0x10141745
LPDIRECTDRAWSURFACE MxDisplaySurface::VTable0x44(
	MxBitmap* p_bitmap,
	undefined4* p_ret,
	undefined4 p_doNotWriteToSurface,
	undefined4 p_transparent
)
{
	LPDIRECTDRAWSURFACE surface = NULL;
	LPDIRECTDRAW draw = MVideoManager()->GetDirectDraw();
	MxVideoParamFlags& flags = MVideoManager()->GetVideoParam().Flags();

	DDSURFACEDESC ddsd;
	memset(&ddsd, 0, sizeof(ddsd));
	ddsd.dwSize = sizeof(ddsd);

	if (draw->GetDisplayMode(&ddsd)) {
		SDL_Log("MxDisplaySurface::VTable0x44: GetDisplayMode failed");
		return NULL;
	}

	ddsd.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT;
	ddsd.dwWidth = p_bitmap->GetBmiWidth();
	ddsd.dwHeight = p_bitmap->GetBmiHeightAbs();
#ifdef MINIWIN
	ddsd.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
	ddsd.ddpfPixelFormat.dwFlags = DDPF_PALETTEINDEXED8 | DDPF_RGB;
	ddsd.ddpfPixelFormat.dwRGBBitCount = 8;
#else
	ddsd.ddpfPixelFormat = m_surfaceDesc.ddpfPixelFormat;
#endif
	ddsd.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
	*p_ret = 0;
	ddsd.ddsCaps.dwCaps |= DDSCAPS_SYSTEMMEMORY;

	if (draw->CreateSurface(&ddsd, &surface, NULL) != DD_OK) {
		if (*p_ret) {
			*p_ret = 0;

			// Try creating bitmap surface in vram if system ram ran out
			ddsd.ddsCaps.dwCaps &= ~DDSCAPS_VIDEOMEMORY;
			ddsd.ddsCaps.dwCaps |= DDSCAPS_SYSTEMMEMORY;

			if (draw->CreateSurface(&ddsd, &surface, NULL) != DD_OK) {
				surface = NULL;
			}
		}
		else {
			surface = NULL;
		}
		if (!surface) {
			SDL_Log("MxDisplaySurface::VTable0x44: CreateSurface failed");
		}
	}

	if (surface) {
#ifdef MINIWIN
		MxBITMAPINFO* bmi = p_bitmap->GetBitmapInfo();
		if (bmi) {
			PALETTEENTRY pe[256];
			for (int i = 0; i < 256; i++) {
				pe[i].peRed = bmi->m_bmiColors[i].rgbRed;
				pe[i].peGreen = bmi->m_bmiColors[i].rgbGreen;
				pe[i].peBlue = bmi->m_bmiColors[i].rgbBlue;
				pe[i].peFlags = 0;
			}
			if (p_transparent) {
				pe[0].peRed = 0;
				pe[0].peGreen = 0;
				pe[0].peBlue = 0;
			}
			LPDIRECTDRAWPALETTE palette = nullptr;
			if (draw->CreatePalette(DDPCAPS_8BIT | DDPCAPS_ALLOW256, pe, &palette, NULL) == DD_OK && palette) {
				surface->SetPalette(palette);
				palette->Release();
			}
		}
#endif

		memset(&ddsd, 0, sizeof(ddsd));
		ddsd.dwSize = sizeof(ddsd);

		if (surface->Lock(NULL, &ddsd, DDLOCK_WAIT | DDLOCK_WRITEONLY, 0) != DD_OK) {
			SDL_Log("MxDisplaySurface::VTable0x44: Lock failed: %s", SDL_GetError());
			surface->Release();
			surface = NULL;
		}
		else if (p_doNotWriteToSurface) {
			assert(0);
		}
		else {
			MxU8* bitmapSrcPtr = p_bitmap->GetStart(0, 0);
			MxU16* surfaceData = (MxU16*) ddsd.lpSurface;
			MxLong widthNormal = p_bitmap->GetBmiWidth();
			MxLong heightAbs = p_bitmap->GetBmiHeightAbs();

			MxLong newPitch = ddsd.lPitch;
			MxS32 rowSeek = p_bitmap->AlignToFourByte(p_bitmap->GetBmiWidth());
			if (!p_bitmap->IsTopDown()) {
				rowSeek *= -1;
			}

			switch (ddsd.ddpfPixelFormat.dwRGBBitCount) {
			case 8: {
				for (MxS32 y = 0; y < heightAbs; y++) {
					memcpy(surfaceData, bitmapSrcPtr, widthNormal);
					bitmapSrcPtr += rowSeek;
					surfaceData = (MxU16*) ((MxU8*) surfaceData + newPitch);
				}

				surface->Unlock(ddsd.lpSurface);

				if (p_transparent && surface) {
					DDCOLORKEY key;
					key.dwColorSpaceLowValue = key.dwColorSpaceHighValue = 0;
					surface->SetColorKey(DDCKEY_SRCBLT, &key);
				}
				break;
			}
			case 16: {
				if (m_16bitPal == NULL) {
					goto error;
				}

				rowSeek -= widthNormal;
				newPitch -= 2 * widthNormal;

				if (p_transparent) {
					for (MxS32 y = 0; y < heightAbs; y++) {
						for (MxS32 x = 0; x < widthNormal; x++) {
							if (*bitmapSrcPtr == 0) {
								*surfaceData = RGB555_CREATE(0x1f, 0, 0x1f);
							}
							else {
								*surfaceData = m_16bitPal[*bitmapSrcPtr];
							}

							bitmapSrcPtr++;
							surfaceData++;
						}

						bitmapSrcPtr += rowSeek;
						surfaceData = (MxU16*) ((MxU8*) surfaceData + newPitch);
					}

					DDCOLORKEY key;
					key.dwColorSpaceLowValue = key.dwColorSpaceHighValue = RGB555_CREATE(0x1f, 0, 0x1f);
					surface->SetColorKey(DDCKEY_SRCBLT, &key);
				}
				else {
					for (MxS32 y = 0; y < heightAbs; y++) {
						for (MxS32 x = 0; x < widthNormal; x++) {
							*surfaceData++ = m_16bitPal[*bitmapSrcPtr++];
						}

						bitmapSrcPtr += rowSeek;
						surfaceData = (MxU16*) ((MxU8*) surfaceData + newPitch);
					}
				}

				surface->Unlock(ddsd.lpSurface);
				break;
			}
			case 32: {
				if (m_32bitPal == NULL) {
					goto error;
				}

				MxU32* surfaceData32 = (MxU32*) ddsd.lpSurface;
				rowSeek -= widthNormal;
				newPitch -= 4 * widthNormal;

				for (MxS32 y = 0; y < heightAbs; y++) {
					for (MxS32 x = 0; x < widthNormal; x++) {
						if (p_transparent && *bitmapSrcPtr == 0) {
							*surfaceData32 = RGB8888_CREATE(0, 0, 0, 0);
						}
						else {
							*surfaceData32 = m_32bitPal[*bitmapSrcPtr];
						}

						bitmapSrcPtr++;
						surfaceData32++;
					}

					bitmapSrcPtr += rowSeek;
					surfaceData32 = (MxU32*) ((MxU8*) surfaceData32 + newPitch);
				}

				surface->Unlock(ddsd.lpSurface);
				break;
			}
			case 24: {
				if (m_32bitPal == NULL) {
					goto error;
				}

				MxU8* surfaceData24 = (MxU8*) ddsd.lpSurface;
				rowSeek -= widthNormal;
				newPitch -= 3 * widthNormal;

				for (MxS32 y = 0; y < heightAbs; y++) {
					for (MxS32 x = 0; x < widthNormal; x++) {
						MxU32 pixel = p_transparent && *bitmapSrcPtr == 0 ? 0 : m_32bitPal[*bitmapSrcPtr];
						surfaceData24[0] = (MxU8) pixel;
						surfaceData24[1] = (MxU8) (pixel >> 8);
						surfaceData24[2] = (MxU8) (pixel >> 16);

						bitmapSrcPtr++;
						surfaceData24 += 3;
					}

					bitmapSrcPtr += rowSeek;
					surfaceData24 += newPitch;
				}

				surface->Unlock(ddsd.lpSurface);

				if (p_transparent) {
					DDCOLORKEY key;
					key.dwColorSpaceLowValue = key.dwColorSpaceHighValue = 0;
					surface->SetColorKey(DDCKEY_SRCBLT, &key);
				}
				break;
			}
			default:
				surface->Unlock(ddsd.lpSurface);
			}
		}
	}

	return surface;

error:
	if (surface) {
		surface->Release();
	}

	return NULL;
}

// FUNCTION: LEGO1 0x100bbfb0
LPDIRECTDRAWSURFACE MxDisplaySurface::CopySurface(LPDIRECTDRAWSURFACE p_src)
{
	LPDIRECTDRAWSURFACE newSurface = NULL;
	IDirectDraw* draw = MVideoManager()->GetDirectDraw();

	DDSURFACEDESC ddsd;
	memset(&ddsd, 0, sizeof(ddsd));
	ddsd.dwSize = sizeof(ddsd);

	p_src->GetSurfaceDesc(&ddsd);

	if (draw->CreateSurface(&ddsd, &newSurface, NULL) != DD_OK) {
		return NULL;
	}

#ifdef MINIWIN
	LPDIRECTDRAWPALETTE srcPalette = nullptr;
	if (p_src->GetPalette(&srcPalette) == DD_OK && srcPalette) {
		PALETTEENTRY pe[256];
		if (srcPalette->GetEntries(0, 0, 256, pe) == DD_OK) {
			LPDIRECTDRAWPALETTE newPalette = nullptr;
			if (draw->CreatePalette(DDPCAPS_8BIT | DDPCAPS_ALLOW256, pe, &newPalette, NULL) == DD_OK) {
				newSurface->SetPalette(newPalette);
				newPalette->Release();
			}
		}
		srcPalette->Release();
	}
#endif

	RECT rect = {0, 0, (LONG) ddsd.dwWidth, (LONG) ddsd.dwHeight};

	if (newSurface->BltFast(0, 0, p_src, &rect, DDBLTFAST_WAIT) != DD_OK) {
		newSurface->Release();
		return NULL;
	}

	return newSurface;
}

// FUNCTION: LEGO1 0x100bc070
LPDIRECTDRAWSURFACE MxDisplaySurface::CreateCursorSurface()
{
	LPDIRECTDRAWSURFACE newSurface = NULL;
	IDirectDraw* draw = MVideoManager()->GetDirectDraw();
	MVideoManager();

	DDSURFACEDESC ddsd;
	memset(&ddsd, 0, sizeof(ddsd));
	ddsd.dwSize = sizeof(ddsd);

	if (draw->GetDisplayMode(&ddsd) != DD_OK) {
		return NULL;
	}

	if (ddsd.ddpfPixelFormat.dwRGBBitCount != 16) {
		return NULL;
	}

	ddsd.dwWidth = 16;
	ddsd.dwHeight = 16;
	ddsd.dwFlags = DDSD_PIXELFORMAT | DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS;
	ddsd.ddsCaps.dwCaps = DDSCAPS_VIDEOMEMORY | DDSCAPS_OFFSCREENPLAIN;

	if (draw->CreateSurface(&ddsd, &newSurface, NULL) != DD_OK) {
		ddsd.ddsCaps.dwCaps &= ~DDSCAPS_VIDEOMEMORY;
		ddsd.ddsCaps.dwCaps |= DDSCAPS_SYSTEMMEMORY;

		if (draw->CreateSurface(&ddsd, &newSurface, NULL) != DD_OK) {
			goto done;
		}
	}

	memset(&ddsd, 0, sizeof(ddsd));
	ddsd.dwSize = sizeof(ddsd);

	if (newSurface->Lock(NULL, &ddsd, DDLOCK_WAIT, NULL) != DD_OK) {
		goto done;
	}
	else {
		MxU16* surface2;
		MxU16* surface = (MxU16*) ddsd.lpSurface;
		MxLong pitch = ddsd.lPitch;
		MxS32 x;
		MxS32 y;

		// draw a simple cursor to the surface
		for (x = 0; x < 16; x++) {
			surface2 = surface;
			for (y = 0; y < 16; y++) {
				if ((y > 10 || x) && (x > 10 || y) && x + y != 10) {
					if (x + y > 10) {
						*surface2 = RGB555_CREATE(0x1f, 0, 0x1f);
					}
					else {
						*surface2 = -1;
					}
				}
				else {
					*surface2 = 0;
				}
				surface2++;
			}
			surface = (MxU16*) ((MxU8*) surface + pitch);
		}

		newSurface->Unlock(ddsd.lpSurface);
		DDCOLORKEY colorkey;
		colorkey.dwColorSpaceHighValue = RGB555_CREATE(0x1f, 0, 0x1f);
		colorkey.dwColorSpaceLowValue = RGB555_CREATE(0x1f, 0, 0x1f);
		newSurface->SetColorKey(DDCKEY_SRCBLT, &colorkey);

		return newSurface;
	}

done:
	if (newSurface) {
		newSurface->Release();
	}

	return NULL;
}

// FUNCTION: LEGO1 0x100bc200
void MxDisplaySurface::VTable0x24(
	LPDDSURFACEDESC p_desc,
	MxBitmap* p_bitmap,
	MxS32 p_left,
	MxS32 p_top,
	MxS32 p_right,
	MxS32 p_bottom,
	MxS32 p_width,
	MxS32 p_height
)
{
	// DECOMP: Almost an exact copy of VTable0x28, except that it uses the argument DDSURFACEDESC
	// instead of getting one from GetDisplayMode.
	if (!GetRectIntersection(
			p_bitmap->GetBmiWidth(),
			p_bitmap->GetBmiHeightAbs(),
			m_videoParam.GetRect().GetWidth(),
			m_videoParam.GetRect().GetHeight(),
			&p_left,
			&p_top,
			&p_right,
			&p_bottom,
			&p_width,
			&p_height
		)) {
		return;
	}

	MxU8* data = p_bitmap->GetStart(p_left, p_top);

	if (m_videoParam.Flags().GetDoubleScaling()) {
		p_bottom *= 2;
		p_right *= 2;

		switch (m_surfaceDesc.ddpfPixelFormat.dwRGBBitCount) {
		case 8: {
			MxU8* surface = (MxU8*) p_desc->lpSurface + p_right + (p_bottom * p_desc->lPitch);
			MxLong stride = -p_width + GetAdjustedStride(p_bitmap);

			MxLong length = -2 * p_width + p_desc->lPitch;
			MxS32 i;
			while (p_height--) {
				MxU8* surfaceBefore = surface;

				for (i = 0; p_width > i; i++) {
					*surface++ = *data;
					*surface++ = *data++;
				}

				data += stride;
				surface += length;

				memcpy(surface, surfaceBefore, 2 * p_width);
				surface += p_desc->lPitch;
			}
			break;
		}
		case 16: {
			MxU8* surface = (MxU8*) p_desc->lpSurface + (2 * p_right) + (p_bottom * p_desc->lPitch);
			MxLong stride = -p_width + GetAdjustedStride(p_bitmap);

			MxS32 length = -4 * p_width + p_desc->lPitch;
			MxS32 height = p_height;
			MxS32 width = p_width;
			MxU16* p16bitPal = m_16bitPal;

			MxU16 element;
			MxS32 i;
			if (!stride && !length) {
				while (height--) {
					MxU8* surfaceBefore = surface;

					for (i = 0; i < width; i++) {
						element = p16bitPal[*data];
						*(MxU16*) surface = element;
						surface += 2;
						*(MxU16*) surface = element;

						data++;
						surface += 2;
					}

					memcpy(surface, surfaceBefore, width * 4);
					surface += p_desc->lPitch;
				}
			}
			else {
				while (height--) {
					MxU8* surfaceBefore = surface;

					for (i = 0; i < width; i++) {
						element = p16bitPal[*data];
						*(MxU16*) surface = element;
						surface += 2;
						*(MxU16*) surface = element;

						data++;
						surface += 2;
					}

					data += stride;
					surface += length;

					memcpy(surface, surfaceBefore, p_width * 4);
					surface += p_desc->lPitch;
				}
			}
			break;
		}
		case 32: {
			MxU8* surface = (MxU8*) p_desc->lpSurface + (4 * p_right) + (p_bottom * p_desc->lPitch);
			MxLong stride = -p_width + GetAdjustedStride(p_bitmap);

			MxS32 length = -8 * p_width + p_desc->lPitch;
			MxS32 height = p_height;
			MxS32 width = p_width;
			MxU32* p32bitPal = m_32bitPal;

			MxU32 element;
			MxS32 i;
			while (height--) {
				MxU8* surfaceBefore = surface;

				for (i = 0; i < width; i++) {
					element = p32bitPal[*data];
					*(MxU32*) surface = element;
					surface += 4;
					*(MxU32*) surface = element;

					data++;
					surface += 4;
				}

				data += stride;
				surface += length;

				memcpy(surface, surfaceBefore, width * 8);
				surface += p_desc->lPitch;
			}
			break;
		}
		default:
			break;
		}
	}
	else {
		switch (m_surfaceDesc.ddpfPixelFormat.dwRGBBitCount) {
		case 8: {
			MxU8* surface = (MxU8*) p_desc->lpSurface + p_right + (p_bottom * p_desc->lPitch);
			MxLong stride = GetAdjustedStride(p_bitmap);

			MxLong length = p_desc->lPitch;
			while (p_height--) {
				memcpy(surface, data, p_width);
				data += stride;
				surface += length;
			}
			break;
		}
		case 16: {
			MxU8* surface = (MxU8*) p_desc->lpSurface + (2 * p_right) + (p_bottom * p_desc->lPitch);
			MxLong stride = -p_width + GetAdjustedStride(p_bitmap);

			MxLong length = -2 * p_width + p_desc->lPitch;
			for (MxS32 i = 0; i < p_height; i++) {
				for (MxS32 j = 0; j < p_width; j++) {
					*(MxU16*) surface = m_16bitPal[*data++];
					surface += 2;
				}

				data += stride;
				surface += length;
			}
			break;
		}
		case 32: {
			MxU8* surface = (MxU8*) p_desc->lpSurface + (4 * p_right) + (p_bottom * p_desc->lPitch);
			MxLong stride = -p_width + GetAdjustedStride(p_bitmap);

			MxLong length = -4 * p_width + p_desc->lPitch;
			for (MxS32 i = 0; i < p_height; i++) {
				for (MxS32 j = 0; j < p_width; j++) {
					*(MxU32*) surface = m_32bitPal[*data++];
					surface += 4;
				}

				data += stride;
				surface += length;
			}
			break;
		}
		default:
			break;
		}
	}
}

// FUNCTION: LEGO1 0x100bc630
void MxDisplaySurface::VTable0x2c(
	LPDDSURFACEDESC p_desc,
	MxBitmap* p_bitmap,
	MxS32 p_left,
	MxS32 p_top,
	MxS32 p_right,
	MxS32 p_bottom,
	MxS32 p_width,
	MxS32 p_height,
	MxBool p_RLE
)
{
	// DECOMP: Almost an exact copy of VTable0x28, except that it uses the argument DDSURFACEDESC
	// instead of getting one from GetDisplayMode.
	if (!GetRectIntersection(
			p_bitmap->GetBmiWidth(),
			p_bitmap->GetBmiHeightAbs(),
			m_videoParam.GetRect().GetWidth(),
			m_videoParam.GetRect().GetHeight(),
			&p_left,
			&p_top,
			&p_right,
			&p_bottom,
			&p_width,
			&p_height
		)) {
		return;
	}

	MxU8* src = p_bitmap->GetStart(p_left, p_top);

	switch (m_surfaceDesc.ddpfPixelFormat.dwRGBBitCount) {
	case 8: {
		MxLong destStride = p_desc->lPitch;
		MxU8* dest = (MxU8*) p_desc->lpSurface + p_right + (p_bottom * p_desc->lPitch);

		if (p_RLE) {
			DrawTransparentRLE(src, dest, p_bitmap->GetBmiHeader()->biSizeImage, p_width, p_height, p_desc->lPitch, 8);
		}
		else {
			MxLong srcSkip = GetAdjustedStride(p_bitmap) - p_width;
			MxLong destSkip = destStride - p_width;

			MxS32 j;
			for (MxS32 i = 0; i < p_height; i++, src += srcSkip, dest += destSkip) {
				for (j = 0; j < p_width; j++, src++, dest++) {
					if (*src) {
						*dest = *src;
					}
				}
			}
		}
		break;
	}
	case 16: {
		MxLong destStride = p_desc->lPitch;
		MxU8* dest = (MxU8*) p_desc->lpSurface + (2 * p_right) + (p_bottom * p_desc->lPitch);

		if (p_RLE) {
			DrawTransparentRLE(src, dest, p_bitmap->GetBmiHeader()->biSizeImage, p_width, p_height, p_desc->lPitch, 16);
		}
		else {
			MxS32 j;
			MxLong srcStride = GetAdjustedStride(p_bitmap);
			MxLong srcSkip = srcStride - p_width;
			MxLong destSkip = destStride - 2 * p_width;

			for (MxS32 i = 0; i < p_height; i++, src += srcSkip, dest += destSkip) {
				for (j = 0; j < p_width; j++, src++, dest += 2) {
					if (*src != 0) {
						*(MxU16*) dest = m_16bitPal[*src];
					}
				}
			}
		}
		break;
	}
	case 32: {
		MxLong destStride = p_desc->lPitch;
		MxU8* dest = (MxU8*) p_desc->lpSurface + (4 * p_right) + (p_bottom * p_desc->lPitch);

		MxS32 j;
		MxLong srcStride = GetAdjustedStride(p_bitmap);
		MxLong srcSkip = srcStride - p_width;
		MxLong destSkip = destStride - 4 * p_width;

		for (MxS32 i = 0; i < p_height; i++, src += srcSkip, dest += destSkip) {
			for (j = 0; j < p_width; j++, src++, dest += 4) {
				if (*src != 0) {
					*(MxU32*) dest = m_32bitPal[*src];
				}
			}
		}
		break;
	}
	default:
		break;
	}
}

// FUNCTION: LEGO1 0x100bc8b0
LPDIRECTDRAWSURFACE MxDisplaySurface::CreateOffscreenSurface(MxS32 p_width, MxS32 p_height)
{
	LPDIRECTDRAWSURFACE surface = NULL;

	LPDIRECTDRAW ddraw = MVideoManager()->GetDirectDraw();
	MxVideoParam& unused = MVideoManager()->GetVideoParam();

	DDSURFACEDESC surfaceDesc;
	memset(&surfaceDesc, 0, sizeof(surfaceDesc));
	surfaceDesc.dwSize = sizeof(surfaceDesc);

	if (ddraw->GetDisplayMode(&surfaceDesc) != DD_OK) {
		return NULL;
	}

	surfaceDesc.dwWidth = p_width;
	surfaceDesc.dwHeight = p_height;
	surfaceDesc.dwFlags = DDSD_PIXELFORMAT | DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS;
	surfaceDesc.ddsCaps.dwCaps = DDSCAPS_VIDEOMEMORY | DDSCAPS_OFFSCREENPLAIN;

	if (ddraw->CreateSurface(&surfaceDesc, &surface, NULL) != DD_OK) {
		surfaceDesc.ddsCaps.dwCaps &= ~DDSCAPS_VIDEOMEMORY;
		surfaceDesc.ddsCaps.dwCaps |= DDSCAPS_SYSTEMMEMORY;
		if (ddraw->CreateSurface(&surfaceDesc, &surface, NULL) != DD_OK) {
			return NULL;
		}
	}

	return surface;
}

LPDIRECTDRAWSURFACE MxDisplaySurface::CreateCursorSurface(const CursorBitmap* p_cursorBitmap, MxPalette* p_palette)
{
	LPDIRECTDRAWSURFACE newSurface = NULL;
	IDirectDraw* draw = MVideoManager()->GetDirectDraw();

	DDSURFACEDESC ddsd;
	memset(&ddsd, 0, sizeof(ddsd));
	ddsd.dwSize = sizeof(ddsd);

	if (draw->GetDisplayMode(&ddsd) != DD_OK) {
		return NULL;
	}

	ddsd.dwWidth = p_cursorBitmap->width;
	ddsd.dwHeight = p_cursorBitmap->height;
	ddsd.dwFlags = DDSD_PIXELFORMAT | DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS;
	ddsd.ddsCaps.dwCaps = DDSCAPS_VIDEOMEMORY | DDSCAPS_OFFSCREENPLAIN;
#ifdef MINIWIN
	ddsd.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
	ddsd.ddpfPixelFormat.dwFlags = DDPF_PALETTEINDEXED8 | DDPF_RGB;
	ddsd.ddpfPixelFormat.dwRGBBitCount = 8;
#endif

	MxS32 bytesPerPixel = ddsd.ddpfPixelFormat.dwRGBBitCount / 8;
	MxBool isAlphaAvailable = ((ddsd.ddpfPixelFormat.dwFlags & DDPF_ALPHAPIXELS) == DDPF_ALPHAPIXELS) &&
							  (ddsd.ddpfPixelFormat.dwRGBAlphaBitMask != 0);

	if (draw->CreateSurface(&ddsd, &newSurface, NULL) != DD_OK) {
		ddsd.ddsCaps.dwCaps &= ~DDSCAPS_VIDEOMEMORY;
		ddsd.ddsCaps.dwCaps |= DDSCAPS_SYSTEMMEMORY;

		if (draw->CreateSurface(&ddsd, &newSurface, NULL) != DD_OK) {
			goto done;
		}
	}

#ifdef MINIWIN
	newSurface->SetPalette(p_palette->CreateNativePalette());
#endif

	memset(&ddsd, 0, sizeof(ddsd));
	ddsd.dwSize = sizeof(ddsd);

	if (newSurface->Lock(NULL, &ddsd, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL) != DD_OK) {
		goto done;
	}
	else {
		for (int y = 0; y < p_cursorBitmap->height; y++) {
			for (int x = 0; x < p_cursorBitmap->width; x++) {
				MxS32 bitIndex = y * p_cursorBitmap->width + x;
				MxS32 byteIndex = bitIndex / 8;
				MxS32 bitOffset = 7 - (bitIndex % 8);

				MxBool isOpaque = (p_cursorBitmap->mask[byteIndex] >> bitOffset) & 1;
				MxBool isBlack = (p_cursorBitmap->data[byteIndex] >> bitOffset) & 1;

				switch (bytesPerPixel) {
				case 1: {
					MxU8* surface = (MxU8*) ddsd.lpSurface;

					MxU8 pixel;
					if (!isOpaque) {
						pixel = 0x10;
					}
					else {
						pixel = isBlack ? 0 : 0xff;
					}
					surface[x + y * p_cursorBitmap->width] = pixel;
					break;
				}
				case 2: {
					MxU16* surface = (MxU16*) ddsd.lpSurface;

					MxU16 pixel;
					if (!isOpaque) {
						pixel = RGB555_CREATE(0x1f, 0, 0x1f);
					}
					else {
						pixel = isBlack ? RGB555_CREATE(0, 0, 0) : RGB555_CREATE(0x1f, 0x1f, 0x1f);
					}

					surface[x + y * p_cursorBitmap->width] = pixel;
					break;
				}
				default: {
					MxU32* surface = (MxU32*) ddsd.lpSurface;

					MxS32 pixel;
					if (!isOpaque) {
						if (isAlphaAvailable) {
							pixel = RGB8888_CREATE(0, 0, 0, 0);
						}
						else {
							pixel = RGB8888_CREATE(0xff, 0, 0xff, 0);
						} // Transparent pixel
					}
					else {
						pixel = isBlack ? RGB8888_CREATE(0, 0, 0, 0xff) : RGB8888_CREATE(0xff, 0xff, 0xff, 0xff);
					}

					surface[x + y * p_cursorBitmap->width] = pixel;
					break;
				}
				}
			}
		}

		newSurface->Unlock(ddsd.lpSurface);
		switch (bytesPerPixel) {
		case 1: {
			DDCOLORKEY colorkey;
			colorkey.dwColorSpaceHighValue = colorkey.dwColorSpaceLowValue = 0x10;
			newSurface->SetColorKey(DDCKEY_SRCBLT, &colorkey);
			break;
		}
		case 2: {
			DDCOLORKEY colorkey;
			colorkey.dwColorSpaceHighValue = RGB555_CREATE(0x1f, 0, 0x1f);
			colorkey.dwColorSpaceLowValue = RGB555_CREATE(0x1f, 0, 0x1f);
			newSurface->SetColorKey(DDCKEY_SRCBLT, &colorkey);
			break;
		}
		default: {
			if (!isAlphaAvailable) {
				DDCOLORKEY colorkey;
				colorkey.dwColorSpaceHighValue = RGB8888_CREATE(0xff, 0, 0xff, 0);
				colorkey.dwColorSpaceLowValue = RGB8888_CREATE(0xff, 0, 0xff, 0);
				newSurface->SetColorKey(DDCKEY_SRCBLT, &colorkey);
			}
			break;
		}
		}

		return newSurface;
	}

done:
	if (newSurface) {
		newSurface->Release();
	}

	return NULL;
}
