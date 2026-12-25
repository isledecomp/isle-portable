#pragma once

#include "mxmisc.h"
#include "mxtimer.h"

#include <SDL3/SDL_stdinc.h>

namespace Extensions
{
namespace Common
{

class TickTimer {
public:
	float Advance()
	{
		MxLong time = Timer()->GetTime();
		float deltaTime = SDL_clamp((time - m_lastTime) / 1000.0f, 0.0f, MAX_DELTA);
		m_lastTime = time;
		return deltaTime;
	}

private:
	static constexpr float MAX_DELTA = 0.1f;

	MxLong m_lastTime = 0;
};

} // namespace Common
} // namespace Extensions
