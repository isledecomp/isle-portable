#pragma once

#include "miniwin/dsound.h"

#include <SDL3/SDL.h>
#include <miniaudio.h>
#include <vector>

struct DirectSoundImpl;

struct DirectSoundPrimaryBufferImpl : public IDirectSoundBuffer {
	DirectSoundPrimaryBufferImpl(DirectSoundImpl* ds, DWORD flags);
	~DirectSoundPrimaryBufferImpl() override;

	// IUnknown interface
	HRESULT QueryInterface(const GUID& riid, void** ppvObject) override;

	// IDirectSoundBuffer interface
	HRESULT GetCurrentPosition(LPDWORD lpdwCurrentPlayCursor, LPDWORD lpdwCurrentWriteCursor) override;
	HRESULT GetFrequency(LPDWORD lpdwFrequency) override;
	HRESULT GetStatus(LPDWORD lpdwStatus) override;
	HRESULT Lock(
		DWORD dwOffset,
		DWORD dwBytes,
		LPVOID* ppvAudioPtr1,
		LPDWORD pdwAudioBytes1,
		LPVOID* ppvAudioPtr2,
		LPDWORD pdwAudioBytes2,
		DWORD dwFlags
	) override;
	HRESULT Play(DWORD dwReserved1, DWORD dwPriority, DWORD dwFlags) override;
	HRESULT SetCurrentPosition(DWORD dwNewPosition) override;
	HRESULT SetFormat(LPCWAVEFORMATEX pcfxFormat) override;
	HRESULT SetVolume(LONG lVolume) override;
	HRESULT SetFrequency(DWORD dwFrequency) override;
	HRESULT Stop() override;
	HRESULT Unlock(LPVOID pvAudioPtr1, DWORD dwAudioBytes1, LPVOID pvAudioPtr2, DWORD dwAudioBytes2) override;
	HRESULT Restore() override;

private:
	DirectSoundImpl* m_ds;
	DWORD m_flags;
};

struct DirectSoundImpl : public IDirectSound {
	DirectSoundImpl();
	~DirectSoundImpl() override;

	// IDirectSound interface
	HRESULT CreateSoundBuffer(LPCDSBUFFERDESC pcDSBufferDesc, LPDIRECTSOUNDBUFFER* ppDSBuffer, LPUNKNOWN pUnkOuter)
		override;
	HRESULT GetCaps(LPDSCAPS pDSCaps) override;
	HRESULT SetCooperativeLevel(HWND hwnd, DWORD dwLevel) override;

	ma_engine* GetEngine();
	void SetChannels(ma_uint32 channels);

	SDL_Mutex* m_mutex;

private:
	void Render(ma_uint32 frameCount, SDL_AudioStream* stream);
	static void SDLCALL
	AudioStreamCallback(void* userdata, SDL_AudioStream* stream, int additionalAmount, int totalAmount);
	static Uint32 SDLCALL PumpCallback(void* userdata, SDL_TimerID timerID, Uint32 interval);

	ma_engine m_engine;
	bool m_engineInit;
	ma_uint32 m_channels;
	SDL_AudioStream* m_stream;
	SDL_TimerID m_pumpTimer;
	Uint64 m_pumpTicks;
	Uint64 m_pumpRemainder;
	std::vector<float> m_mixBuffer;
};
