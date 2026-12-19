#include "isleapp.h"
#include "legomain.h"
#include "misc.h"
#include "mxmain.h"
#include "mxstring.h"

#include <SDL3/SDL.h>
#include <assert.h>

#ifdef __EMSCRIPTEN__
#include "emscripten/filesystem.h"
#endif

#ifdef IOS
#include "ios/filepicker.h"
#endif

#ifdef ANDROID
#include "android/filepicker.h"
#endif

const char* g_files[46] = {
	"/LEGO/Scripts/CREDITS.SI",
	"/LEGO/Scripts/INTRO.SI",
	"/LEGO/Scripts/NOCD.SI",
	"/LEGO/Scripts/SNDANIM.SI",
	"/LEGO/Scripts/Act2/ACT2MAIN.SI",
	"/LEGO/Scripts/Act3/ACT3.SI",
	"/LEGO/Scripts/Build/COPTER.SI",
	"/LEGO/Scripts/Build/DUNECAR.SI",
	"/LEGO/Scripts/Build/JETSKI.SI",
	"/LEGO/Scripts/Build/RACECAR.SI",
	"/LEGO/Scripts/Garage/GARAGE.SI",
	"/LEGO/Scripts/Hospital/HOSPITAL.SI",
	"/LEGO/Scripts/Infocntr/ELEVBOTT.SI",
	"/LEGO/Scripts/Infocntr/HISTBOOK.SI",
	"/LEGO/Scripts/Infocntr/INFODOOR.SI",
	"/LEGO/Scripts/Infocntr/INFOMAIN.SI",
	"/LEGO/Scripts/Infocntr/INFOSCOR.SI",
	"/LEGO/Scripts/Infocntr/REGBOOK.SI",
	"/LEGO/Scripts/Isle/ISLE.SI",
	"/LEGO/Scripts/Isle/JUKEBOX.SI",
	"/LEGO/Scripts/Isle/JUKEBOXW.SI",
	"/LEGO/Scripts/Police/POLICE.SI",
	"/LEGO/Scripts/Race/CARRACE.SI",
	"/LEGO/Scripts/Race/CARRACER.SI",
	"/LEGO/Scripts/Race/JETRACE.SI",
	"/LEGO/Scripts/Race/JETRACER.SI",
	"/LEGO/data/ACT1INF.DTA",
	"/LEGO/data/ACT2INF.DTA",
	"/LEGO/data/ACT3INF.DTA",
	"/LEGO/data/BLDDINF.DTA",
	"/LEGO/data/BLDHINF.DTA",
	"/LEGO/data/BLDJINF.DTA",
	"/LEGO/data/BLDRINF.DTA",
	"/LEGO/data/GMAININF.DTA",
	"/LEGO/data/HOSPINF.DTA",
	"/LEGO/data/ICUBEINF.DTA",
	"/LEGO/data/IELEVINF.DTA",
	"/LEGO/data/IISLEINF.DTA",
	"/LEGO/data/IMAININF.DTA",
	"/LEGO/data/IREGINF.DTA",
	"/LEGO/data/OBSTINF.DTA",
	"/LEGO/data/PMAININF.DTA",
	"/LEGO/data/RACCINF.DTA",
	"/LEGO/data/RACJINF.DTA",
	"/LEGO/data/WORLD.WDB",
	"/LEGO/data/testinf.dta",
};

const char* g_textures[120] = {
	"bank01.gif",   "beach.gif",    "black.gif",     "bowtie.gif",   "brela_01.gif", "bth1chst.gif", "bth2chst.gif",
	"capch.gif",    "capdb.gif",    "capjs.gif",     "capmd.gif",    "caprc.gif",    "cave_24x.gif", "caverocx.gif",
	"caverokx.gif", "cheker01.gif", "construct.gif", "copchest.gif", "dbfrfn.gif",   "doctor.gif",   "dogface.gif",
	"dummy.gif",    "e.gif",        "flowers.gif",   "fruit.gif",    "gasroad.gif",  "gdface.gif",   "g.gif",
	"grassx.gif",   "infochst.gif", "infoface.gif",  "jailpad.gif",  "jfrnt.gif",    "jsfrnt4.gif",  "jsfrnt.gif",
	"jside.gif",    "jswnsh5.gif",  "jswnsh.gif",    "l6.gif",       "l.gif",        "mamachst.gif", "mamaface.gif",
	"mamamap.gif",  "mech.gif",     "medic01.gif",   "mitesx.gif",   "mustache.gif", "nickchst.gif", "nickface.gif",
	"nickmap.gif",  "nopizza.gif",  "norachst.gif",  "noraface.gif", "noramap.gif",  "nwcurve.gif",  "octan01.gif",
	"octsq01.gif",  "o.gif",        "papachst.gif",  "papaface.gif", "papamap.gif",  "pebblesx.gif", "pepperha.gif",
	"peppizza.gif", "peppmap.gif",  "peprchst.gif",  "peprface.gif", "pianokys.gif", "pizcurve.gif", "pizza01.gif",
	"pizza.gif",    "polbar01.gif", "polbla01.gif",  "polkadot.gif", "polwhi01.gif", "postchst.gif", "post.gif",
	"rac1chst.gif", "rac2chst.gif", "radar.gif",     "raddis01.gif", "rcback.gif",   "rc-butn.gif",  "rcfrnt5.gif",
	"rcfrnt6.gif",  "rcfrnt7.gif",  "rcfrnt.gif",    "rcside1.gif",  "rcside2.gif",  "rcside3.gif",  "rctail.gif",
	"redskul.gif",  "relrel01.gif", "road1way.gif",  "road3wa2.gif", "road3wa3.gif", "road3way.gif", "road4way.gif",
	"roadstr8.gif", "rockx.gif",    "roofpiz.gif",   "sandredx.gif", "se_curve.gif", "shftchst.gif", "shftface2.gif",
	"shftface.gif", "shldwn02.gif", "skull.gif",     "smile.gif",    "smileshd.gif", "supr2_01.gif", "tightcrv.gif",
	"unkchst.gif",  "val_02.gif",   "vest.gif",      "water2x.gif",  "w_curve.gif",  "wnbars.gif",   "woman.gif",
	"womanshd.gif"
};

MxResult IsleApp::VerifyFilesystem()
{
#ifdef __EMSCRIPTEN__
	Emscripten_SetupFilesystem();
#else
	for (const char* file : g_files) {
		const char* searchPaths[] = {".", m_hdPath, m_cdPath};
		bool found = false;
		MxString attempts;

		for (const char* base : searchPaths) {
			MxString path(base);
			path += file;
			path.MapPathToFilesystem();

			if (SDL_GetPathInfo(path.GetData(), NULL)) {
				found = true;
				break;
			}

			attempts += "\n";
			attempts += path.GetData();
			attempts += " (";
			attempts += SDL_GetError();
			attempts += ")";
		}

		if (!found) {
#ifdef ANDROID
			if (Android_TryImportGameFiles(reinterpret_cast<SDL_Window*>(m_windowHandle), m_iniPath, &m_hdPath)) {
				MxOmni::SetHD(m_hdPath);
				MxOmni::SetCD(m_cdPath);
				return VerifyFilesystem();
			}
#endif
#ifdef IOS
			if (IOS_TryImportGameFiles(reinterpret_cast<SDL_Window*>(m_windowHandle), m_hdPath)) {
				MxOmni::SetHD(m_hdPath);
				MxOmni::SetCD(m_cdPath);
				return VerifyFilesystem();
			}
#endif

			char buffer[1024];
			SDL_snprintf(
				buffer,
				sizeof(buffer),
				"\"LEGO® Island\" failed to start.\nPlease make sure the file %s is located in either diskpath or "
				"cdpath.%s",
				file,
				attempts.GetData()
			);

			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", buffer);
			SDL_strlcpy(g_startupError, buffer, sizeof(g_startupError));
			return FAILURE;
		}
	}
#endif

	return SUCCESS;
}

void IsleApp::DetectGameVersion()
{
	const char* file = "/lego/scripts/infocntr/infomain.si";
	SDL_PathInfo info;
	bool success = false;

	MxString path = MxString(m_hdPath) + file;
	path.MapPathToFilesystem();
	if (!(success = SDL_GetPathInfo(path.GetData(), &info))) {
		path = MxString(m_cdPath) + file;
		path.MapPathToFilesystem();
		success = SDL_GetPathInfo(path.GetData(), &info);
	}

	assert(success);

	// File sizes of INFOMAIN.SI in English 1.0 and Japanese 1.0
	Lego()->SetVersion10(info.size == 58130432 || info.size == 57737216);

	if (Lego()->IsVersion10()) {
		SDL_Log("Detected game version 1.0");
		SDL_SetWindowTitle(reinterpret_cast<SDL_Window*>(m_windowHandle), "Lego Island");
	}
	else {
		SDL_Log("Detected game version 1.1");
	}
}
