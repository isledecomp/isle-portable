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
		let timer = 0;
		let lostAt = 0;
		let deadline = 0;
		let restartAt = 0;

		const setInterrupted = function(value) {
			if (interrupted !== value) {
				interrupted = value;
				_Emscripten_SetAudioInterrupted(value);
			}
		};

		const check = function() {
			const now = performance.now();

			if (context.state === "closed") {
				clearInterval(timer);
				timer = 0;
			}
			else if (context.state === "running" && context.currentTime > lostAt) {
				clearInterval(timer);
				timer = 0;
				setInterrupted(false);
			}
			else if (document.visibilityState === "visible") {
				if (context.state === "running" && now > restartAt) {
					restartAt = now + 300;
					context.suspend().catch(function() {});
				}

				if (now > deadline) {
					setInterrupted(false);
				}
			}
		};

		const update = function(event) {
			const visible = document.visibilityState === "visible";
			const returned = visible && event.type === "visibilitychange";
			const suspended = context.state === "suspended";
			const lost = context.state === "interrupted" || (returned && suspended && context.currentTime > 0);

			if (lost && !timer) {
				lostAt = context.currentTime;
				timer = setInterval(check, 20);
			}
			else if (!timer) {
				return;
			}

			if (lost || returned) {
				deadline = performance.now() + 1000;
				setInterrupted(true);
			}

			restartAt = performance.now() + 300;

			if (visible && suspended) {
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
