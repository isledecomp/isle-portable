#pragma once

#include "miniwin/ddraw.h"

// --- GUIDs ---
DEFINE_GUID(IID_IDirect3D2, 0x6aae1ec1, 0x662a, 0x11d0, 0x88, 0x9d, 0x00, 0xaa, 0x00, 0xbb, 0xb7, 0x6a);

// --- Enums ---
typedef DWORD DDBitDepths;
#define DDBD_8 0x800
#define DDBD_16 0x400
#define DDBD_24 0x200
#define DDBD_32 0x100

typedef DWORD D3DDeviceDescFlags;
#define D3DDD_DEVICEZBUFFERBITDEPTH 0x100

typedef DWORD D3DPShadeCaps;
#define D3DPSHADECAPS_ALPHAFLATBLEND 0x1000

typedef DWORD D3DPTextureCaps;
#define D3DPTEXTURECAPS_PERSPECTIVE 1

typedef DWORD D3DPTextureFilterCaps;
#define D3DPTFILTERCAPS_LINEAR 2

typedef DWORD D3DCOLORMODEL;
#define D3DCOLOR_NONE 0
#define D3DCOLOR_RGB 1
#define D3DCOLOR_MONO 2

// --- Typedefs ---
typedef float D3DVALUE, *LPD3DVALUE;

// --- Structs ---
struct D3DVECTOR {
	float x, y, z;
};

struct D3DDEVICEDESC {
	D3DDeviceDescFlags dwFlags;
	DDBitDepths dwDeviceZBufferBitDepth;
	D3DCOLORMODEL dcmColorModel; // D3DCOLOR_* Bit flag, but Isle think it's an enum
	DDBitDepths dwDeviceRenderBitDepth;
	struct {
		D3DPShadeCaps dwShadeCaps;
		D3DPTextureCaps dwTextureCaps;
		D3DPTextureFilterCaps dwTextureFilterCaps;
	} dpcTriCaps;
};
typedef D3DDEVICEDESC* LPD3DDEVICEDESC;

struct IDirect3DDevice2 : virtual public IUnknown {};

typedef HRESULT (*LPD3DENUMDEVICESCALLBACK)(LPGUID, LPSTR, LPSTR, LPD3DDEVICEDESC, LPD3DDEVICEDESC, LPVOID);
struct IDirect3D2 : virtual public IUnknown {
	virtual HRESULT CreateDevice(
		const GUID& guid,
		IDirectDrawSurface* pBackBuffer,
		IDirect3DDevice2** ppDirect3DDevice
	) = 0;
	virtual HRESULT EnumDevices(LPD3DENUMDEVICESCALLBACK cb, void* ctx) = 0;
};
typedef IDirect3D2* LPDIRECT3D2;
