#pragma once

#include "extensions/extensions.h"
#include "legoworld.h"
#include "mxactionnotificationparam.h"
#include "mxatom.h"

#include <map>
#include <vector>

namespace si
{
class Core;
}

namespace Extensions
{
class SiLoaderExt {
public:
	typedef std::pair<MxAtomId, MxU32> StreamObject;

	static void Initialize();
	static bool Load();
	static std::optional<MxCore*> HandleFind(const MxAtomId& p_atom, MxU32 p_id, LegoWorld* p_world);
	static std::optional<MxResult> HandleStart(MxDSAction& p_action);
	static MxBool HandleWorld(LegoWorld* p_world);
	static std::optional<MxBool> HandleRemove(const MxAtomId& p_atom, MxU32 p_id, LegoWorld* p_world);
	static std::optional<MxBool> HandleDelete(MxDSAction& p_action);
	static MxBool HandleEndAction(MxNotificationParam& p_param);
	static MxBool HandleEnable(LegoWorld* p_world, MxBool p_enable);
	static MxBool HandlePresenterEnable(MxPresenter* p_presenter, MxBool p_enable);
	static std::optional<MxBool> HandleNotifyCurrentEntity(LegoWorld* p_world, const MxNotificationParam& p_param);

	static const std::vector<std::string>& GetFiles() { return files; }

	static std::map<std::string, std::string> options;
	static bool enabled;

private:
	static std::vector<std::string> files;
	static std::vector<std::string> directives;
	static std::vector<std::pair<StreamObject, StreamObject>> startWith;
	static std::vector<std::pair<StreamObject, StreamObject>> removeWith;
	static std::vector<std::pair<StreamObject, StreamObject>> enableWith;
	static std::vector<std::pair<StreamObject, StreamObject>> replace;
	static std::vector<std::pair<StreamObject, StreamObject>> prepend;
	static std::vector<StreamObject> fullScreenMovie;
	static std::vector<StreamObject> disable3d;
	static std::vector<StreamObject> firedPrepend;

	static bool LoadFile(const char* p_file);
	static bool LoadDirective(const char* p_directive);
	static MxStreamController* OpenStream(const char* p_file);
	static void EnableObject(const StreamObject& p_object, MxBool p_enable);
	static void ParseExtra(const MxAtomId& p_atom, si::Core* p_core);
	static bool IsWorld(const StreamObject& p_object);
};

namespace SI
{
#ifdef EXTENSIONS
constexpr auto Load = &SiLoaderExt::Load;
constexpr auto HandleFind = &SiLoaderExt::HandleFind;
constexpr auto HandleStart = &SiLoaderExt::HandleStart;
constexpr auto HandleWorld = &SiLoaderExt::HandleWorld;
constexpr auto HandleRemove = &SiLoaderExt::HandleRemove;
constexpr auto HandleDelete = &SiLoaderExt::HandleDelete;
constexpr auto HandleEndAction = &SiLoaderExt::HandleEndAction;
constexpr auto HandleEnable = &SiLoaderExt::HandleEnable;
constexpr auto HandlePresenterEnable = &SiLoaderExt::HandlePresenterEnable;
constexpr auto HandleNotifyCurrentEntity = &SiLoaderExt::HandleNotifyCurrentEntity;
#else
constexpr decltype(&SiLoaderExt::Load) Load = nullptr;
constexpr decltype(&SiLoaderExt::HandleFind) HandleFind = nullptr;
constexpr decltype(&SiLoaderExt::HandleStart) HandleStart = nullptr;
constexpr decltype(&SiLoaderExt::HandleWorld) HandleWorld = nullptr;
constexpr decltype(&SiLoaderExt::HandleRemove) HandleRemove = nullptr;
constexpr decltype(&SiLoaderExt::HandleDelete) HandleDelete = nullptr;
constexpr decltype(&SiLoaderExt::HandleEndAction) HandleEndAction = nullptr;
constexpr decltype(&SiLoaderExt::HandleEnable) HandleEnable = nullptr;
constexpr decltype(&SiLoaderExt::HandlePresenterEnable) HandlePresenterEnable = nullptr;
constexpr decltype(&SiLoaderExt::HandleNotifyCurrentEntity) HandleNotifyCurrentEntity = nullptr;
#endif
} // namespace SI

}; // namespace Extensions
