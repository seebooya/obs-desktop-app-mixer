#include <obs-frontend-api.h>
#include <obs-module.h>

#include "obs/mixer-source.hpp"
#include "obs/plugin-locale.hpp"
#include "obs/source-registry.hpp"
#include "plugin-support.h"
#include "ui/mixer-dock-widget.hpp"

#include <QMetaObject>
#include <QPointer>
#include <QSettings>

#include <string>

OBS_DECLARE_MODULE()

namespace {

lookup_t *gModuleLookup = nullptr;
std::string gObsSystemLocale = "en-US";
std::string gLanguageOverride = "auto";

void reloadLocaleLookup()
{
	if (gModuleLookup) {
		text_lookup_destroy(gModuleLookup);
		gModuleLookup = nullptr;
	}
	const std::string effective =
		(gLanguageOverride == "ru-RU" || gLanguageOverride == "en-US") ? gLanguageOverride : gObsSystemLocale;
	gModuleLookup = obs_module_load_locale(obs_current_module(), "en-US", effective.c_str());
}

} // namespace

extern "C" {

const char *obs_module_text(const char *val)
{
	const char *out = val;
	if (gModuleLookup) {
		text_lookup_getstr(gModuleLookup, val, &out);
	}
	return out;
}

MODULE_EXPORT bool obs_module_get_string(const char *val, const char **out)
{
	if (!gModuleLookup) {
		return false;
	}
	return text_lookup_getstr(gModuleLookup, val, out);
}

MODULE_EXPORT void obs_module_set_locale(const char *locale)
{
	gObsSystemLocale = (locale && locale[0] != '\0') ? std::string(locale) : std::string("en-US");
	QSettings uiSettings("obs-desktop-app-mixer", "DockUI");
	const QString saved = uiSettings.value("language", "auto").toString();
	if (saved == "ru-RU" || saved == "en-US") {
		gLanguageOverride = saved.toStdString();
	} else {
		gLanguageOverride = "auto";
	}
	reloadLocaleLookup();
}

MODULE_EXPORT void obs_module_free_locale(void)
{
	if (gModuleLookup) {
		text_lookup_destroy(gModuleLookup);
		gModuleLookup = nullptr;
	}
}

} // extern "C"

namespace obs_app_mixer {

std::string getLanguageOverride()
{
	return gLanguageOverride;
}

void setLanguageOverride(const std::string &langCode)
{
	if (langCode == "ru-RU" || langCode == "en-US") {
		gLanguageOverride = langCode;
	} else {
		gLanguageOverride = "auto";
	}
	QSettings uiSettings("obs-desktop-app-mixer", "DockUI");
	uiSettings.setValue("language", QString::fromStdString(gLanguageOverride));
	reloadLocaleLookup();
}

} // namespace obs_app_mixer

namespace {

constexpr const char *kDockId = "obs_desktop_app_mixer_dock";
QPointer<obs_app_mixer::ui::MixerDockWidget> gDockWidget;

void syncActiveSceneToControllers(bool allowFade)
{
	obs_source_t *sceneSrc = obs_frontend_get_current_scene();
	if (!sceneSrc) {
		return;
	}
	const char *uuid = obs_source_get_uuid(sceneSrc);
	const char *name = obs_source_get_name(sceneSrc);
	const std::string sceneName = name ? std::string(name) : std::string();
	const std::string sceneKey = (uuid && uuid[0] != '\0') ? std::string(uuid) : sceneName;
	obs_source_release(sceneSrc);

	if (sceneKey.empty()) {
		return;
	}

	uint32_t fadeMs = 0;
	if (allowFade) {
		const int dur = obs_frontend_get_transition_duration();
		if (dur > 0) {
			fadeMs = static_cast<uint32_t>(dur);
		}
	}

	const auto controllers = obs_app_mixer::SourceRegistry::instance().listControllers();
	for (const auto &ctrl : controllers) {
		if (ctrl && ctrl->isAlive()) {
			ctrl->setActiveScene(sceneKey, sceneName, fadeMs);
		}
	}
}

void onFrontendEvent(enum obs_frontend_event event, void *)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		syncActiveSceneToControllers(true);
		if (gDockWidget) {
			QMetaObject::invokeMethod(
				gDockWidget,
				[]() {
					if (gDockWidget) {
						gDockWidget->refreshSourceList();
					}
				},
				Qt::QueuedConnection);
		}
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
		syncActiveSceneToControllers(false);
		if (gDockWidget) {
			QMetaObject::invokeMethod(
				gDockWidget,
				[]() {
					if (gDockWidget) {
						gDockWidget->refreshSourceList();
					}
				},
				Qt::QueuedConnection);
		}
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		gDockWidget = nullptr;
		break;
	default:
		break;
	}
}

} // namespace

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("Plugin.Description");
}

bool obs_module_load(void)
{
	obs_app_mixer::registerMixerSource();

	gDockWidget = new obs_app_mixer::ui::MixerDockWidget();
	obs_frontend_add_dock_by_id(kDockId, obs_module_text("Dock.Title"), gDockWidget.data());
	obs_frontend_add_event_callback(onFrontendEvent, nullptr);

	obs_log(LOG_INFO, "plugin loaded successfully (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(onFrontendEvent, nullptr);
	obs_frontend_remove_dock(kDockId);
	gDockWidget = nullptr;

	obs_log(LOG_INFO, "plugin unloaded");
}
