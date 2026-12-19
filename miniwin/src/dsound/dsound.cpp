#include "dsound_impl.h"
#include "miniwin.h"

#include <SDL3/SDL.h>

namespace
{
const ma_uint32 g_sampleRate = 44100;
const Uint32 g_pumpIntervalMs = 10;
const ma_uint32 g_pumpChunkFrames = 1024;
} // namespace

HRESULT DirectSoundCreate(LPGUID pcGuidDevice, LPDIRECTSOUND* ppDS, LPUNKNOWN pUnkOuter)
{
	if (!ppDS) {
		return DSERR_INVALIDPARAM;
	}

	*ppDS = new DirectSoundImpl();
	return DS_OK;
}

// --- DirectSoundImpl ---

DirectSoundImpl::DirectSoundImpl()
	: m_engineInit(false), m_channels(2), m_stream(NULL), m_pumpTimer(0), m_pumpTicks(0), m_pumpRemainder(0)
{
	m_mutex = SDL_CreateMutex();
}

DirectSoundImpl::~DirectSoundImpl()
{
	if (m_pumpTimer) {
		SDL_RemoveTimer(m_pumpTimer);
	}

	if (m_stream) {
		SDL_DestroyAudioStream(m_stream);
	}

	if (m_engineInit) {
		ma_engine_uninit(&m_engine);
	}

	SDL_DestroyMutex(m_mutex);
}

HRESULT DirectSoundImpl::CreateSoundBuffer(
	LPCDSBUFFERDESC pcDSBufferDesc,
	LPDIRECTSOUNDBUFFER* ppDSBuffer,
	LPUNKNOWN pUnkOuter
)
{
	if (!pcDSBufferDesc || !ppDSBuffer) {
		return DSERR_INVALIDPARAM;
	}

	*ppDSBuffer = NULL;

	if (pcDSBufferDesc->dwFlags & DSBCAPS_PRIMARYBUFFER) {
		*ppDSBuffer = new DirectSoundPrimaryBufferImpl(this, pcDSBufferDesc->dwFlags);
		return DS_OK;
	}

	return DSERR_INVALIDCALL;
}

HRESULT DirectSoundImpl::GetCaps(LPDSCAPS pDSCaps)
{
	if (!pDSCaps) {
		return DSERR_INVALIDPARAM;
	}

	DWORD size = pDSCaps->dwSize;
	SDL_zerop(pDSCaps);
	pDSCaps->dwSize = size;
	pDSCaps->dwMinSecondarySampleRate = 100;
	pDSCaps->dwMaxSecondarySampleRate = 100000;
	pDSCaps->dwPrimaryBuffers = 1;
	return DS_OK;
}

HRESULT DirectSoundImpl::SetCooperativeLevel(HWND hwnd, DWORD dwLevel)
{
	return DS_OK;
}

ma_engine* DirectSoundImpl::GetEngine()
{
	if (m_engineInit) {
		return &m_engine;
	}

	ma_engine_config config = ma_engine_config_init();
	config.noDevice = MA_TRUE;
	config.channels = m_channels;
	config.sampleRate = g_sampleRate;

	if (ma_engine_init(&config, &m_engine) != MA_SUCCESS) {
		MINIWIN_ERROR("Failed to initialize the audio engine");
		return NULL;
	}

	m_engineInit = true;

	SDL_AudioSpec spec;
	SDL_zero(spec);
	spec.freq = g_sampleRate;
	spec.format = SDL_AUDIO_F32;
	spec.channels = m_channels;

	m_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &AudioStreamCallback, this);
	if (m_stream) {
		SDL_ResumeAudioDevice(SDL_GetAudioStreamDevice(m_stream));
	}
	else {
		SDL_LogError(
			SDL_LOG_CATEGORY_APPLICATION,
			"Failed to open default audio device for playback: %s",
			SDL_GetError()
		);

		m_pumpTicks = SDL_GetTicksNS();
		m_pumpTimer = SDL_AddTimer(g_pumpIntervalMs, &PumpCallback, this);
	}

	return &m_engine;
}

void DirectSoundImpl::SetChannels(ma_uint32 channels)
{
	if (!m_engineInit && (channels == 1 || channels == 2)) {
		m_channels = channels;
	}
}

void DirectSoundImpl::Render(ma_uint32 frameCount, SDL_AudioStream* stream)
{
	size_t samples = (size_t) frameCount * m_channels;
	if (m_mixBuffer.size() < samples) {
		m_mixBuffer.resize(samples);
	}

	ma_uint64 framesRead = 0;
	if (ma_engine_read_pcm_frames(&m_engine, m_mixBuffer.data(), frameCount, &framesRead) == MA_SUCCESS && stream) {
		SDL_PutAudioStreamData(stream, m_mixBuffer.data(), (int) (framesRead * m_channels * sizeof(float)));
	}
}

void SDLCALL
DirectSoundImpl::AudioStreamCallback(void* userdata, SDL_AudioStream* stream, int additionalAmount, int totalAmount)
{
	DirectSoundImpl* ds = (DirectSoundImpl*) userdata;
	ma_uint32 frameCount = (ma_uint32) additionalAmount / (ds->m_channels * sizeof(float));

	if (frameCount > 0) {
		ds->Render(frameCount, stream);
	}
}

Uint32 SDLCALL DirectSoundImpl::PumpCallback(void* userdata, SDL_TimerID timerID, Uint32 interval)
{
	DirectSoundImpl* ds = (DirectSoundImpl*) userdata;

	Uint64 now = SDL_GetTicksNS();
	Uint64 elapsed = now - ds->m_pumpTicks;
	ds->m_pumpTicks = now;

	Uint64 scaled = elapsed * g_sampleRate + ds->m_pumpRemainder;
	Uint64 frames = scaled / SDL_NS_PER_SECOND;
	ds->m_pumpRemainder = scaled % SDL_NS_PER_SECOND;
	frames = SDL_min(frames, (Uint64) g_sampleRate);

	while (frames > 0) {
		ma_uint32 count = (ma_uint32) SDL_min(frames, (Uint64) g_pumpChunkFrames);
		ds->Render(count, NULL);
		frames -= count;
	}

	return interval;
}

// --- DirectSoundPrimaryBufferImpl ---

DirectSoundPrimaryBufferImpl::DirectSoundPrimaryBufferImpl(DirectSoundImpl* ds, DWORD flags) : m_ds(ds), m_flags(flags)
{
	m_ds->AddRef();
}

DirectSoundPrimaryBufferImpl::~DirectSoundPrimaryBufferImpl()
{
	m_ds->Release();
}

HRESULT DirectSoundPrimaryBufferImpl::QueryInterface(const GUID& riid, void** ppvObject)
{
	if (!ppvObject) {
		return DSERR_INVALIDPARAM;
	}

	*ppvObject = NULL;
	return DSERR_NOINTERFACE;
}

HRESULT DirectSoundPrimaryBufferImpl::GetCurrentPosition(LPDWORD lpdwCurrentPlayCursor, LPDWORD lpdwCurrentWriteCursor)
{
	return DSERR_INVALIDCALL;
}

HRESULT DirectSoundPrimaryBufferImpl::GetFrequency(LPDWORD lpdwFrequency)
{
	return DSERR_CONTROLUNAVAIL;
}

HRESULT DirectSoundPrimaryBufferImpl::GetStatus(LPDWORD lpdwStatus)
{
	if (!lpdwStatus) {
		return DSERR_INVALIDPARAM;
	}

	*lpdwStatus = DSBSTATUS_PLAYING | DSBSTATUS_LOOPING;
	return DS_OK;
}

HRESULT DirectSoundPrimaryBufferImpl::Lock(
	DWORD dwOffset,
	DWORD dwBytes,
	LPVOID* ppvAudioPtr1,
	LPDWORD pdwAudioBytes1,
	LPVOID* ppvAudioPtr2,
	LPDWORD pdwAudioBytes2,
	DWORD dwFlags
)
{
	return DSERR_INVALIDCALL;
}

HRESULT DirectSoundPrimaryBufferImpl::Play(DWORD dwReserved1, DWORD dwPriority, DWORD dwFlags)
{
	return DS_OK;
}

HRESULT DirectSoundPrimaryBufferImpl::SetCurrentPosition(DWORD dwNewPosition)
{
	return DSERR_INVALIDCALL;
}

HRESULT DirectSoundPrimaryBufferImpl::SetFormat(LPCWAVEFORMATEX pcfxFormat)
{
	if (!pcfxFormat) {
		return DSERR_INVALIDPARAM;
	}

	SDL_LockMutex(m_ds->m_mutex);
	m_ds->SetChannels(pcfxFormat->nChannels);
	SDL_UnlockMutex(m_ds->m_mutex);
	return DS_OK;
}

HRESULT DirectSoundPrimaryBufferImpl::SetVolume(LONG lVolume)
{
	return DS_OK;
}

HRESULT DirectSoundPrimaryBufferImpl::SetFrequency(DWORD dwFrequency)
{
	return DSERR_CONTROLUNAVAIL;
}

HRESULT DirectSoundPrimaryBufferImpl::Stop()
{
	return DS_OK;
}

HRESULT DirectSoundPrimaryBufferImpl::Unlock(
	LPVOID pvAudioPtr1,
	DWORD dwAudioBytes1,
	LPVOID pvAudioPtr2,
	DWORD dwAudioBytes2
)
{
	return DSERR_INVALIDCALL;
}

HRESULT DirectSoundPrimaryBufferImpl::Restore()
{
	return DS_OK;
}
