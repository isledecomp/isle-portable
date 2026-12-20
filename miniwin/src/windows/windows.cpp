#include "kernel_impl.h"
#include "miniwin.h"
#include "miniwin/ddraw.h"

#include <SDL3/SDL.h>
#include <cassert>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

ULONG IUnknown::AddRef()
{
	assert(m_refCount > 0);
	m_refCount += 1;
	return m_refCount;
}

ULONG IUnknown::Release()
{
	assert(m_refCount > 0);
	m_refCount -= 1;
	if (m_refCount == 0) {
		delete this;
		return 0;
	}
	return m_refCount;
}

HRESULT IUnknown::QueryInterface(const GUID& riid, void** ppvObject)
{
	MINIWIN_NOT_IMPLEMENTED();
	return E_NOINTERFACE;
}

HRESULT IDirectDrawClipper::SetHWnd(DWORD unnamedParam1, HWND hWnd)
{
	return DD_OK;
}

BOOL SetWindowPos(HWND hWnd, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags)
{
	if (!hWnd) {
		return FALSE;
	}
	SDL_Window* sdlWindow = reinterpret_cast<SDL_Window*>(hWnd);

	if (!(uFlags & SWP_NOACTIVATE)) {
		SDL_RaiseWindow(sdlWindow);
	}

	if (!(uFlags & SWP_NOSIZE)) {
		SDL_SetWindowSize(sdlWindow, cx, cy);
	}

	if (!(uFlags & SWP_NOMOVE)) {
		SDL_SetWindowPosition(sdlWindow, X, Y);
	}

	return TRUE;
}

int WINAPI GetDeviceCaps(HDC hdc, int index)
{

	if (index == RASTERCAPS) {
		return 0;
	}
	if (index == SIZEPALETTE) {
		return 256;
	}
	return 0;
}

BOOL RedrawWindow(void* hWnd, const void* lprcUpdate, void* hrgnUpdate, unsigned int flags)
{
	MINIWIN_NOT_IMPLEMENTED();
	return 1;
}

HMENU GetMenu(HWND hWnd)
{
	return NULL;
}

int DrawMenuBar(void* hWnd)
{
	MINIWIN_NOT_IMPLEMENTED();
	return 1;
}

int StretchDIBits(
	void* hdc,
	int xDest,
	int yDest,
	int DestWidth,
	int DestHeight,
	int xSrc,
	int ySrc,
	int SrcWidth,
	int SrcHeight,
	const void* lpBits,
	const void* lpbmi,
	unsigned int iUsage,
	uint32_t rop
)
{
	MINIWIN_NOT_IMPLEMENTED();
	return 0;
}

LONG GetWindowLong(HWND hWnd, int nIndex)
{
	SDL_Window* sdlWindow = reinterpret_cast<SDL_Window*>(hWnd);
	if (nIndex == GWL_STYLE) {
		Uint32 flags = SDL_GetWindowFlags(sdlWindow);
		LONG style = WS_POPUP;
		if ((flags & SDL_WINDOW_BORDERLESS) == 0) {
			style = WS_OVERLAPPED | WS_CAPTION;
			if (flags & SDL_WINDOW_RESIZABLE) {
				style |= WS_THICKFRAME;
			}
		}
		return style;
	}
	else if (nIndex == GWL_EXSTYLE || nIndex == GWL_HINSTANCE) {
		return 0;
	}

	MINIWIN_NOT_IMPLEMENTED();
	return 0;
}

LONG SetWindowLong(HWND hWnd, int nIndex, LONG dwNewLong)
{
	SDL_Window* sdlWindow = reinterpret_cast<SDL_Window*>(hWnd);
	if (nIndex == GWL_STYLE) {
		SDL_SetWindowBordered(sdlWindow, (dwNewLong & WS_CAPTION) != 0);
#ifndef __EMSCRIPTEN__
		SDL_SetWindowResizable(sdlWindow, (dwNewLong & WS_THICKFRAME) != 0);
#endif

		return dwNewLong;
	}

	return 0;
}

BOOL AdjustWindowRectEx(LPRECT lpRect, DWORD dwStyle, BOOL bMenu, DWORD dwExStyle)
{
	return TRUE;
}

int SetRect(RECT* rc, int left, int top, int right, int bottom)
{
	rc->left = left;
	rc->top = top;
	rc->right = right;
	rc->bottom = bottom;
	return 1;
}

VOID WINAPI Sleep(DWORD dwMilliseconds)
{
	SDL_Delay(dwMilliseconds);
}

BOOL ClientToScreen(HWND hWnd, LPPOINT lpPoint)
{
	return TRUE;
}

int _chdir(char* path)
{
	MINIWIN_NOT_IMPLEMENTED();
	return 0;
}

intptr_t _spawnl(
	int mode,
	const char* cmdname,
	const char* arg0,
	const char* arg1,
	const char* arg2,
	const char* arg3,
	...
)
{
	MINIWIN_NOT_IMPLEMENTED();
	return 0;
}

UINT WINAPI GetSystemPaletteEntries(HDC hdc, UINT iStart, UINT cEntries, LPPALETTEENTRY pPalEntries)
{
	MINIWIN_NOT_IMPLEMENTED();
	for (UINT i = 0; i < cEntries; i++) {
		UINT val = iStart + i;
		pPalEntries[i].peRed = val;
		pPalEntries[i].peGreen = val;
		pPalEntries[i].peBlue = val;
		pPalEntries[i].peFlags = PC_NONE;
	}
	return cEntries;
}

HPALETTE CreatePalette(LPLOGPALETTE lpLogPalette)
{
	MINIWIN_NOT_IMPLEMENTED();
	return nullptr;
}

int SelectPalette(HDC hdc, HPALETTE hpal, BOOL bForceBackground)
{
	MINIWIN_NOT_IMPLEMENTED();
	return 0;
}

int RealizePalette(HDC hdc)
{
	MINIWIN_NOT_IMPLEMENTED();
	return 0;
}

VOID WINAPI OutputDebugString(LPCSTR lpOutputString)
{
	size_t length = SDL_strlen(lpOutputString);
	if (length && lpOutputString[length - 1] == '\n') {
		length--;
	}
	SDL_Log("%.*s", (int) length, lpOutputString);
}

DWORD WINAPI timeGetTime()
{
	return (DWORD) SDL_GetTicks();
}

BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER* lpPerformanceCount)
{
	Uint64 counter = SDL_GetPerformanceCounter();
	Uint64 frequency = SDL_GetPerformanceFrequency();
	lpPerformanceCount->QuadPart =
		(LONGLONG) ((counter / frequency) * 10000000 + (counter % frequency) * 10000000 / frequency);
	return TRUE;
}

BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER* lpFrequency)
{
	lpFrequency->QuadPart = 10000000;
	return TRUE;
}

UINT midiOutGetNumDevs()
{
	return 0;
}

MMRESULT midiOutGetDevCaps(UINT_PTR uDeviceID, MIDIOUTCAPS* pmoc, UINT cbmoc)
{
	return MMSYSERR_BADDEVICEID;
}

MMRESULT midiOutGetVolume(HMIDIOUT hmo, LPDWORD pdwVolume)
{
	return MMSYSERR_INVALHANDLE;
}

MMRESULT midiOutSetVolume(HMIDIOUT hmo, DWORD dwVolume)
{
	return MMSYSERR_INVALHANDLE;
}

MMRESULT midiOutPrepareHeader(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh)
{
	return MMSYSERR_INVALHANDLE;
}

MMRESULT midiOutUnprepareHeader(HMIDIOUT hmo, LPMIDIHDR pmh, UINT cbmh)
{
	return MMSYSERR_INVALHANDLE;
}

MMRESULT midiStreamOpen(
	HMIDISTRM* phms,
	UINT* puDeviceID,
	DWORD cMidi,
	DWORD_PTR dwCallback,
	DWORD_PTR dwInstance,
	DWORD fdwOpen
)
{
	*phms = NULL;
	return MMSYSERR_BADDEVICEID;
}

MMRESULT midiStreamClose(HMIDISTRM hms)
{
	return MMSYSERR_INVALHANDLE;
}

MMRESULT midiStreamOut(HMIDISTRM hms, LPMIDIHDR pmh, UINT cbmh)
{
	return MMSYSERR_INVALHANDLE;
}

MMRESULT midiStreamProperty(HMIDISTRM hms, LPBYTE lppropdata, DWORD dwProperty)
{
	return MMSYSERR_INVALHANDLE;
}

MMRESULT midiStreamRestart(HMIDISTRM hms)
{
	return MMSYSERR_INVALHANDLE;
}

MMRESULT midiStreamStop(HMIDISTRM hms)
{
	return MMSYSERR_INVALHANDLE;
}

static void (*g_pathMapper)(char*) = nullptr;

static SDL_IOStream* GetFile(HFILE hFile)
{
	return Miniwin_GetFileStream((HANDLE) (intptr_t) hFile);
}

static char* MapPath(LPCSTR p_path)
{
	char* path = SDL_strdup(p_path);
	if (!path) {
		return NULL;
	}

#ifndef SDL_PLATFORM_WINDOWS
	for (char* c = path; *c; c++) {
		if (*c == '\\') {
			*c = '/';
		}
	}
#endif

	if (g_pathMapper) {
		g_pathMapper(path);
	}

	return path;
}

HFILE WINAPI OpenFile(LPCSTR lpFileName, LPOFSTRUCT lpReOpenBuff, UINT uStyle)
{
	char* path = MapPath(lpFileName);
	if (!path) {
		return HFILE_ERROR;
	}

	SDL_IOStream* file = SDL_IOFromFile(path, (uStyle & (OF_WRITE | OF_READWRITE)) ? "r+b" : "rb");

	if (lpReOpenBuff) {
		SDL_zerop(lpReOpenBuff);
		lpReOpenBuff->cBytes = sizeof(OFSTRUCT);
		lpReOpenBuff->nErrCode = file ? 0 : 2;
		SDL_strlcpy(lpReOpenBuff->szPathName, path, sizeof(lpReOpenBuff->szPathName));
	}

	SDL_free(path);

	if (!file) {
		return HFILE_ERROR;
	}

	return (HFILE) (intptr_t) Miniwin_CreateFileHandle(file);
}

HFILE WINAPI _lclose(HFILE hFile)
{
	if (!CloseHandle((HANDLE) (intptr_t) hFile)) {
		return HFILE_ERROR;
	}

	return 0;
}

LONG WINAPI _hread(HFILE hFile, LPVOID lpBuffer, LONG lBytes)
{
	SDL_IOStream* file = GetFile(hFile);
	if (!file || lBytes < 0) {
		return HFILE_ERROR;
	}

	size_t bytesRead = SDL_ReadIO(file, lpBuffer, lBytes);
	if (SDL_GetIOStatus(file) == SDL_IO_STATUS_ERROR) {
		return HFILE_ERROR;
	}

	return (LONG) bytesRead;
}

LONG WINAPI _hwrite(HFILE hFile, LPCSTR lpBuffer, LONG lBytes)
{
	SDL_IOStream* file = GetFile(hFile);
	if (!file || lBytes < 0) {
		return HFILE_ERROR;
	}

	size_t bytesWritten = SDL_WriteIO(file, lpBuffer, lBytes);
	if (SDL_GetIOStatus(file) == SDL_IO_STATUS_ERROR) {
		return HFILE_ERROR;
	}

	return (LONG) bytesWritten;
}

UINT WINAPI _lwrite(HFILE hFile, LPCSTR lpBuffer, UINT uBytes)
{
	return (UINT) _hwrite(hFile, lpBuffer, (LONG) uBytes);
}

LONG WINAPI _llseek(HFILE hFile, LONG lOffset, int iOrigin)
{
	SDL_IOStream* file = GetFile(hFile);
	if (!file) {
		return HFILE_ERROR;
	}

	SDL_IOWhence whence;
	switch (iOrigin) {
	case SEEK_SET:
		whence = SDL_IO_SEEK_SET;
		break;
	case SEEK_CUR:
		whence = SDL_IO_SEEK_CUR;
		break;
	case SEEK_END:
		whence = SDL_IO_SEEK_END;
		break;
	default:
		return HFILE_ERROR;
	}

	Sint64 offset = SDL_SeekIO(file, lOffset, whence);
	if (offset < 0 || offset > MAXLONG) {
		return HFILE_ERROR;
	}

	return (LONG) offset;
}

DWORD WINAPI GetFileSize(HANDLE hFile, LPDWORD lpFileSizeHigh)
{
	SDL_IOStream* file = Miniwin_GetFileStream(hFile);
	if (!file) {
		return INVALID_FILE_SIZE;
	}

	Sint64 size = SDL_GetIOSize(file);
	if (size < 0) {
		return INVALID_FILE_SIZE;
	}

	if (lpFileSizeHigh) {
		*lpFileSizeHigh = (DWORD) ((Uint64) size >> 32);
	}

	return (DWORD) size;
}

void Miniwin_SetPathMapper(void (*p_mapper)(char* p_path))
{
	g_pathMapper = p_mapper;
}

int WINAPI MessageBoxA(HWND hWnd, LPCSTR lpText, LPCSTR lpCaption, UINT uType)
{
	if (!lpCaption) {
		lpCaption = "Error";
	}

// SDL will not put the message box on the main thread by default.
// See: https://github.com/libsdl-org/SDL/issues/12943
#ifdef __EMSCRIPTEN__
	MAIN_THREAD_EM_ASM({alert(UTF8ToString($0) + "\n\n" + UTF8ToString($1))}, lpCaption, lpText);
	return IDOK;
#else
	SDL_MessageBoxFlags flags;
	switch (uType & MB_ICONMASK) {
	case MB_ICONERROR:
		flags = SDL_MESSAGEBOX_ERROR;
		break;
	case MB_ICONWARNING:
		flags = SDL_MESSAGEBOX_WARNING;
		break;
	default:
		flags = SDL_MESSAGEBOX_INFORMATION;
		break;
	}

	return SDL_ShowSimpleMessageBox(flags, lpCaption, lpText, (SDL_Window*) hWnd) ? IDOK : 0;
#endif
}

HANDLE WINAPI CreateFile(
	LPCSTR lpFileName,
	DWORD dwDesiredAccess,
	DWORD dwShareMode,
	LPSECURITY_ATTRIBUTES lpSecurityAttributes,
	DWORD dwCreationDisposition,
	DWORD dwFlagsAndAttributes,
	HANDLE hTemplateFile
)
{
	if (dwCreationDisposition != OPEN_EXISTING) {
		MINIWIN_NOT_IMPLEMENTED();
		return INVALID_HANDLE_VALUE;
	}

	char* path = MapPath(lpFileName);
	if (!path) {
		return INVALID_HANDLE_VALUE;
	}

	SDL_IOStream* file = SDL_IOFromFile(path, (dwDesiredAccess & GENERIC_WRITE) ? "r+b" : "rb");
	SDL_free(path);

	if (!file) {
		return INVALID_HANDLE_VALUE;
	}

	return Miniwin_CreateFileHandle(file);
}

BOOL WINAPI ReadFile(
	HANDLE hFile,
	LPVOID lpBuffer,
	DWORD nNumberOfBytesToRead,
	LPDWORD lpNumberOfBytesRead,
	LPOVERLAPPED lpOverlapped
)
{
	if (lpNumberOfBytesRead) {
		*lpNumberOfBytesRead = 0;
	}

	SDL_IOStream* file = Miniwin_GetFileStream(hFile);
	if (!file) {
		return FALSE;
	}

	size_t bytesRead = SDL_ReadIO(file, lpBuffer, nNumberOfBytesToRead);
	if (lpNumberOfBytesRead) {
		*lpNumberOfBytesRead = (DWORD) bytesRead;
	}

	return SDL_GetIOStatus(file) != SDL_IO_STATUS_ERROR;
}
