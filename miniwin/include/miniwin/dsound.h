#pragma once

#include "miniwin/d3d.h"
#include "miniwin/mmsystem.h"
#include "miniwin/windows.h"

// --- GUIDs ---
DEFINE_GUID(IID_IDirectSound3DListener, 0x279AFA84, 0x4981, 0x11CE, 0xA5, 0x21, 0x00, 0x20, 0xAF, 0x0B, 0xE5, 0x60);
DEFINE_GUID(IID_IDirectSound3DBuffer, 0x279AFA86, 0x4981, 0x11CE, 0xA5, 0x21, 0x00, 0x20, 0xAF, 0x0B, 0xE5, 0x60);

// --- Defines and Macros ---
#define _FACDS 0x878
#define MAKE_DSHRESULT(code) MAKE_HRESULT(1, _FACDS, code)

#define DS_OK S_OK
#define DSERR_GENERIC MAKE_HRESULT(1, 0, 0x4005)
#define DSERR_INVALIDPARAM MAKE_HRESULT(1, 7, 0x57)
#define DSERR_OUTOFMEMORY MAKE_HRESULT(1, 7, 0xE)
#define DSERR_NOINTERFACE ((HRESULT) E_NOINTERFACE)
#define DSERR_CONTROLUNAVAIL MAKE_DSHRESULT(30)
#define DSERR_BADFORMAT MAKE_DSHRESULT(100)
#define DSERR_INVALIDCALL MAKE_DSHRESULT(50)

#define DSSCL_NORMAL 0x00000001
#define DSSCL_PRIORITY 0x00000002

#define DSBCAPS_PRIMARYBUFFER 0x00000001
#define DSBCAPS_STATIC 0x00000002
#define DSBCAPS_LOCHARDWARE 0x00000004
#define DSBCAPS_LOCSOFTWARE 0x00000008
#define DSBCAPS_CTRL3D 0x00000010
#define DSBCAPS_CTRLFREQUENCY 0x00000020
#define DSBCAPS_CTRLPAN 0x00000040
#define DSBCAPS_CTRLVOLUME 0x00000080

#define DSBPLAY_LOOPING 0x00000001

#define DSBSTATUS_PLAYING 0x00000001
#define DSBSTATUS_BUFFERLOST 0x00000002
#define DSBSTATUS_LOOPING 0x00000004

#define DS3DMODE_NORMAL 0x00000000
#define DS3DMODE_HEADRELATIVE 0x00000001
#define DS3DMODE_DISABLE 0x00000002

#define DS3D_IMMEDIATE 0x00000000
#define DS3D_DEFERRED 0x00000001

#define DSBVOLUME_MIN -10000
#define DSBVOLUME_MAX 0

#define DSBFREQUENCY_ORIGINAL 0

// --- Typedefs ---
typedef struct IDirectSound* LPDIRECTSOUND;
typedef struct IDirectSoundBuffer* LPDIRECTSOUNDBUFFER;
typedef struct IDirectSound3DListener* LPDIRECTSOUND3DLISTENER;
typedef struct IDirectSound3DBuffer* LPDIRECTSOUND3DBUFFER;
typedef IUnknown* LPUNKNOWN;

// --- Structs ---
struct DSCAPS {
	DWORD dwSize;
	DWORD dwFlags;
	DWORD dwMinSecondarySampleRate;
	DWORD dwMaxSecondarySampleRate;
	DWORD dwPrimaryBuffers;
	DWORD dwMaxHwMixingAllBuffers;
	DWORD dwMaxHwMixingStaticBuffers;
	DWORD dwMaxHwMixingStreamingBuffers;
	DWORD dwFreeHwMixingAllBuffers;
	DWORD dwFreeHwMixingStaticBuffers;
	DWORD dwFreeHwMixingStreamingBuffers;
	DWORD dwMaxHw3DAllBuffers;
	DWORD dwMaxHw3DStaticBuffers;
	DWORD dwMaxHw3DStreamingBuffers;
	DWORD dwFreeHw3DAllBuffers;
	DWORD dwFreeHw3DStaticBuffers;
	DWORD dwFreeHw3DStreamingBuffers;
	DWORD dwTotalHwMemBytes;
	DWORD dwFreeHwMemBytes;
	DWORD dwMaxContigFreeHwMemBytes;
	DWORD dwUnlockTransferRateHwBuffers;
	DWORD dwPlayCpuOverheadSwBuffers;
	DWORD dwReserved1;
	DWORD dwReserved2;
};
typedef DSCAPS* LPDSCAPS;

struct DSBUFFERDESC {
	DWORD dwSize;
	DWORD dwFlags;
	DWORD dwBufferBytes;
	DWORD dwReserved;
	LPWAVEFORMATEX lpwfxFormat;
};
typedef DSBUFFERDESC* LPDSBUFFERDESC;
typedef const DSBUFFERDESC* LPCDSBUFFERDESC;

// --- Interfaces ---
struct IDirectSoundBuffer : virtual public IUnknown {
	virtual HRESULT GetCurrentPosition(LPDWORD lpdwCurrentPlayCursor, LPDWORD lpdwCurrentWriteCursor) = 0;
	virtual HRESULT GetFrequency(LPDWORD lpdwFrequency) = 0;
	virtual HRESULT GetStatus(LPDWORD lpdwStatus) = 0;
	virtual HRESULT Lock(
		DWORD dwOffset,
		DWORD dwBytes,
		LPVOID* ppvAudioPtr1,
		LPDWORD pdwAudioBytes1,
		LPVOID* ppvAudioPtr2,
		LPDWORD pdwAudioBytes2,
		DWORD dwFlags
	) = 0;
	virtual HRESULT Play(DWORD dwReserved1, DWORD dwPriority, DWORD dwFlags) = 0;
	virtual HRESULT SetCurrentPosition(DWORD dwNewPosition) = 0;
	virtual HRESULT SetFormat(LPCWAVEFORMATEX pcfxFormat) = 0;
	virtual HRESULT SetVolume(LONG lVolume) = 0;
	virtual HRESULT SetFrequency(DWORD dwFrequency) = 0;
	virtual HRESULT Stop() = 0;
	virtual HRESULT Unlock(LPVOID pvAudioPtr1, DWORD dwAudioBytes1, LPVOID pvAudioPtr2, DWORD dwAudioBytes2) = 0;
	virtual HRESULT Restore() = 0;
};

struct IDirectSound3DBuffer : virtual public IUnknown {
	virtual HRESULT GetMode(LPDWORD pdwMode) = 0;
	virtual HRESULT SetConeOutsideVolume(LONG lConeOutsideVolume, DWORD dwApply) = 0;
	virtual HRESULT SetMaxDistance(D3DVALUE flMaxDistance, DWORD dwApply) = 0;
	virtual HRESULT SetMinDistance(D3DVALUE flMinDistance, DWORD dwApply) = 0;
	virtual HRESULT SetMode(DWORD dwMode, DWORD dwApply) = 0;
	virtual HRESULT SetPosition(D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply) = 0;
};

struct IDirectSound3DListener : virtual public IUnknown {
	virtual HRESULT SetDistanceFactor(D3DVALUE flDistanceFactor, DWORD dwApply) = 0;
	virtual HRESULT SetOrientation(
		D3DVALUE xFront,
		D3DVALUE yFront,
		D3DVALUE zFront,
		D3DVALUE xTop,
		D3DVALUE yTop,
		D3DVALUE zTop,
		DWORD dwApply
	) = 0;
	virtual HRESULT SetPosition(D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply) = 0;
	virtual HRESULT SetRolloffFactor(D3DVALUE flRolloffFactor, DWORD dwApply) = 0;
	virtual HRESULT SetVelocity(D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply) = 0;
	virtual HRESULT CommitDeferredSettings() = 0;
};

struct IDirectSound : virtual public IUnknown {
	virtual HRESULT CreateSoundBuffer(
		LPCDSBUFFERDESC pcDSBufferDesc,
		LPDIRECTSOUNDBUFFER* ppDSBuffer,
		LPUNKNOWN pUnkOuter
	) = 0;
	virtual HRESULT GetCaps(LPDSCAPS pDSCaps) = 0;
	virtual HRESULT SetCooperativeLevel(HWND hwnd, DWORD dwLevel) = 0;
};

// --- Functions ---
HRESULT DirectSoundCreate(LPGUID pcGuidDevice, LPDIRECTSOUND* ppDS, LPUNKNOWN pUnkOuter);
