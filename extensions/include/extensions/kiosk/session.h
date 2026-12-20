#pragma once

#include "mxtypes.h"

#include <SDL3/SDL_stdinc.h>

namespace Extensions
{
namespace KioskSession
{
MxS32 GetStep();
Uint64 GetStepTime();
void SetStep(MxS32 p_step, Uint64 p_now);
MxBool Settled(MxBool p_ready, Uint64 p_now);
MxBool ReadyToShow(MxBool p_ready);

void Playing(const char* p_phase, Uint64 p_now);
void Cover(const char* p_phase);
void BeginFinale(const char* p_phase, Uint64 p_now, Uint64 p_timeout = 40000);
MxBool FinaleOver(Uint64 p_now);
void MarkFinaleDone();
void HoldScenes(MxBool p_hold);
void End(const char* p_reason, const char* p_result);

const char* GetOption(const char* p_key);
} // namespace KioskSession
} // namespace Extensions
