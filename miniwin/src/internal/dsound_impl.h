#pragma once

#include "miniwin/dsound.h"

#include <SDL3/SDL.h>
#include <miniaudio.h>
#include <vector>

struct DirectSoundImpl;
struct DirectSoundBufferImpl;

struct DS3DListenerParams {
	float position[3];
	float velocity[3];
	float front[3];
	float top[3];
	float distanceFactor;
	float rolloffFactor;
};

struct DS3DBufferParams {
	float position[3];
	float minDistance;
	float maxDistance;
	DWORD mode;
	LONG coneOutsideVolume;
};

struct DirectSoundBufferSource {
	ma_data_source_base m_base;
	DirectSoundBufferImpl* m_buffer;
};

struct DirectSoundBufferImpl : public IDirectSoundBuffer {
	DirectSoundBufferImpl(DirectSoundImpl* ds, DWORD flags);
	~DirectSoundBufferImpl() override;
	HRESULT Init(LPCDSBUFFERDESC desc);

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

	bool Is3D() const { return m_spatialized; }
	void BeforeMix();
	void AfterMix();
	void Apply3D(const DS3DListenerParams& listener);
	void UpdatePan(const DS3DListenerParams& listener);
	void SetRolloff(float rolloff);

	DS3DBufferParams m_3d;
	DS3DBufferParams m_3dDeferred;
	bool m_3dDirty;

private:
	ma_uint32 WriteCursorFrame() const;
	DWORD FrameToPosition(ma_uint32 frame) const;
	static ma_result OnRead(
		ma_data_source* pDataSource,
		void* pFramesOut,
		ma_uint64 frameCount,
		ma_uint64* pFramesRead
	);
	static ma_result OnSeek(ma_data_source* pDataSource, ma_uint64 frameIndex);
	static ma_result OnGetDataFormat(
		ma_data_source* pDataSource,
		ma_format* pFormat,
		ma_uint32* pChannels,
		ma_uint32* pSampleRate,
		ma_channel* pChannelMap,
		size_t channelMapCap
	);
	ma_uint64 Read(float* out, ma_uint64 frameCount);
	void ConvertFrames(float* out, ma_uint32 pos, ma_uint32 count, bool silent, float* gain, const float* step);

	static const ma_data_source_vtable g_vtable;

	DirectSoundImpl* m_ds;
	DWORD m_flags;
	bool m_spatialized;
	WAVEFORMATEX m_format;
	Uint8* m_data;
	DWORD m_size;
	ma_uint32 m_bytesPerFrame;
	ma_uint32 m_frameCount;
	DWORD m_halfBytes;
	ma_uint32 m_halfFrames;
	ma_uint32 m_outChannels;
	DirectSoundBufferSource m_source;
	ma_sound m_sound;
	bool m_sourceInit;
	bool m_soundInit;
	DWORD m_frequency;

	ma_uint32 m_cursor;
	ma_uint64 m_readFrames;
	ma_uint64 m_queued;
	ma_uint32 m_played;
	ma_uint32 m_seek;
	bool m_flush;
	bool m_startPending;
	bool m_ended;
	ma_uint32 m_tailSilent;
	bool m_looping;
	bool m_playing;
	bool m_ring;
	bool m_fresh[2];
	float m_targetGain[2];
	bool m_snapGain;
	float m_gain[2];
};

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

struct DirectSound3DBufferImpl : public IDirectSound3DBuffer {
	DirectSound3DBufferImpl(DirectSoundImpl* ds, DirectSoundBufferImpl* buffer);
	~DirectSound3DBufferImpl() override;

	// IDirectSound3DBuffer interface
	HRESULT GetMode(LPDWORD pdwMode) override;
	HRESULT SetConeOutsideVolume(LONG lConeOutsideVolume, DWORD dwApply) override;
	HRESULT SetMaxDistance(D3DVALUE flMaxDistance, DWORD dwApply) override;
	HRESULT SetMinDistance(D3DVALUE flMinDistance, DWORD dwApply) override;
	HRESULT SetMode(DWORD dwMode, DWORD dwApply) override;
	HRESULT SetPosition(D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply) override;

private:
	void Commit(DWORD dwApply);

	DirectSoundImpl* m_ds;
	DirectSoundBufferImpl* m_buffer;
};

struct DirectSound3DListenerImpl : public IDirectSound3DListener {
	DirectSound3DListenerImpl(DirectSoundImpl* ds, IDirectSoundBuffer* primary);
	~DirectSound3DListenerImpl() override;

	// IDirectSound3DListener interface
	HRESULT SetDistanceFactor(D3DVALUE flDistanceFactor, DWORD dwApply) override;
	HRESULT SetOrientation(
		D3DVALUE xFront,
		D3DVALUE yFront,
		D3DVALUE zFront,
		D3DVALUE xTop,
		D3DVALUE yTop,
		D3DVALUE zTop,
		DWORD dwApply
	) override;
	HRESULT SetPosition(D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply) override;
	HRESULT SetRolloffFactor(D3DVALUE flRolloffFactor, DWORD dwApply) override;
	HRESULT SetVelocity(D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply) override;
	HRESULT CommitDeferredSettings() override;

private:
	void Commit(DWORD dwApply);

	DirectSoundImpl* m_ds;
	IDirectSoundBuffer* m_primary;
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
	void SetVolume(float volume);
	void Set3D(bool enabled) { m_3d = enabled; }
	bool Is3D() const { return m_3d; }
	void Register(DirectSoundBufferImpl* buffer);
	void Unregister(DirectSoundBufferImpl* buffer);
	void AddSource(DirectSoundBufferImpl* buffer);
	void RemoveSource(DirectSoundBufferImpl* buffer);
	void Commit();

	SDL_Mutex* m_mutex;
	DS3DListenerParams m_listener;
	DS3DListenerParams m_listenerDeferred;
	bool m_listenerDirty;

private:
	void ApplyListener();
	void Render(ma_uint32 frameCount, SDL_AudioStream* stream);
	static void SDLCALL
	AudioStreamCallback(void* userdata, SDL_AudioStream* stream, int additionalAmount, int totalAmount);
	static Uint32 SDLCALL PumpCallback(void* userdata, SDL_TimerID timerID, Uint32 interval);

	ma_engine m_engine;
	bool m_engineInit;
	ma_uint32 m_channels;
	float m_volume;
	float m_speedOfSound;
	bool m_3d;
	SDL_AudioStream* m_stream;
	SDL_TimerID m_pumpTimer;
	Uint64 m_pumpTicks;
	Uint64 m_pumpRemainder;
	std::vector<float> m_mixBuffer;
	std::vector<DirectSoundBufferImpl*> m_buffers;
	std::vector<DirectSoundBufferImpl*> m_sources;
};
