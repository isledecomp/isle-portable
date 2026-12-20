#pragma once

#include "miniwin/windows.h"

// --- Defines and Macros ---
#define MMSYSERR_NOERROR 0
#define MMSYSERR_BADDEVICEID 2
#define MMSYSERR_INVALHANDLE 5
#define MMSYSERR_NODRIVER 6
#define MMSYSERR_INVALPARAM 11

#define CALLBACK_FUNCTION 0x00030000l
#define MOM_DONE 0x3C9
#define MOD_FMSYNTH 4

#define MHDR_DONE 0x00000001
#define MHDR_PREPARED 0x00000002

#define MIDIPROP_SET 0x80000000L
#define MIDIPROP_TIMEDIV 0x00000001L

#define MMIOERR_BASE 256
#define MMIOERR_OUTOFMEMORY (MMIOERR_BASE + 2)
#define MMIOERR_CANNOTOPEN (MMIOERR_BASE + 3)
#define MMIOERR_CANNOTREAD (MMIOERR_BASE + 5)
#define MMIOERR_CANNOTWRITE (MMIOERR_BASE + 6)
#define MMIOERR_CANNOTSEEK (MMIOERR_BASE + 7)
#define MMIOERR_CHUNKNOTFOUND (MMIOERR_BASE + 9)
#define MMIOERR_UNBUFFERED (MMIOERR_BASE + 10)

#define MMIO_RWMODE 0x00000003
#define MMIO_READ 0x00000000
#define MMIO_WRITE 0x00000001
#define MMIO_READWRITE 0x00000002
#define MMIO_ALLOCBUF 0x00010000
#define MMIO_DIRTY 0x10000000

#define MMIO_FINDCHUNK 0x0010
#define MMIO_FINDRIFF 0x0020
#define MMIO_FINDLIST 0x0040
#define MMIO_CREATERIFF 0x0020
#define MMIO_CREATELIST 0x0040

#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif

#ifndef MAKEFOURCC
#define MAKEFOURCC(ch0, ch1, ch2, ch3)                                                                                 \
	((DWORD) (BYTE) (ch0) | ((DWORD) (BYTE) (ch1) << 8) | ((DWORD) (BYTE) (ch2) << 16) | ((DWORD) (BYTE) (ch3) << 24))
#endif
#define mmioFOURCC(ch0, ch1, ch2, ch3) MAKEFOURCC(ch0, ch1, ch2, ch3)

#define FOURCC_RIFF mmioFOURCC('R', 'I', 'F', 'F')
#define FOURCC_LIST mmioFOURCC('L', 'I', 'S', 'T')

#define WAVE_FORMAT_PCM 1

#define JOYERR_NOERROR 0
#define JOYERR_PARMS 165
#define JOYERR_NOCANDO 166
#define JOYERR_UNPLUGGED 167

#define JOYSTICKID1 0
#define JOYSTICKID2 1

#define JOY_RETURNX 0x00000001l
#define JOY_RETURNY 0x00000002l
#define JOY_RETURNZ 0x00000004l
#define JOY_RETURNR 0x00000008l
#define JOY_RETURNU 0x00000010l
#define JOY_RETURNV 0x00000020l
#define JOY_RETURNPOV 0x00000040l
#define JOY_RETURNBUTTONS 0x00000080l
#define JOY_RETURNPOVCTS 0x00000200l
#define JOY_RETURNALL                                                                                                  \
	(JOY_RETURNX | JOY_RETURNY | JOY_RETURNZ | JOY_RETURNR | JOY_RETURNU | JOY_RETURNV | JOY_RETURNPOV |               \
	 JOY_RETURNBUTTONS)

#define JOY_POVCENTERED ((WORD) -1)

#define JOYCAPS_HASZ 0x0001
#define JOYCAPS_HASR 0x0002
#define JOYCAPS_HASU 0x0004
#define JOYCAPS_HASV 0x0008
#define JOYCAPS_HASPOV 0x0010
#define JOYCAPS_POV4DIR 0x0020
#define JOYCAPS_POVCTS 0x0040

// --- Typedefs ---
typedef UINT MMRESULT;
typedef struct HDRVR__* HDRVR;
typedef struct HMIDIOUT__* HMIDIOUT;
typedef struct HMIDISTRM__* HMIDISTRM;
typedef struct HMMIO__* HMMIO;
typedef struct HTASK__* HTASK;
typedef DWORD FOURCC;
typedef char* HPSTR;
typedef LRESULT (*LPMMIOPROC)(LPSTR lpmmioinfo, UINT uMsg, LPARAM lParam1, LPARAM lParam2);

// --- Structs ---
struct MIDIHDR {
	LPSTR lpData;
	DWORD dwBufferLength;
	DWORD dwBytesRecorded;
	DWORD_PTR dwUser;
	DWORD dwFlags;
	MIDIHDR* lpNext;
	DWORD_PTR reserved;
	DWORD dwOffset;
	DWORD_PTR dwReserved[8];
};
typedef MIDIHDR* LPMIDIHDR;

struct MIDIOUTCAPS {
	WORD wMid;
	WORD wPid;
	UINT vDriverVersion;
	char szPname[32];
	WORD wTechnology;
	WORD wVoices;
	WORD wNotes;
	WORD wChannelMask;
	DWORD dwSupport;
};

struct JOYCAPS {
	WORD wMid;
	WORD wPid;
	char szPname[32];
	UINT wXmin;
	UINT wXmax;
	UINT wYmin;
	UINT wYmax;
	UINT wZmin;
	UINT wZmax;
	UINT wNumButtons;
	UINT wPeriodMin;
	UINT wPeriodMax;
	UINT wRmin;
	UINT wRmax;
	UINT wUmin;
	UINT wUmax;
	UINT wVmin;
	UINT wVmax;
	UINT wCaps;
	UINT wMaxAxes;
	UINT wNumAxes;
	UINT wMaxButtons;
	char szRegKey[32];
	char szOEMVxD[260];
};
typedef JOYCAPS* LPJOYCAPS;

struct JOYINFOEX {
	DWORD dwSize;
	DWORD dwFlags;
	DWORD dwXpos;
	DWORD dwYpos;
	DWORD dwZpos;
	DWORD dwRpos;
	DWORD dwUpos;
	DWORD dwVpos;
	DWORD dwButtons;
	DWORD dwButtonNumber;
	DWORD dwPOV;
	DWORD dwReserved1;
	DWORD dwReserved2;
};
typedef JOYINFOEX* LPJOYINFOEX;

struct MIDIPROPTIMEDIV {
	DWORD cbStruct;
	DWORD dwTimeDiv;
};

typedef struct _MMIOINFO {
	DWORD dwFlags;
	FOURCC fccIOProc;
	LPMMIOPROC pIOProc;
	UINT wErrorRet;
	HTASK htask;
	LONG cchBuffer;
	HPSTR pchBuffer;
	HPSTR pchNext;
	HPSTR pchEndRead;
	HPSTR pchEndWrite;
	LONG lBufOffset;
	LONG lDiskOffset;
	DWORD adwInfo[3];
	DWORD dwReserved1;
	DWORD dwReserved2;
	HMMIO hmmio;
} MMIOINFO, *LPMMIOINFO;

typedef struct _MMCKINFO {
	FOURCC ckid;
	DWORD cksize;
	FOURCC fccType;
	DWORD dwDataOffset;
	DWORD dwFlags;
} MMCKINFO, *LPMMCKINFO;

#pragma pack(push, 1)
struct WAVEFORMAT {
	WORD wFormatTag;
	WORD nChannels;
	DWORD nSamplesPerSec;
	DWORD nAvgBytesPerSec;
	WORD nBlockAlign;
};
typedef WAVEFORMAT* LPWAVEFORMAT;

struct PCMWAVEFORMAT {
	WAVEFORMAT wf;
	WORD wBitsPerSample;
};
typedef PCMWAVEFORMAT* LPPCMWAVEFORMAT;

struct WAVEFORMATEX {
	WORD wFormatTag;
	WORD nChannels;
	DWORD nSamplesPerSec;
	DWORD nAvgBytesPerSec;
	WORD nBlockAlign;
	WORD wBitsPerSample;
	WORD cbSize;
};
typedef WAVEFORMATEX* LPWAVEFORMATEX;
typedef const WAVEFORMATEX* LPCWAVEFORMATEX;
#pragma pack(pop)
static_assert(sizeof(PCMWAVEFORMAT) == 16, "Incorrect size");
static_assert(sizeof(WAVEFORMATEX) == 18, "Incorrect size");

// --- Functions ---
UINT midiOutGetNumDevs();

MMRESULT midiOutGetDevCaps(UINT_PTR uDeviceID, MIDIOUTCAPS* pmoc, UINT cbmoc);

MMRESULT midiOutGetVolume(HMIDIOUT hmo, LPDWORD pdwVolume);

MMRESULT midiOutSetVolume(HMIDIOUT hmo, DWORD dwVolume);

MMRESULT midiOutPrepareHeader(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh);

MMRESULT midiOutUnprepareHeader(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh);

MMRESULT midiStreamOpen(
	HMIDISTRM* phms,
	UINT* puDeviceID,
	DWORD cMidi,
	DWORD_PTR dwCallback,
	DWORD_PTR dwInstance,
	DWORD fdwOpen
);

MMRESULT midiStreamClose(HMIDISTRM hms);

MMRESULT midiStreamOut(HMIDISTRM hms, LPMIDIHDR pmh, UINT cbmh);

MMRESULT midiStreamProperty(HMIDISTRM hms, LPBYTE lppropdata, DWORD dwProperty);

MMRESULT midiStreamRestart(HMIDISTRM hms);

MMRESULT midiStreamStop(HMIDISTRM hms);

MMRESULT joyGetDevCaps(UINT_PTR uJoyID, LPJOYCAPS pjc, UINT cbjc);

MMRESULT joyGetPosEx(UINT uJoyID, LPJOYINFOEX pji);

typedef MMRESULT (*MiniwinJoystickSource)(UINT p_joyID, LPJOYINFOEX p_info, void* p_userdata);

void Miniwin_SetJoystickSource(MiniwinJoystickSource p_source, void* p_userdata);
