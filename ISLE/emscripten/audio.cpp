#include "audio.h"

#include "../isleapp.h"
#include "../platform/platform.h"
#include "legomain.h"
#include "misc.h"

#include <SDL3/SDL_keyboard.h>
#include <emscripten.h>
#include <emscripten/proxying.h>
#include <pthread.h>

static pthread_t g_gameThread;
static bool g_audioInterrupted = false;

static void HandleAudioInterruption(void* p_interrupted)
{
	IslePlatform::FrameLock lock;

	if (!g_isle || !Lego()) {
		return;
	}

	g_audioInterrupted = p_interrupted != NULL;

	if (g_audioInterrupted) {
		Lego()->Pause();
	}
	else if (g_isle->GetActiveInBackground() || SDL_GetKeyboardFocus()) {
		g_isle->SetWindowActive(TRUE);
		Lego()->Resume();
	}
}

extern "C" EMSCRIPTEN_KEEPALIVE void Emscripten_SetAudioInterrupted(bool p_interrupted)
{
	emscripten_proxy_async(
		emscripten_proxy_get_system_queue(),
		g_gameThread,
		[](void* p_arg) { emscripten_async_call(HandleAudioInterruption, p_arg, 0); },
		(void*) (intptr_t) p_interrupted
	);
}

void Emscripten_SetupAudioInterruption()
{
	g_gameThread = pthread_self();

	// clang-format off
	MAIN_THREAD_EM_ASM({
		const context = Module["SDL3"] && Module["SDL3"].audioContext;
		if (!context) {
			return;
		}

		let interrupted = false;
		let visible = document.visibilityState === "visible";
		let timer = 0;
		let clock = 0;
		let deadline = 0;

		const setInterrupted = function(value) {
			if (interrupted !== value) {
				interrupted = value;
				_Emscripten_SetAudioInterrupted(value);
			}
		};

		const check = function() {
			const running = context.state === "running";

			if (context.state === "closed" || (running && context.currentTime > clock)) {
				clearInterval(timer);
				timer = 0;
				setInterrupted(false);
			}
			else if (visible && performance.now() > deadline) {
				deadline = Infinity;
				setInterrupted(false);

				if (running) {
					context.suspend().catch(function() {});
				}
			}
		};

		const update = function(event) {
			const changed = event.type === "visibilitychange";

			if (changed) {
				visible = document.visibilityState === "visible";
			}

			const returned = changed && visible;
			const interruption = context.state === "interrupted";
			const suspended = visible && context.state === "suspended" && context.currentTime > 0;
			const silent = returned && context.currentTime > 0 && context.currentTime === clock;
			const lost = interruption || (returned && suspended) || (navigator.audioSession && (suspended || silent));

			if (!timer) {
				if (lost || changed) {
					clock = context.currentTime;
				}

				if (!lost) {
					return;
				}
			}

			if (!timer || interruption || returned) {
				deadline = performance.now() + 3000;
				setInterrupted(true);
			}

			if (!timer) {
				timer = setInterval(check, 20);
			}

			if (suspended) {
				context.resume().catch(function() {});
			}
		};

		context.addEventListener("statechange", update);
		document.addEventListener("visibilitychange", update);
	});
	// clang-format on
}

bool Emscripten_IsAudioInterrupted()
{
	return g_audioInterrupted;
}
