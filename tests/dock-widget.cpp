#include "native-dock-widget.hpp"
#include <QApplication>
#include <QDockWidget>
#include <QMainWindow>
#include <QPalette>
#include <cstdio>

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	QMainWindow main;
	QString value;
	auto *content = new StarterDockWidget("Current scene", "No scene", "Refresh", [&] { return value; });
	auto *dock = new QDockWidget("Scene inspector", &main);
	dock->setWidget(content);
	main.addDockWidget(Qt::RightDockWidgetArea, dock);
	main.resize(500, 300);
	main.show();
	app.processEvents();
	auto *label = content->findChild<QLabel *>("starter-current-scene");
	auto *refresh = content->findChild<QPushButton *>("starter-refresh");
	if (!label || !refresh || label->text() != "No scene")
		return 1;
	value = "<b>Literal scene name, not HTML</b>";
	refresh->click();
	if (label->text() != value || label->textFormat() != Qt::PlainText || !label->wordWrap())
		return 2;
	QPalette palette = main.palette();
	palette.setColor(QPalette::WindowText, QColor(40, 125, 200));
	main.setPalette(palette);
	app.processEvents();
	if (label->palette().color(QPalette::WindowText) != palette.color(QPalette::WindowText))
		return 3;
	main.resizeDocks({dock}, {150}, Qt::Horizontal);
	app.processEvents();
	if (refresh->width() > content->width() || label->width() > content->width())
		return 4;
	dock->close();
	app.processEvents();
	if (dock->isVisible() || dock->toggleViewAction()->isChecked())
		return 5;
	dock->toggleViewAction()->trigger();
	app.processEvents();
	if (!dock->isVisible())
		return 6;
	value.clear();
	refresh->click();
	if (label->text() != "No scene")
		return 7;
	fprintf(stderr, "Starter dock widget: PASS (native Qt palette, layout, plain text, refresh, close/reopen)\n");
	return 0;
}
