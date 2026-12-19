#include "miniwin.h"
#include "miniwin/windows.h"

#include <SDL3/SDL.h>
#include <map>
#include <utility>

#define MINIWIN_PROP_MESSAGE_STATE_POINTER "miniwin.message.state"

namespace
{
struct Timer {
	SDL_TimerID m_sdlTimer;
	SDL_WindowID m_windowId;
	Uint32 m_generation;
	bool m_pending;
};

typedef std::pair<HWND, UINT_PTR> TimerKey;

struct MessageState {
	Uint32 m_eventType;
	SDL_Mutex* m_mutex;
	std::map<TimerKey, Timer> m_timers;
	Uint32 m_nextGeneration;
};

MessageState* GetMessageState(bool p_create)
{
	SDL_PropertiesID props = SDL_GetGlobalProperties();
	MessageState* state = (MessageState*) SDL_GetPointerProperty(props, MINIWIN_PROP_MESSAGE_STATE_POINTER, NULL);

	if (!state && p_create && SDL_LockProperties(props)) {
		state = (MessageState*) SDL_GetPointerProperty(props, MINIWIN_PROP_MESSAGE_STATE_POINTER, NULL);

		if (!state) {
			Uint32 eventType = SDL_RegisterEvents(1);
			SDL_Mutex* mutex = SDL_CreateMutex();

			if (eventType && mutex) {
				state = new MessageState{eventType, mutex, {}, 1};
				SDL_SetPointerProperty(props, MINIWIN_PROP_MESSAGE_STATE_POINTER, state);
			}
			else if (mutex) {
				SDL_DestroyMutex(mutex);
			}
		}

		SDL_UnlockProperties(props);
	}

	return state;
}

SDL_WindowID GetWindowId(HWND hWnd)
{
	return hWnd ? SDL_GetWindowID(reinterpret_cast<SDL_Window*>(hWnd)) : 0;
}

bool PushMessage(MessageState* p_state, SDL_WindowID p_windowId, UINT Msg, void* data1, void* data2)
{
	SDL_Event event;
	SDL_zero(event);
	event.type = p_state->m_eventType;
	event.user.windowID = p_windowId;
	event.user.code = (Sint32) Msg;
	event.user.data1 = data1;
	event.user.data2 = data2;
	return SDL_PushEvent(&event);
}

Uint32 SDLCALL TimerCallback(void* userdata, SDL_TimerID timerID, Uint32 interval)
{
	MessageState* state = GetMessageState(false);
	Uint32 generation = (Uint32) (uintptr_t) userdata;

	SDL_WindowID windowId = 0;
	UINT_PTR id = 0;
	bool push = false;

	SDL_LockMutex(state->m_mutex);
	for (auto& [key, timer] : state->m_timers) {
		if (timer.m_generation == generation) {
			if (!timer.m_pending) {
				timer.m_pending = true;
				windowId = timer.m_windowId;
				id = key.second;
				push = true;
			}
			break;
		}
	}
	SDL_UnlockMutex(state->m_mutex);

	if (push) {
		PushMessage(state, windowId, WM_TIMER, (void*) id, (void*) (uintptr_t) generation);
	}

	return interval;
}
} // namespace

BOOL PostMessage(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
	MessageState* state = GetMessageState(true);
	if (!state) {
		return FALSE;
	}

	return PushMessage(state, GetWindowId(hWnd), Msg, (void*) wParam, (void*) lParam);
}

UINT_PTR SetTimer(HWND hWnd, UINT_PTR nIDEvent, UINT uElapse, TIMERPROC lpTimerFunc)
{
	if (lpTimerFunc) {
		MINIWIN_NOT_IMPLEMENTED();
	}

	MessageState* state = GetMessageState(true);
	if (!state) {
		return 0;
	}

	SDL_LockMutex(state->m_mutex);

	TimerKey key(hWnd, nIDEvent);
	auto it = state->m_timers.find(key);
	if (it != state->m_timers.end()) {
		SDL_RemoveTimer(it->second.m_sdlTimer);
		state->m_timers.erase(it);
	}

	Uint32 generation = state->m_nextGeneration++;
	SDL_TimerID sdlTimer = SDL_AddTimer(uElapse, TimerCallback, (void*) (uintptr_t) generation);
	UINT_PTR result = 0;
	if (sdlTimer) {
		state->m_timers[key] = {sdlTimer, GetWindowId(hWnd), generation, false};
		result = nIDEvent;
	}

	SDL_UnlockMutex(state->m_mutex);
	return result;
}

BOOL KillTimer(HWND hWnd, UINT_PTR uIDEvent)
{
	MessageState* state = GetMessageState(false);
	if (!state) {
		return FALSE;
	}

	SDL_LockMutex(state->m_mutex);

	BOOL result = FALSE;
	auto it = state->m_timers.find(TimerKey(hWnd, uIDEvent));
	if (it != state->m_timers.end()) {
		SDL_RemoveTimer(it->second.m_sdlTimer);
		state->m_timers.erase(it);
		result = TRUE;
	}

	SDL_UnlockMutex(state->m_mutex);
	return result;
}

void Miniwin_KillTimers()
{
	MessageState* state = GetMessageState(false);
	if (!state) {
		return;
	}

	SDL_LockMutex(state->m_mutex);
	for (auto& [key, timer] : state->m_timers) {
		SDL_RemoveTimer(timer.m_sdlTimer);
	}
	state->m_timers.clear();
	SDL_UnlockMutex(state->m_mutex);
}

BOOL Miniwin_TranslateEvent(const SDL_Event* p_event, LPMSG p_msg)
{
	if (p_event->type < SDL_EVENT_USER || p_event->type > SDL_EVENT_LAST) {
		return FALSE;
	}

	MessageState* state = GetMessageState(false);
	if (!state || p_event->type != state->m_eventType) {
		return FALSE;
	}

	HWND hWnd = reinterpret_cast<HWND>(p_event->user.windowID ? SDL_GetWindowFromID(p_event->user.windowID) : NULL);

	if ((UINT) p_event->user.code == WM_TIMER) {
		BOOL live = FALSE;

		SDL_LockMutex(state->m_mutex);
		auto it = state->m_timers.find(TimerKey(hWnd, (UINT_PTR) p_event->user.data1));
		if (it != state->m_timers.end() && it->second.m_generation == (Uint32) (uintptr_t) p_event->user.data2) {
			it->second.m_pending = false;
			live = TRUE;
		}
		SDL_UnlockMutex(state->m_mutex);

		if (!live) {
			return FALSE;
		}

		p_msg->lParam = 0;
	}
	else {
		p_msg->lParam = (LPARAM) p_event->user.data2;
	}

	p_msg->hwnd = hWnd;
	p_msg->message = (UINT) p_event->user.code;
	p_msg->wParam = (WPARAM) p_event->user.data1;
	p_msg->time = (DWORD) SDL_NS_TO_MS(p_event->user.timestamp);
	return TRUE;
}
