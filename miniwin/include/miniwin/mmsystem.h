#pragma once

#include "miniwin/windows.h"

// --- Defines and Macros ---
#define MMSYSERR_NOERROR 0
#define MMSYSERR_BADDEVICEID 2
#define MMSYSERR_INVALHANDLE 5

#define CALLBACK_FUNCTION 0x00030000l
#define MOM_DONE 0x3C9
#define MOD_FMSYNTH 4

#define MHDR_DONE 0x00000001
#define MHDR_PREPARED 0x00000002

#define MIDIPROP_SET 0x80000000L
#define MIDIPROP_TIMEDIV 0x00000001L

// --- Typedefs ---
typedef UINT MMRESULT;
typedef struct HDRVR__* HDRVR;
typedef struct HMIDIOUT__* HMIDIOUT;
typedef struct HMIDISTRM__* HMIDISTRM;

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

struct MIDIPROPTIMEDIV {
	DWORD cbStruct;
	DWORD dwTimeDiv;
};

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
