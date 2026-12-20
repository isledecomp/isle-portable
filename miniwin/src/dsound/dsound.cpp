#include "dsound_impl.h"
#include "miniwin.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <new>
#include <utility>

namespace
{
// Upscaling everything to 44.1KHz, since we have various sample rates throughout the game.
const ma_uint32 g_sampleRate = 44100;
const ma_uint32 g_noSeek = 0xffffffff;
const Uint32 g_pumpIntervalMs = 10;
const ma_uint32 g_pumpChunkFrames = 1024;

struct MixerLock {
	MixerLock(SDL_Mutex* p_mutex) : m_mutex(p_mutex) { SDL_LockMutex(m_mutex); }
	~MixerLock() { SDL_UnlockMutex(m_mutex); }
	SDL_Mutex* m_mutex;
};

bool IsEqualGuid(const GUID& p_a, const GUID& p_b)
{
	return SDL_memcmp(&p_a, &p_b, sizeof(GUID)) == 0;
}

// Convert DSOUND attenutation units to linear miniaudio volume
float VolumeToLinear(LONG p_volume)
{
	if (p_volume <= DSBVOLUME_MIN) {
		return 0.0f;
	}

	if (p_volume >= DSBVOLUME_MAX) {
		return 1.0f;
	}

	return powf(10.0f, (float) p_volume / 2000.0f);
}

float Dot(const float* p_a, const float* p_b)
{
	return p_a[0] * p_b[0] + p_a[1] * p_b[1] + p_a[2] * p_b[2];
}

void Cross(const float* p_a, const float* p_b, float* p_out)
{
	p_out[0] = p_a[1] * p_b[2] - p_a[2] * p_b[1];
	p_out[1] = p_a[2] * p_b[0] - p_a[0] * p_b[2];
	p_out[2] = p_a[0] * p_b[1] - p_a[1] * p_b[0];
}

float FrequencyToPitch(DWORD p_frequency, DWORD p_sampleRate)
{
	return ((float) p_frequency + 0.0005f * g_sampleRate) / (float) p_sampleRate;
}

void Set3(float* p_out, float p_x, float p_y, float p_z)
{
	p_out[0] = p_x;
	p_out[1] = p_y;
	p_out[2] = p_z;
}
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
	: m_listenerDirty(false), m_engineInit(false), m_channels(2), m_volume(1.0f), m_speedOfSound(343.3f), m_3d(false),
	  m_stream(NULL), m_pumpTimer(0), m_pumpTicks(0), m_pumpRemainder(0)
{
	m_mutex = SDL_CreateMutex();

	SDL_zero(m_listener);
	Set3(m_listener.front, 0.0f, 0.0f, 1.0f);
	Set3(m_listener.top, 0.0f, 1.0f, 0.0f);
	m_listener.distanceFactor = 1.0f;
	m_listener.rolloffFactor = 1.0f;
	m_listenerDeferred = m_listener;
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
		SDL_LockMutex(m_mutex);
		if (pcDSBufferDesc->dwFlags & DSBCAPS_CTRL3D) {
			m_3d = true;
		}
		SDL_UnlockMutex(m_mutex);

		*ppDSBuffer = new DirectSoundPrimaryBufferImpl(this, pcDSBufferDesc->dwFlags);
		return DS_OK;
	}

	DirectSoundBufferImpl* buffer = new DirectSoundBufferImpl(this, pcDSBufferDesc->dwFlags);
	HRESULT result = buffer->Init(pcDSBufferDesc);
	if (result != DS_OK) {
		buffer->Release();
		return result;
	}

	*ppDSBuffer = buffer;
	return DS_OK;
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
	pDSCaps->dwMaxHw3DAllBuffers = 0;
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
	ma_engine_set_volume(&m_engine, m_volume);
	m_speedOfSound = ma_spatializer_listener_get_speed_of_sound(&m_engine.listeners[0]);
	ApplyListener();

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

void DirectSoundImpl::SetVolume(float volume)
{
	m_volume = volume;
	if (m_engineInit) {
		ma_engine_set_volume(&m_engine, m_volume);
	}
}

void DirectSoundImpl::Register(DirectSoundBufferImpl* buffer)
{
	m_buffers.push_back(buffer);
}

void DirectSoundImpl::Unregister(DirectSoundBufferImpl* buffer)
{
	m_buffers.erase(std::remove(m_buffers.begin(), m_buffers.end(), buffer), m_buffers.end());
}

void DirectSoundImpl::AddSource(DirectSoundBufferImpl* buffer)
{
	m_sources.push_back(buffer);
}

void DirectSoundImpl::RemoveSource(DirectSoundBufferImpl* buffer)
{
	m_sources.erase(std::remove(m_sources.begin(), m_sources.end(), buffer), m_sources.end());
}

void DirectSoundImpl::Commit()
{
	m_listener = m_listenerDeferred;
	m_listenerDirty = false;

	for (DirectSoundBufferImpl* buffer : m_buffers) {
		if (buffer->m_3dDirty) {
			buffer->m_3d = buffer->m_3dDeferred;
			buffer->m_3dDirty = false;
			buffer->Apply3D(m_listener);
		}
	}

	if (GetEngine()) {
		ApplyListener();
	}
}

void DirectSoundImpl::ApplyListener()
{
	const DS3DListenerParams& l = m_listener;

	// miniaudio expects the right-handed OpenGL coordinate system, while LEGO Island
	// uses DirectX' left-handed system. The Z-axis needs to be inverted.
	ma_engine_listener_set_position(&m_engine, 0, l.position[0], l.position[1], -l.position[2]);
	ma_engine_listener_set_direction(&m_engine, 0, l.front[0], l.front[1], -l.front[2]);
	ma_engine_listener_set_world_up(&m_engine, 0, l.top[0], l.top[1], -l.top[2]);
	ma_engine_listener_set_velocity(&m_engine, 0, l.velocity[0], l.velocity[1], -l.velocity[2]);

	if (l.distanceFactor > 0.0f) {
		ma_spatializer_listener_set_speed_of_sound(&m_engine.listeners[0], m_speedOfSound / l.distanceFactor);
	}

	for (DirectSoundBufferImpl* buffer : m_buffers) {
		buffer->SetRolloff(l.rolloffFactor);
		buffer->UpdatePan(l);
	}
}

void DirectSoundImpl::Render(ma_uint32 frameCount, SDL_AudioStream* stream)
{
	size_t samples = (size_t) frameCount * m_channels;
	if (m_mixBuffer.size() < samples) {
		m_mixBuffer.resize(samples);
	}

	SDL_LockMutex(m_mutex);
	for (DirectSoundBufferImpl* buffer : m_sources) {
		buffer->BeforeMix();
	}

	ma_uint64 framesRead = 0;
	ma_result result = ma_engine_read_pcm_frames(&m_engine, m_mixBuffer.data(), frameCount, &framesRead);

	for (DirectSoundBufferImpl* buffer : m_sources) {
		buffer->AfterMix();
	}
	SDL_UnlockMutex(m_mutex);

	if (result == MA_SUCCESS && stream) {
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

	if (IsEqualGuid(riid, IID_IDirectSound3DListener) && (m_flags & DSBCAPS_CTRL3D)) {
		*ppvObject = static_cast<IDirectSound3DListener*>(new DirectSound3DListenerImpl(m_ds, this));
		return DS_OK;
	}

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

	MixerLock lock(m_ds->m_mutex);
	m_ds->SetChannels(pcfxFormat->nChannels);
	return DS_OK;
}

HRESULT DirectSoundPrimaryBufferImpl::SetVolume(LONG lVolume)
{
	if (!(m_flags & DSBCAPS_CTRLVOLUME)) {
		return DSERR_CONTROLUNAVAIL;
	}

	MixerLock lock(m_ds->m_mutex);
	m_ds->SetVolume(VolumeToLinear(lVolume));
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

// --- DirectSoundBufferImpl ---

const ma_data_source_vtable DirectSoundBufferImpl::g_vtable = {
	&DirectSoundBufferImpl::OnRead,
	&DirectSoundBufferImpl::OnSeek,
	&DirectSoundBufferImpl::OnGetDataFormat,
	NULL,
	NULL,
	NULL,
	MA_DATA_SOURCE_SELF_MANAGED_RANGE_AND_LOOP_POINT
};

DirectSoundBufferImpl::DirectSoundBufferImpl(DirectSoundImpl* ds, DWORD flags)
	: m_3dDirty(false), m_ds(ds), m_flags(flags), m_spatialized(false), m_data(NULL), m_size(0), m_bytesPerFrame(0),
	  m_frameCount(0), m_halfBytes(0), m_halfFrames(0), m_outChannels(0), m_sourceInit(false), m_soundInit(false),
	  m_frequency(0), m_cursor(0), m_readFrames(0), m_queued(0), m_played(0), m_seek(g_noSeek), m_flush(false),
	  m_startPending(false), m_ended(false), m_tailSilent(0), m_looping(false), m_playing(false), m_ring(false)
{
	m_ds->AddRef();

	SDL_zero(m_format);
	SDL_zero(m_source);
	m_source.m_buffer = this;

	m_fresh[0] = false;
	m_fresh[1] = false;
	m_targetGain[0] = 1.0f;
	m_targetGain[1] = 1.0f;
	m_snapGain = true;
	m_gain[0] = m_gain[1] = 1.0f;

	SDL_zero(m_3d);
	m_3d.minDistance = 1.0f;
	m_3d.maxDistance = 1000000000.0f;
	m_3d.mode = DS3DMODE_NORMAL;
	m_3dDeferred = m_3d;
}

DirectSoundBufferImpl::~DirectSoundBufferImpl()
{
	if (m_soundInit) {
		SDL_LockMutex(m_ds->m_mutex);
		m_ds->RemoveSource(this);
		if (m_spatialized) {
			m_ds->Unregister(this);
		}
		SDL_UnlockMutex(m_ds->m_mutex);
		ma_sound_uninit(&m_sound);
	}

	if (m_sourceInit) {
		ma_data_source_uninit(&m_source.m_base);
	}

	delete[] m_data;
	m_ds->Release();
}

HRESULT DirectSoundBufferImpl::Init(LPCDSBUFFERDESC desc)
{
	const WAVEFORMATEX* format = desc->lpwfxFormat;
	if (!format || format->wFormatTag != WAVE_FORMAT_PCM ||
		(format->wBitsPerSample != 8 && format->wBitsPerSample != 16) ||
		(format->nChannels != 1 && format->nChannels != 2) || format->nSamplesPerSec == 0) {
		return DSERR_BADFORMAT;
	}

	m_format = *format;
	m_format.cbSize = 0;
	m_bytesPerFrame = format->nChannels * (format->wBitsPerSample / 8);

	if (desc->dwBufferBytes < m_bytesPerFrame) {
		return DSERR_INVALIDPARAM;
	}

	m_size = desc->dwBufferBytes;
	m_frameCount = m_size / m_bytesPerFrame;
	m_halfBytes = m_size / 2;
	m_halfFrames = m_halfBytes / m_bytesPerFrame;
	m_frequency = format->nSamplesPerSec;

	m_data = new (std::nothrow) Uint8[m_size];
	if (!m_data) {
		return DSERR_OUTOFMEMORY;
	}

	SDL_memset(m_data, format->wBitsPerSample == 8 ? 0x80 : 0, m_size);

	SDL_LockMutex(m_ds->m_mutex);

	HRESULT result = DSERR_GENERIC;
	ma_engine* engine = m_ds->GetEngine();
	if (engine) {
		m_spatialized = (m_flags & DSBCAPS_CTRL3D) && m_ds->Is3D();
		m_outChannels = (m_spatialized && ma_engine_get_channels(engine) == 2) ? 2 : format->nChannels;

		ma_data_source_config config = ma_data_source_config_init();
		config.vtable = &g_vtable;

		if (ma_data_source_init(&config, &m_source.m_base) == MA_SUCCESS) {
			m_sourceInit = true;

			if (ma_sound_init_from_data_source(
					engine,
					&m_source,
					m_spatialized ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION,
					NULL,
					&m_sound
				) == MA_SUCCESS) {
				m_soundInit = true;
				result = DS_OK;
				m_ds->AddSource(this);

				ma_sound_set_pitch(&m_sound, FrequencyToPitch(m_frequency, m_format.nSamplesPerSec));

				if (m_spatialized) {
					ma_sound_set_directional_attenuation_factor(&m_sound, 0.0f);
					m_ds->Register(this);
					SetRolloff(m_ds->m_listener.rolloffFactor);
					Apply3D(m_ds->m_listener);
				}
			}
		}
	}

	SDL_UnlockMutex(m_ds->m_mutex);
	return result;
}

HRESULT DirectSoundBufferImpl::QueryInterface(const GUID& riid, void** ppvObject)
{
	if (!ppvObject) {
		return DSERR_INVALIDPARAM;
	}

	*ppvObject = NULL;

	if (IsEqualGuid(riid, IID_IDirectSound3DBuffer) && (m_flags & DSBCAPS_CTRL3D)) {
		*ppvObject = static_cast<IDirectSound3DBuffer*>(new DirectSound3DBufferImpl(m_ds, this));
		return DS_OK;
	}

	return DSERR_NOINTERFACE;
}

HRESULT DirectSoundBufferImpl::GetCurrentPosition(LPDWORD lpdwCurrentPlayCursor, LPDWORD lpdwCurrentWriteCursor)
{
	MixerLock lock(m_ds->m_mutex);
	ma_uint32 write = m_seek;
	ma_uint32 play = m_seek;
	if (m_seek == g_noSeek) {
		write = WriteCursorFrame();
		play = m_queued ? m_played : write;
	}

	if (lpdwCurrentPlayCursor) {
		*lpdwCurrentPlayCursor = FrameToPosition(play);
	}

	if (lpdwCurrentWriteCursor) {
		*lpdwCurrentWriteCursor = FrameToPosition(write);
	}

	return DS_OK;
}

DWORD DirectSoundBufferImpl::FrameToPosition(ma_uint32 frame) const
{
	if (frame < m_frameCount) {
		return frame * m_bytesPerFrame;
	}

	return m_playing ? 0 : m_size;
}

HRESULT DirectSoundBufferImpl::GetFrequency(LPDWORD lpdwFrequency)
{
	if (!lpdwFrequency) {
		return DSERR_INVALIDPARAM;
	}

	*lpdwFrequency = m_frequency;
	return DS_OK;
}

HRESULT DirectSoundBufferImpl::GetStatus(LPDWORD lpdwStatus)
{
	if (!lpdwStatus) {
		return DSERR_INVALIDPARAM;
	}

	MixerLock lock(m_ds->m_mutex);
	*lpdwStatus = 0;

	if (m_playing) {
		*lpdwStatus = DSBSTATUS_PLAYING;

		if (m_looping) {
			*lpdwStatus |= DSBSTATUS_LOOPING;
		}
	}

	return DS_OK;
}

HRESULT DirectSoundBufferImpl::Lock(
	DWORD dwOffset,
	DWORD dwBytes,
	LPVOID* ppvAudioPtr1,
	LPDWORD pdwAudioBytes1,
	LPVOID* ppvAudioPtr2,
	LPDWORD pdwAudioBytes2,
	DWORD dwFlags
)
{
	if (!ppvAudioPtr1 || !pdwAudioBytes1 || dwOffset >= m_size || dwBytes == 0 || dwBytes > m_size) {
		return DSERR_INVALIDPARAM;
	}

	*ppvAudioPtr1 = m_data + dwOffset;

	if (dwOffset + dwBytes <= m_size) {
		*pdwAudioBytes1 = dwBytes;

		if (ppvAudioPtr2) {
			*ppvAudioPtr2 = NULL;
		}

		if (pdwAudioBytes2) {
			*pdwAudioBytes2 = 0;
		}
	}
	else {
		*pdwAudioBytes1 = m_size - dwOffset;

		if (ppvAudioPtr2) {
			*ppvAudioPtr2 = m_data;
		}

		if (pdwAudioBytes2) {
			*pdwAudioBytes2 = dwBytes - (m_size - dwOffset);
		}
	}

	return DS_OK;
}

HRESULT DirectSoundBufferImpl::Unlock(LPVOID pvAudioPtr1, DWORD dwAudioBytes1, LPVOID pvAudioPtr2, DWORD dwAudioBytes2)
{
	MixerLock lock(m_ds->m_mutex);
	LPVOID pointers[2] = {pvAudioPtr1, pvAudioPtr2};
	DWORD lengths[2] = {dwAudioBytes1, dwAudioBytes2};

	for (int i = 0; i < 2; i++) {
		if (!pointers[i] || !lengths[i] || (Uint8*) pointers[i] < m_data || (Uint8*) pointers[i] >= m_data + m_size) {
			continue;
		}

		DWORD offset = (DWORD) ((Uint8*) pointers[i] - m_data);
		DWORD length = SDL_min(lengths[i], m_size - offset);

		if (offset < m_halfBytes) {
			m_fresh[0] = true;
		}

		if (offset + length > m_halfBytes) {
			m_fresh[1] = true;
		}
	}

	return DS_OK;
}

HRESULT DirectSoundBufferImpl::Play(DWORD dwReserved1, DWORD dwPriority, DWORD dwFlags)
{
	MixerLock lock(m_ds->m_mutex);
	bool looping = (dwFlags & DSBPLAY_LOOPING) != 0;
	bool ring = !(m_flags & DSBCAPS_STATIC) && m_halfFrames > 0 && (looping || m_ring);
	m_looping = looping;
	m_ring = ring;

	if (!ring && m_seek == g_noSeek && m_cursor >= m_frameCount && !m_queued) {
		m_seek = 0;
	}

	if (!m_playing) {
		if (m_seek != g_noSeek) {
			m_flush = true;
		}

		m_snapGain = true;
	}

	m_ended = false;
	m_playing = true;
	m_startPending = true;
	return DS_OK;
}

HRESULT DirectSoundBufferImpl::SetCurrentPosition(DWORD dwNewPosition)
{
	MixerLock lock(m_ds->m_mutex);
	if (dwNewPosition >= m_size) {
		return DSERR_INVALIDPARAM;
	}

	m_seek = dwNewPosition / m_bytesPerFrame;
	m_flush = true;
	return DS_OK;
}

HRESULT DirectSoundBufferImpl::SetFormat(LPCWAVEFORMATEX pcfxFormat)
{
	return DSERR_INVALIDCALL;
}

HRESULT DirectSoundBufferImpl::SetVolume(LONG lVolume)
{
	ma_sound_set_volume(&m_sound, VolumeToLinear(lVolume));
	return DS_OK;
}

HRESULT DirectSoundBufferImpl::SetFrequency(DWORD dwFrequency)
{
	if (dwFrequency == DSBFREQUENCY_ORIGINAL) {
		dwFrequency = m_format.nSamplesPerSec;
	}

	m_frequency = dwFrequency;
	ma_sound_set_pitch(&m_sound, FrequencyToPitch(dwFrequency, m_format.nSamplesPerSec));
	return DS_OK;
}

HRESULT DirectSoundBufferImpl::Stop()
{
	MixerLock lock(m_ds->m_mutex);
	m_startPending = false;
	m_playing = false;
	ma_sound_stop(&m_sound);
	return DS_OK;
}

ma_uint32 DirectSoundBufferImpl::WriteCursorFrame() const
{
	if (!m_looping && m_cursor >= m_frameCount) {
		return m_playing ? m_frameCount - 1 : m_frameCount;
	}

	ma_uint32 cursor = m_cursor % m_frameCount;
	if (m_ring && (cursor == 0 || cursor == m_halfFrames) && !m_fresh[cursor == 0 ? 0 : 1]) {
		return (cursor == 0 ? m_frameCount : m_halfFrames) - 1;
	}

	return cursor;
}

void DirectSoundBufferImpl::BeforeMix()
{
	if (std::exchange(m_flush, false)) {
		m_sound.processingCacheFramesRemaining = 0;
		ma_resampler_reset(&m_sound.engineNode.resampler);
		m_tailSilent = 0;
	}

	if (std::exchange(m_startPending, false)) {
		ma_sound_start(&m_sound);
	}
}

void DirectSoundBufferImpl::AfterMix()
{
	ma_uint64 pending = m_sound.processingCacheFramesRemaining;
	pending += ma_resampler_get_input_latency(&m_sound.engineNode.resampler);

	m_queued = pending > m_tailSilent ? pending - m_tailSilent : 0;

	if (m_ended && !m_queued) {
		m_played = m_frameCount;
		m_playing = false;
	}
	else if (m_readFrames >= m_queued) {
		m_played = (ma_uint32) ((m_readFrames - m_queued) % m_frameCount);
	}
	else {
		m_played =
			m_looping ? (ma_uint32) ((m_frameCount - (m_queued - m_readFrames) % m_frameCount) % m_frameCount) : 0;
	}
}

HRESULT DirectSoundBufferImpl::Restore()
{
	return DS_OK;
}

void DirectSoundBufferImpl::SetRolloff(float rolloff)
{
	ma_sound_set_rolloff(&m_sound, rolloff);
}

void DirectSoundBufferImpl::Apply3D(const DS3DListenerParams& listener)
{
	if (!m_soundInit || !m_spatialized) {
		return;
	}

	ma_sound_set_position(&m_sound, m_3d.position[0], m_3d.position[1], -m_3d.position[2]);
	ma_sound_set_min_distance(&m_sound, m_3d.minDistance);
	ma_sound_set_max_distance(&m_sound, m_3d.maxDistance);
	// ma_sound_set_positioning() crashes where enums are 1 byte: https://github.com/mackron/miniaudio/issues/1234
	m_sound.engineNode.spatializer.positioning =
		m_3d.mode == DS3DMODE_HEADRELATIVE ? ma_positioning_relative : ma_positioning_absolute;
	ma_sound_set_spatialization_enabled(&m_sound, m_3d.mode != DS3DMODE_DISABLE);
	UpdatePan(listener);
}

void DirectSoundBufferImpl::UpdatePan(const DS3DListenerParams& listener)
{
	float pan = 0.0f;
	float level = 1.0f;

	if (m_outChannels == 2 && m_3d.mode != DS3DMODE_DISABLE) {
		float x, z, distance;

		if (m_3d.mode == DS3DMODE_HEADRELATIVE) {
			x = m_3d.position[0];
			z = m_3d.position[2];
			distance = sqrtf(Dot(m_3d.position, m_3d.position));
		}
		else {
			float relative[3] = {
				m_3d.position[0] - listener.position[0],
				m_3d.position[1] - listener.position[1],
				m_3d.position[2] - listener.position[2]
			};
			float right[3];
			Cross(listener.top, listener.front, right);

			x = Dot(relative, right) / SDL_max(sqrtf(Dot(right, right)), 1e-6f);
			z = Dot(relative, listener.front) / SDL_max(sqrtf(Dot(listener.front, listener.front)), 1e-6f);
			distance = sqrtf(Dot(relative, relative));
		}

		if (distance > 1e-4f) {
			level = 0.5f;
		}

		float horizontal = sqrtf(x * x + z * z);
		if (horizontal > 1e-6f) {
			pan = SDL_clamp(x / horizontal, -1.0f, 1.0f);
		}
	}

	m_targetGain[0] = level * (pan > 0.0f ? 1.0f - pan : 1.0f);
	m_targetGain[1] = level * (pan < 0.0f ? 1.0f + pan : 1.0f);
}

ma_result DirectSoundBufferImpl::OnRead(
	ma_data_source* pDataSource,
	void* pFramesOut,
	ma_uint64 frameCount,
	ma_uint64* pFramesRead
)
{
	DirectSoundBufferImpl* buffer = ((DirectSoundBufferSource*) pDataSource)->m_buffer;
	ma_uint64 framesRead = buffer->Read((float*) pFramesOut, frameCount);

	if (pFramesRead) {
		*pFramesRead = framesRead;
	}

	return MA_SUCCESS;
}

ma_result DirectSoundBufferImpl::OnSeek(ma_data_source* pDataSource, ma_uint64 frameIndex)
{
	DirectSoundBufferImpl* buffer = ((DirectSoundBufferSource*) pDataSource)->m_buffer;
	if (buffer->m_seek == g_noSeek) {
		buffer->m_seek = (ma_uint32) SDL_min(frameIndex, (ma_uint64) buffer->m_frameCount);
	}
	return MA_SUCCESS;
}

ma_result DirectSoundBufferImpl::OnGetDataFormat(
	ma_data_source* pDataSource,
	ma_format* pFormat,
	ma_uint32* pChannels,
	ma_uint32* pSampleRate,
	ma_channel* pChannelMap,
	size_t channelMapCap
)
{
	DirectSoundBufferImpl* buffer = ((DirectSoundBufferSource*) pDataSource)->m_buffer;

	if (pFormat) {
		*pFormat = ma_format_f32;
	}

	if (pChannels) {
		*pChannels = buffer->m_outChannels;
	}

	if (pSampleRate) {
		*pSampleRate = buffer->m_format.nSamplesPerSec;
	}

	if (pChannelMap) {
		ma_channel_map_init_standard(
			ma_standard_channel_map_default,
			pChannelMap,
			channelMapCap,
			buffer->m_outChannels
		);
	}

	return MA_SUCCESS;
}

ma_uint64 DirectSoundBufferImpl::Read(float* out, ma_uint64 frameCount)
{
	float gain[2] = {m_gain[0], m_gain[1]};
	float target[2] = {m_targetGain[0], m_targetGain[1]};
	if (std::exchange(m_snapGain, false)) {
		gain[0] = target[0];
		gain[1] = target[1];
	}
	float step[2] = {(target[0] - gain[0]) / (float) frameCount, (target[1] - gain[1]) / (float) frameCount};

	ma_uint32 position = m_cursor;
	ma_uint64 total = m_readFrames;
	ma_uint64 done = 0;
	ma_uint32 tailSilent = 0;

	while (done < frameCount) {
		ma_uint32 seek = std::exchange(m_seek, g_noSeek);
		if (seek != g_noSeek) {
			position = seek;
			total = seek;
			m_ended = false;
		}

		if (position >= m_frameCount) {
			if (m_looping) {
				position = 0;
			}
			else {
				m_ended = true;

				if (out) {
					SDL_memset(
						out + done * m_outChannels,
						0,
						(size_t) (frameCount - done) * m_outChannels * sizeof(float)
					);
				}

				tailSilent += (ma_uint32) (frameCount - done);
				done = frameCount;
				break;
			}
		}

		ma_uint32 half = position >= m_halfFrames ? 1 : 0;
		ma_uint32 segmentStart = half == 0 ? 0 : m_halfFrames;
		ma_uint32 segmentEnd = half == 0 ? m_halfFrames : m_frameCount;
		bool silent = m_ring && !m_fresh[half];

		if (silent && position == segmentStart) {
			if (out) {
				SDL_memset(out + done * m_outChannels, 0, (size_t) (frameCount - done) * m_outChannels * sizeof(float));
			}

			tailSilent += (ma_uint32) (frameCount - done);
			done = frameCount;
			break;
		}

		tailSilent = 0;
		ma_uint32 count = (ma_uint32) SDL_min((ma_uint64) (segmentEnd - position), frameCount - done);

		if (out) {
			ConvertFrames(out + done * m_outChannels, position, count, silent, gain, step);
		}

		position += count;
		total += count;
		done += count;

		if (position == segmentEnd) {
			m_fresh[half] = false;
		}
	}

	m_cursor = position;
	m_readFrames = total;
	m_tailSilent = tailSilent;
	m_gain[0] = target[0];
	m_gain[1] = target[1];
	return done;
}

void DirectSoundBufferImpl::ConvertFrames(
	float* out,
	ma_uint32 position,
	ma_uint32 count,
	bool silent,
	float* gain,
	const float* step
)
{
	ma_uint32 channels = m_format.nChannels;
	bool panned = m_spatialized && m_outChannels == 2;
	const Uint8* data = m_data + (size_t) position * m_bytesPerFrame;

	for (ma_uint32 i = 0; i < count; i++) {
		float samples[2] = {0.0f, 0.0f};

		if (!silent) {
			for (ma_uint32 c = 0; c < channels; c++) {
				if (m_format.wBitsPerSample == 16) {
					Sint16 value;
					SDL_memcpy(&value, data + (i * channels + c) * 2, sizeof(value));
					samples[c] = (float) value / 32768.0f;
				}
				else {
					samples[c] = ((float) data[i * channels + c] - 128.0f) / 128.0f;
				}
			}
		}

		if (panned) {
			if (channels == 1) {
				samples[1] = samples[0];
			}

			out[0] = samples[0] * gain[0];
			out[1] = samples[1] * gain[1];
			out += 2;
			gain[0] += step[0];
			gain[1] += step[1];
		}
		else {
			for (ma_uint32 c = 0; c < channels; c++) {
				*out++ = samples[c];
			}
		}
	}
}

// --- DirectSound3DBufferImpl ---

DirectSound3DBufferImpl::DirectSound3DBufferImpl(DirectSoundImpl* ds, DirectSoundBufferImpl* buffer)
	: m_ds(ds), m_buffer(buffer)
{
	m_buffer->AddRef();
}

DirectSound3DBufferImpl::~DirectSound3DBufferImpl()
{
	m_buffer->Release();
}

void DirectSound3DBufferImpl::Commit(DWORD dwApply)
{
	if (dwApply == DS3D_IMMEDIATE) {
		m_buffer->m_3d = m_buffer->m_3dDeferred;
		m_buffer->m_3dDirty = false;
		m_buffer->Apply3D(m_ds->m_listener);
	}
	else {
		m_buffer->m_3dDirty = true;
	}
}

HRESULT DirectSound3DBufferImpl::GetMode(LPDWORD pdwMode)
{
	if (!pdwMode) {
		return DSERR_INVALIDPARAM;
	}

	MixerLock lock(m_ds->m_mutex);
	*pdwMode = m_buffer->m_3dDeferred.mode;
	return DS_OK;
}

HRESULT DirectSound3DBufferImpl::SetConeOutsideVolume(LONG lConeOutsideVolume, DWORD dwApply)
{
	MixerLock lock(m_ds->m_mutex);
	m_buffer->m_3dDeferred.coneOutsideVolume = lConeOutsideVolume;
	Commit(dwApply);
	return DS_OK;
}

HRESULT DirectSound3DBufferImpl::SetMaxDistance(D3DVALUE flMaxDistance, DWORD dwApply)
{
	MixerLock lock(m_ds->m_mutex);
	m_buffer->m_3dDeferred.maxDistance = flMaxDistance;
	Commit(dwApply);
	return DS_OK;
}

HRESULT DirectSound3DBufferImpl::SetMinDistance(D3DVALUE flMinDistance, DWORD dwApply)
{
	MixerLock lock(m_ds->m_mutex);
	m_buffer->m_3dDeferred.minDistance = flMinDistance;
	Commit(dwApply);
	return DS_OK;
}

HRESULT DirectSound3DBufferImpl::SetMode(DWORD dwMode, DWORD dwApply)
{
	MixerLock lock(m_ds->m_mutex);
	m_buffer->m_3dDeferred.mode = dwMode;
	Commit(dwApply);
	return DS_OK;
}

HRESULT DirectSound3DBufferImpl::SetPosition(D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply)
{
	MixerLock lock(m_ds->m_mutex);
	Set3(m_buffer->m_3dDeferred.position, x, y, z);
	Commit(dwApply);
	return DS_OK;
}

// --- DirectSound3DListenerImpl ---

DirectSound3DListenerImpl::DirectSound3DListenerImpl(DirectSoundImpl* ds, IDirectSoundBuffer* primary)
	: m_ds(ds), m_primary(primary)
{
	m_primary->AddRef();
}

DirectSound3DListenerImpl::~DirectSound3DListenerImpl()
{
	m_primary->Release();
}

void DirectSound3DListenerImpl::Commit(DWORD dwApply)
{
	if (dwApply == DS3D_IMMEDIATE) {
		m_ds->Commit();
	}
	else {
		m_ds->m_listenerDirty = true;
	}
}

HRESULT DirectSound3DListenerImpl::SetDistanceFactor(D3DVALUE flDistanceFactor, DWORD dwApply)
{
	MixerLock lock(m_ds->m_mutex);
	m_ds->m_listenerDeferred.distanceFactor = flDistanceFactor;
	Commit(dwApply);
	return DS_OK;
}

HRESULT DirectSound3DListenerImpl::SetOrientation(
	D3DVALUE xFront,
	D3DVALUE yFront,
	D3DVALUE zFront,
	D3DVALUE xTop,
	D3DVALUE yTop,
	D3DVALUE zTop,
	DWORD dwApply
)
{
	MixerLock lock(m_ds->m_mutex);
	Set3(m_ds->m_listenerDeferred.front, xFront, yFront, zFront);
	Set3(m_ds->m_listenerDeferred.top, xTop, yTop, zTop);
	Commit(dwApply);
	return DS_OK;
}

HRESULT DirectSound3DListenerImpl::SetPosition(D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply)
{
	MixerLock lock(m_ds->m_mutex);
	Set3(m_ds->m_listenerDeferred.position, x, y, z);
	Commit(dwApply);
	return DS_OK;
}

HRESULT DirectSound3DListenerImpl::SetRolloffFactor(D3DVALUE flRolloffFactor, DWORD dwApply)
{
	MixerLock lock(m_ds->m_mutex);
	m_ds->m_listenerDeferred.rolloffFactor = flRolloffFactor;
	Commit(dwApply);
	return DS_OK;
}

HRESULT DirectSound3DListenerImpl::SetVelocity(D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply)
{
	MixerLock lock(m_ds->m_mutex);
	Set3(m_ds->m_listenerDeferred.velocity, x, y, z);
	Commit(dwApply);
	return DS_OK;
}

HRESULT DirectSound3DListenerImpl::CommitDeferredSettings()
{
	MixerLock lock(m_ds->m_mutex);
	m_ds->Commit();
	return DS_OK;
}
