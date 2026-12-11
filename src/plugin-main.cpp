/*
Worship & Word for OBS
Lyrics and scripture in OBS, no app switching. Works offline.
Copyright (C) 2026

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include "dock.hpp"
#include "lower-third.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMainWindow>
#include <QPointer>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

namespace {

QPointer<ww::Dock> dock;

struct HotkeyDef {
	const char *name;
	const char *desc;
	void (ww::Dock::*action)();
	obs_hotkey_id id;
};

HotkeyDef hotkeys[] = {
	{"worship_word.next", "Hotkey.Next", &ww::Dock::next, OBS_INVALID_HOTKEY_ID},
	{"worship_word.prev", "Hotkey.Prev", &ww::Dock::prev, OBS_INVALID_HOTKEY_ID},
	{"worship_word.show", "Hotkey.Show", &ww::Dock::show, OBS_INVALID_HOTKEY_ID},
	{"worship_word.blank", "Hotkey.Blank", &ww::Dock::blank, OBS_INVALID_HOTKEY_ID},
	{"worship_word.clear", "Hotkey.Clear", &ww::Dock::clear, OBS_INVALID_HOTKEY_ID},
};

QString configPath(const char *file)
{
	char *p = obs_module_config_path(file);
	QString s = QString::fromUtf8(p ? p : "");
	bfree(p);
	return s;
}

QString dataPath(const char *file)
{
	char *p = obs_module_file(file);
	QString s = QString::fromUtf8(p ? p : "");
	bfree(p);
	return s;
}

// On first run, copy the bundled Bible and sample songs into the user's
// config folder, where they can be edited and added to.
// Songs are copied only into an empty folder (so deleted samples stay
// deleted); bundled Bibles are added whenever they are missing.
void seedFolder(const QString &bundled, const QString &target, bool onlyIfEmpty)
{
	QDir().mkpath(target);
	if (bundled.isEmpty())
		return;
	if (onlyIfEmpty && !QDir(target).isEmpty(QDir::Files | QDir::NoDotAndDotDot))
		return;
	QDir src(bundled);
	for (const QFileInfo &fi : src.entryInfoList(QDir::Files)) {
		const QString dst = QDir(target).filePath(fi.fileName());
		if (!QFile::exists(dst))
			QFile::copy(fi.absoluteFilePath(), dst);
	}
}

void onHotkey(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (!pressed || !dock)
		return;
	auto *def = static_cast<HotkeyDef *>(data);
	QMetaObject::invokeMethod(dock, [def] {
		if (dock)
			(dock->*(def->action))();
	});
}

void onSave(obs_data_t *save, bool saving, void *)
{
	for (HotkeyDef &h : hotkeys) {
		if (saving) {
			obs_data_array_t *arr = obs_hotkey_save(h.id);
			obs_data_set_array(save, h.name, arr);
			obs_data_array_release(arr);
		} else {
			obs_data_array_t *arr = obs_data_get_array(save, h.name);
			obs_hotkey_load(h.id, arr);
			obs_data_array_release(arr);
		}
	}
}

void createDock()
{
	ww::DockPaths paths;
	paths.songs = configPath("songs");
	paths.bibles = configPath("bibles");
	paths.settingsFile = configPath("dock.json");
	seedFolder(dataPath("songs"), paths.songs, true);
	seedFolder(dataPath("bibles"), paths.bibles, false);

	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	dock = new ww::Dock(paths, main);
	if (!obs_frontend_add_dock_by_id("worship_word_dock", obs_module_text("DockTitle"), dock)) {
		obs_log(LOG_WARNING, "could not add the dock");
		delete dock;
	}
}

void onFrontendEvent(enum obs_frontend_event event, void *)
{
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		createDock();
	} else if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED && dock) {
		dock->refreshPreviews();
	}
}

} // namespace

bool obs_module_load(void)
{
	ww_register_lower_thirds();
	for (HotkeyDef &h : hotkeys)
		h.id = obs_hotkey_register_frontend(h.name, obs_module_text(h.desc), onHotkey, &h);
	obs_frontend_add_save_callback(onSave, nullptr);
	obs_frontend_add_event_callback(onFrontendEvent, nullptr);
	obs_log(LOG_INFO, "loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(onFrontendEvent, nullptr);
	obs_frontend_remove_save_callback(onSave, nullptr);
	for (HotkeyDef &h : hotkeys)
		obs_hotkey_unregister(h.id);
	obs_log(LOG_INFO, "unloaded");
}

const char *obs_module_description(void)
{
	return obs_module_text("Description");
}
