#pragma once

#include "extensions/extensions.h"
#include "legogamestate.h"
#include "mxtypes.h"

#include <SDL3/SDL_events.h>
#include <map>
#include <string>

class LegoControlManagerNotificationParam;
class LegoWorld;
class MxNotificationParam;
class MxPresenter;

namespace Extensions
{
class KioskExt {
public:
	static void Initialize();

	static MxBool HandleInfocenterReady();
	static MxBool HandleSwitchArea(LegoGameState::Area p_area);
	static MxBool HandleSaveLoad();
	static MxBool HandleCameraTrigger();
	static MxBool HandleRegistered();
	static MxBool HandleTickleControl(const char* p_controlName);
	static MxBool HandleBuildIntro(MxPresenter* p_music);
	static MxBool HandleRaceStart();
	static void HandleNotifyCurrentEntity(LegoWorld* p_world, const MxNotificationParam& p_param);
	static MxBool HandleControl(const LegoControlManagerNotificationParam& p_param);
	static MxBool HandleROIClick();

	LEGO1_EXPORT static bool IsEnabled();
	LEGO1_EXPORT static bool IsBooted();
	LEGO1_EXPORT static void Tick();
	LEGO1_EXPORT static MxBool FilterSDLEvent(SDL_Event* p_event);
	LEGO1_EXPORT static bool IsKnownScenario(const char* p_id);
	LEGO1_EXPORT static void ListScenarios();

	LEGO1_EXPORT static void RequestStart();
	LEGO1_EXPORT static void RequestAbort();

	static MxBool PickInfocenterDestination(MxU8 p_actorId, LegoGameState::Area p_destination);
	LEGO1_EXPORT static MxBool IsValidNumber(const char* p_name, const char* p_value, MxS32 p_min, MxS32 p_max);

	static std::map<std::string, std::string> options;
	static bool enabled;
};

namespace Kiosk
{
#ifdef EXTENSIONS
constexpr auto HandleInfocenterReady = &KioskExt::HandleInfocenterReady;
constexpr auto HandleSwitchArea = &KioskExt::HandleSwitchArea;
constexpr auto HandleSaveLoad = &KioskExt::HandleSaveLoad;
constexpr auto HandleCameraTrigger = &KioskExt::HandleCameraTrigger;
constexpr auto HandleRegistered = &KioskExt::HandleRegistered;
constexpr auto HandleTickleControl = &KioskExt::HandleTickleControl;
constexpr auto HandleBuildIntro = &KioskExt::HandleBuildIntro;
constexpr auto HandleRaceStart = &KioskExt::HandleRaceStart;
constexpr auto HandleNotifyCurrentEntity = &KioskExt::HandleNotifyCurrentEntity;
constexpr auto HandleControl = &KioskExt::HandleControl;
constexpr auto HandleROIClick = &KioskExt::HandleROIClick;
constexpr auto Tick = &KioskExt::Tick;
constexpr auto FilterSDLEvent = &KioskExt::FilterSDLEvent;
#else
constexpr decltype(&KioskExt::HandleInfocenterReady) HandleInfocenterReady = nullptr;
constexpr decltype(&KioskExt::HandleSwitchArea) HandleSwitchArea = nullptr;
constexpr decltype(&KioskExt::HandleSaveLoad) HandleSaveLoad = nullptr;
constexpr decltype(&KioskExt::HandleCameraTrigger) HandleCameraTrigger = nullptr;
constexpr decltype(&KioskExt::HandleRegistered) HandleRegistered = nullptr;
constexpr decltype(&KioskExt::HandleTickleControl) HandleTickleControl = nullptr;
constexpr decltype(&KioskExt::HandleBuildIntro) HandleBuildIntro = nullptr;
constexpr decltype(&KioskExt::HandleRaceStart) HandleRaceStart = nullptr;
constexpr decltype(&KioskExt::HandleNotifyCurrentEntity) HandleNotifyCurrentEntity = nullptr;
constexpr decltype(&KioskExt::HandleControl) HandleControl = nullptr;
constexpr decltype(&KioskExt::HandleROIClick) HandleROIClick = nullptr;
constexpr decltype(&KioskExt::Tick) Tick = nullptr;
constexpr decltype(&KioskExt::FilterSDLEvent) FilterSDLEvent = nullptr;
#endif
} // namespace Kiosk
}; // namespace Extensions
