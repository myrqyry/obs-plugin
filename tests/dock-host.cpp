// Test-only companion module. Never staged as a distributed plugin.
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QAction>
#include <QDockWidget>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QTimer>
#include <QFile>
#include <QTextStream>
#include <QDateTime>

OBS_DECLARE_MODULE()

namespace {
constexpr const char *dock_id = STARTER_MODULE_ID ".native-dock";

void finish(QMainWindow *main, bool pass, const QString &message)
{
	const auto path = qEnvironmentVariable("STARTER_DOCK_RECEIPT");
	QFile file(path);
	if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
		QTextStream stream(&file);
		stream << (pass ? "PASS " : "FAIL ") << message << '\n';
	}
	blog(pass ? LOG_INFO : LOG_ERROR, "Starter dock host: %s %s", pass ? "PASS" : "FAIL",
	     message.toUtf8().constData());
	// Normal close, so OBS saves actual layout; do not quit the application
	// directly or skip its frontend exit/module shutdown path.
	QTimer::singleShot(200, main, [main] { main->close(); });
}

void check(QMainWindow *main)
{
	const QString phase = qEnvironmentVariable("STARTER_DOCK_PHASE");
	auto *dock = main->findChild<QDockWidget *>(QString::fromUtf8(dock_id));
	auto *menu = main->findChild<QMenu *>("menuDocks");
	if (!dock || !menu || !menu->actions().contains(dock->toggleViewAction())) {
		finish(main, false, "missing native dock or Docks menu toggle");
		return;
	}
	auto *label = dock->findChild<QLabel *>("starter-current-scene");
	auto *refresh = dock->findChild<QPushButton *>("starter-refresh");
	auto *toggle = dock->toggleViewAction();
	const bool expectedVisible = phase == "restore-open";
	if (dock->isVisible() != expectedVisible || toggle->isChecked() != expectedVisible || !label || !refresh) {
		finish(main, false,
		       QString("initial visibility/content mismatch (%1 visible=%2 checked=%3)")
			       .arg(phase)
			       .arg(dock->isVisible())
			       .arg(toggle->isChecked()));
		return;
	}
	if (phase == "restore-closed") {
		finish(main, true, "closed layout restored without forcing dock open");
		return;
	}
	if (phase == "restore-open") {
		dock->close();
		if (dock->isVisible() || toggle->isChecked()) {
			finish(main, false, "close did not update native toggle");
			return;
		}
		finish(main, true, "open layout restored, closed using native dock");
		return;
	}

	toggle->trigger();
	if (!dock->isVisible() || !toggle->isChecked()) {
		finish(main, false, "native Docks action failed to open");
		return;
	}
	obs_source_t *scene = obs_frontend_get_current_scene();
	const QString expected = scene ? QString::fromUtf8(obs_source_get_name(scene)) : QString();
	obs_source_release(scene);
	refresh->click();
	if (expected.isEmpty() || label->text() != expected) {
		finish(main, false, "refresh did not read the real program scene");
		return;
	}

	// Create a real scene in the disposable collection and switch to it.
	const QString nextName = QString("Starter isolated probe scene %1").arg(QDateTime::currentMSecsSinceEpoch());
	obs_scene_t *next = obs_scene_create(nextName.toUtf8().constData());
	if (!next) {
		finish(main, false, "cannot create test scene");
		return;
	}
	obs_frontend_set_current_scene(obs_scene_get_source(next));
	obs_scene_release(next);
	QTimer::singleShot(350, main, [main, dock, label, toggle, nextName] {
		if (label->text() != nextName) {
			finish(main, false, "scene-change event failed to refresh content");
			return;
		}
		dock->close();
		if (dock->isVisible() || toggle->isChecked()) {
			finish(main, false, "native close failed");
			return;
		}
		toggle->trigger();
		if (!dock->isVisible() || !toggle->isChecked()) {
			finish(main, false, "native reopen failed");
			return;
		}
		dock->setFloating(false);
		main->addDockWidget(Qt::RightDockWidgetArea, dock);
		finish(main, dock->isVisible() && !dock->isFloating(),
		       "fresh hidden dock, native toggle, real scene event, close/reopen; saving docked open layout");
	});
}

void event(enum obs_frontend_event e, void *)
{
	if (e == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
		if (main)
			QTimer::singleShot(500, main, [main] { check(main); });
	} else if (e == OBS_FRONTEND_EVENT_EXIT) {
		obs_frontend_remove_event_callback(event, nullptr);
	}
}
} // namespace

bool obs_module_load(void)
{
	if (qEnvironmentVariableIsEmpty("STARTER_DOCK_RECEIPT"))
		return false;
	obs_frontend_add_event_callback(event, nullptr);
	return true;
}
