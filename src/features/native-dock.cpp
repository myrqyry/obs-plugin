#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>
#include <QApplication>
#include <QMainWindow>
#include <QPointer>
#include <QThread>
#include "native-dock-widget.hpp"

namespace {
constexpr const char *dock_id = STARTER_MODULE_ID ".native-dock";
QPointer<StarterDockWidget> widget;
bool registered = false;

QString current_scene()
{
	obs_source_t *source = obs_frontend_get_current_scene();
	const QString result = source ? QString::fromUtf8(obs_source_get_name(source)) : QString();
	obs_source_release(source);
	return result;
}
void frontend_event(enum obs_frontend_event event, void *);

void unregister_dock()
{
	if (!registered)
		return;
	registered = false;
	obs_frontend_remove_event_callback(frontend_event, nullptr);
	// The native add_dock_by_id contract transfers ownership on success.
	// On EXIT, OBS has already saved its dock state; remove before API teardown.
	obs_frontend_remove_dock(dock_id);
	widget.clear();
}

void frontend_event(enum obs_frontend_event event, void *)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		if (widget)
			widget->refreshScene();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		unregister_dock();
		break;
	default:
		break;
	}
}
} // namespace

extern "C" void starter_register_native_dock(void)
{
	// The module is also usable in headless libobs hosts. Do not invoke
	// frontend functions without a GUI, or construct Qt widgets off-thread.
	auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
	if (!app || QThread::currentThread() != app->thread())
		return;
	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main || registered)
		return;

	auto *content = new StarterDockWidget(QString::fromUtf8(obs_module_text("NativeDock.CurrentScene")),
					      QString::fromUtf8(obs_module_text("NativeDock.NoScene")),
					      QString::fromUtf8(obs_module_text("NativeDock.Refresh")), current_scene);
	// Register during module load, before OBS restores its saved dock state.
	// Do not call show(), setFloating(), or force a restored layout.
	if (!obs_frontend_add_dock_by_id(dock_id, obs_module_text("NativeDock.Name"), content)) {
		delete content;
		obs_log(LOG_WARNING, "Native dock registration rejected");
		return;
	}
	widget = content;
	registered = true;
	obs_frontend_add_event_callback(frontend_event, nullptr);
}

extern "C" void starter_unregister_native_dock(void)
{
	// Normal GUI shutdown already performed cleanup in EXIT.
	unregister_dock();
}
