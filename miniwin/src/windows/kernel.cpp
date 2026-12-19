#include "kernel_impl.h"
#include "miniwin.h"
#include "miniwin/process.h"
#include "miniwin/windows.h"

#include <SDL3/SDL.h>
#include <vector>

#undef _beginthreadex

namespace
{

struct KernelObject {
	enum Type {
		e_mutex,
		e_semaphore,
		e_thread,
		e_file
	};

	KernelObject(Type p_type) : m_type(p_type) {}
	virtual ~KernelObject() = default;

	Type m_type;
};

struct MutexObject : public KernelObject {
	MutexObject()
		: KernelObject(e_mutex), m_lock(SDL_CreateMutex()), m_released(SDL_CreateCondition()), m_owner(0), m_count(0)
	{
	}
	~MutexObject() override
	{
		SDL_DestroyCondition(m_released);
		SDL_DestroyMutex(m_lock);
	}

	SDL_Mutex* m_lock;
	SDL_Condition* m_released;
	SDL_ThreadID m_owner;
	DWORD m_count;
};

struct SemaphoreObject : public KernelObject {
	SemaphoreObject(LONG p_initialCount, LONG p_maximumCount)
		: KernelObject(e_semaphore), m_semaphore(SDL_CreateSemaphore(p_initialCount)), m_releaseLock(SDL_CreateMutex()),
		  m_maximumCount(p_maximumCount)
	{
	}
	~SemaphoreObject() override
	{
		SDL_DestroyMutex(m_releaseLock);
		SDL_DestroySemaphore(m_semaphore);
	}

	SDL_Semaphore* m_semaphore;
	SDL_Mutex* m_releaseLock;
	LONG m_maximumCount;
};

struct ThreadObject : public KernelObject {
	ThreadObject(unsigned(__stdcall* p_startAddress)(void*), void* p_argList)
		: KernelObject(e_thread), m_thread(NULL), m_startAddress(p_startAddress), m_argList(p_argList)
	{
	}
	~ThreadObject() override { SDL_WaitThread(m_thread, NULL); }

	SDL_Thread* m_thread;
	unsigned(__stdcall* m_startAddress)(void*);
	void* m_argList;
};

struct FileObject : public KernelObject {
	FileObject(SDL_IOStream* p_file) : KernelObject(e_file), m_file(p_file) {}

	SDL_IOStream* m_file;
};

SDL_SpinLock g_handleLock = 0;
std::vector<KernelObject*>* g_handles = NULL;
std::vector<size_t>* g_freeHandles = NULL;

HANDLE AllocateHandle(KernelObject* p_object)
{
	size_t index;

	SDL_LockSpinlock(&g_handleLock);
	if (!g_handles) {
		g_handles = new std::vector<KernelObject*>();
		g_freeHandles = new std::vector<size_t>();
	}

	if (!g_freeHandles->empty()) {
		index = g_freeHandles->back();
		g_freeHandles->pop_back();
		(*g_handles)[index] = p_object;
	}
	else {
		index = g_handles->size();
		g_handles->push_back(p_object);
	}
	SDL_UnlockSpinlock(&g_handleLock);

	return (HANDLE) (uintptr_t) (index + 1);
}

KernelObject* LookupHandle(HANDLE p_handle)
{
	KernelObject* object = NULL;
	size_t index = (size_t) (uintptr_t) p_handle - 1;

	SDL_LockSpinlock(&g_handleLock);
	if (g_handles && index < g_handles->size()) {
		object = (*g_handles)[index];
	}
	SDL_UnlockSpinlock(&g_handleLock);

	return object;
}

KernelObject* FreeHandle(HANDLE p_handle)
{
	KernelObject* object = NULL;
	size_t index = (size_t) (uintptr_t) p_handle - 1;

	SDL_LockSpinlock(&g_handleLock);
	if (g_handles && index < g_handles->size() && (*g_handles)[index]) {
		object = (*g_handles)[index];
		(*g_handles)[index] = NULL;
		g_freeHandles->push_back(index);
	}
	SDL_UnlockSpinlock(&g_handleLock);

	return object;
}

template <class T>
T* LookupHandle(HANDLE p_handle, KernelObject::Type p_type)
{
	KernelObject* object = LookupHandle(p_handle);
	return object && object->m_type == p_type ? static_cast<T*>(object) : NULL;
}

DWORD WaitForMutex(MutexObject* p_mutex, DWORD p_milliseconds)
{
	SDL_ThreadID self = SDL_GetCurrentThreadID();
	Uint64 start = SDL_GetTicks();

	SDL_LockMutex(p_mutex->m_lock);
	while (p_mutex->m_count && p_mutex->m_owner != self) {
		if (p_milliseconds == INFINITE) {
			SDL_WaitCondition(p_mutex->m_released, p_mutex->m_lock);
		}
		else {
			Uint64 elapsed = SDL_GetTicks() - start;
			if (elapsed >= p_milliseconds) {
				SDL_UnlockMutex(p_mutex->m_lock);
				return WAIT_TIMEOUT;
			}

			SDL_WaitConditionTimeout(p_mutex->m_released, p_mutex->m_lock, (Sint32) (p_milliseconds - elapsed));
		}
	}

	p_mutex->m_owner = self;
	p_mutex->m_count++;
	SDL_UnlockMutex(p_mutex->m_lock);
	return WAIT_OBJECT_0;
}

int SDLCALL ThreadEntry(void* p_data)
{
	ThreadObject* thread = static_cast<ThreadObject*>(p_data);
	return (int) ((unsigned (*)(void*)) thread->m_startAddress)(thread->m_argList);
}

} // namespace

VOID WINAPI InitializeCriticalSection(LPCRITICAL_SECTION lpCriticalSection)
{
	lpCriticalSection->mutex = SDL_CreateMutex();
}

VOID WINAPI DeleteCriticalSection(LPCRITICAL_SECTION lpCriticalSection)
{
	SDL_DestroyMutex(lpCriticalSection->mutex);
	lpCriticalSection->mutex = NULL;
}

VOID WINAPI EnterCriticalSection(LPCRITICAL_SECTION lpCriticalSection)
{
	SDL_LockMutex(lpCriticalSection->mutex);
}

VOID WINAPI LeaveCriticalSection(LPCRITICAL_SECTION lpCriticalSection)
{
	SDL_UnlockMutex(lpCriticalSection->mutex);
}

HANDLE WINAPI CreateMutex(LPSECURITY_ATTRIBUTES lpMutexAttributes, BOOL bInitialOwner, LPCSTR lpName)
{
	MutexObject* mutex = new MutexObject();
	if (!mutex->m_lock || !mutex->m_released) {
		delete mutex;
		return NULL;
	}

	if (bInitialOwner) {
		mutex->m_owner = SDL_GetCurrentThreadID();
		mutex->m_count = 1;
	}

	return AllocateHandle(mutex);
}

BOOL WINAPI ReleaseMutex(HANDLE hMutex)
{
	MutexObject* mutex = LookupHandle<MutexObject>(hMutex, KernelObject::e_mutex);
	if (!mutex) {
		return FALSE;
	}

	SDL_LockMutex(mutex->m_lock);
	if (!mutex->m_count || mutex->m_owner != SDL_GetCurrentThreadID()) {
		SDL_UnlockMutex(mutex->m_lock);
		return FALSE;
	}

	if (--mutex->m_count == 0) {
		mutex->m_owner = 0;
		SDL_SignalCondition(mutex->m_released);
	}
	SDL_UnlockMutex(mutex->m_lock);
	return TRUE;
}

HANDLE WINAPI
CreateSemaphore(LPSECURITY_ATTRIBUTES lpSemaphoreAttributes, LONG lInitialCount, LONG lMaximumCount, LPCSTR lpName)
{
	if (lMaximumCount <= 0 || lInitialCount < 0 || lInitialCount > lMaximumCount) {
		return NULL;
	}

	SemaphoreObject* semaphore = new SemaphoreObject(lInitialCount, lMaximumCount);
	if (!semaphore->m_semaphore || !semaphore->m_releaseLock) {
		delete semaphore;
		return NULL;
	}

	return AllocateHandle(semaphore);
}

BOOL WINAPI ReleaseSemaphore(HANDLE hSemaphore, LONG lReleaseCount, LPLONG lpPreviousCount)
{
	SemaphoreObject* semaphore = LookupHandle<SemaphoreObject>(hSemaphore, KernelObject::e_semaphore);
	if (!semaphore || lReleaseCount <= 0) {
		return FALSE;
	}

	SDL_LockMutex(semaphore->m_releaseLock);
	Uint32 count = SDL_GetSemaphoreValue(semaphore->m_semaphore);
	if ((Sint64) count + lReleaseCount > semaphore->m_maximumCount) {
		SDL_UnlockMutex(semaphore->m_releaseLock);
		return FALSE;
	}

	if (lpPreviousCount) {
		*lpPreviousCount = (LONG) count;
	}

	for (LONG i = 0; i < lReleaseCount; i++) {
		SDL_SignalSemaphore(semaphore->m_semaphore);
	}
	SDL_UnlockMutex(semaphore->m_releaseLock);
	return TRUE;
}

DWORD WINAPI WaitForSingleObject(HANDLE hHandle, DWORD dwMilliseconds)
{
	KernelObject* object = LookupHandle(hHandle);
	if (!object) {
		return WAIT_FAILED;
	}

	switch (object->m_type) {
	case KernelObject::e_mutex:
		return WaitForMutex(static_cast<MutexObject*>(object), dwMilliseconds);
	case KernelObject::e_semaphore: {
		Sint32 timeout = dwMilliseconds == INFINITE ? -1 : (Sint32) SDL_min(dwMilliseconds, (DWORD) SDL_MAX_SINT32);
		if (SDL_WaitSemaphoreTimeout(static_cast<SemaphoreObject*>(object)->m_semaphore, timeout)) {
			return WAIT_OBJECT_0;
		}
		return WAIT_TIMEOUT;
	}
	default:
		MINIWIN_NOT_IMPLEMENTED();
		return WAIT_FAILED;
	}
}

BOOL WINAPI CloseHandle(HANDLE hObject)
{
	KernelObject* object = FreeHandle(hObject);
	if (!object) {
		return FALSE;
	}

	BOOL result = TRUE;
	if (object->m_type == KernelObject::e_file) {
		result = SDL_CloseIO(static_cast<FileObject*>(object)->m_file);
	}

	delete object;
	return result;
}

DWORD WINAPI ResumeThread(HANDLE hThread)
{
	if (!LookupHandle<ThreadObject>(hThread, KernelObject::e_thread)) {
		return (DWORD) -1;
	}

	return 0;
}

DWORD WINAPI SuspendThread(HANDLE hThread)
{
	MINIWIN_NOT_IMPLEMENTED();
	return (DWORD) -1;
}

BOOL WINAPI TerminateThread(HANDLE hThread, DWORD dwExitCode)
{
	MINIWIN_NOT_IMPLEMENTED();
	return FALSE;
}

int WINAPI GetThreadPriority(HANDLE hThread)
{
	return THREAD_PRIORITY_NORMAL;
}

BOOL WINAPI SetThreadPriority(HANDLE hThread, int nPriority)
{
	MINIWIN_NOT_IMPLEMENTED();
	return FALSE;
}

uintptr_t Miniwin_beginthreadex(
	void* security,
	unsigned stack_size,
	unsigned(__stdcall* start_address)(void*),
	void* arglist,
	unsigned initflag,
	unsigned* thrdaddr
)
{
	if (initflag != 0) {
		MINIWIN_NOT_IMPLEMENTED();
		return 0;
	}

	ThreadObject* thread = new ThreadObject(start_address, arglist);
	thread->m_thread = SDL_CreateThread(ThreadEntry, NULL, thread);
	if (!thread->m_thread) {
		delete thread;
		return 0;
	}

	if (thrdaddr) {
		*thrdaddr = (unsigned) SDL_GetThreadID(thread->m_thread);
	}

	return (uintptr_t) AllocateHandle(thread);
}

HANDLE Miniwin_CreateFileHandle(SDL_IOStream* p_file)
{
	return AllocateHandle(new FileObject(p_file));
}

SDL_IOStream* Miniwin_GetFileStream(HANDLE p_handle)
{
	FileObject* file = LookupHandle<FileObject>(p_handle, KernelObject::e_file);
	return file ? file->m_file : NULL;
}
