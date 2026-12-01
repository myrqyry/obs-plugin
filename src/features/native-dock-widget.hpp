#pragma once

#include <QLabel>
#include <QPushButton>
#include <QSizePolicy>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>
#include <utility>

// Plain Qt content: inherits the host style, font, palette and DPI.
// OBS owns the outer dock, toggle action and layout persistence.
class StarterDockWidget final : public QWidget {
public:
	explicit StarterDockWidget(const QString &heading, const QString &empty, const QString &refreshText,
				   std::function<QString()> getScene)
		: getScene_(std::move(getScene)),
		  empty_(empty)
	{
		setObjectName(QStringLiteral("starter-dock-content"));
		auto *layout = new QVBoxLayout(this);
		auto *title = new QLabel(heading, this);
		title->setWordWrap(true);
		layout->addWidget(title);
		scene_ = new QLabel(empty_, this);
		scene_->setObjectName(QStringLiteral("starter-current-scene"));
		scene_->setTextFormat(Qt::PlainText);
		scene_->setWordWrap(true);
		scene_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		scene_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
		layout->addWidget(scene_);
		auto *refresh = new QPushButton(refreshText, this);
		refresh->setObjectName(QStringLiteral("starter-refresh"));
		connect(refresh, &QPushButton::clicked, this, [this] { refreshScene(); });
		layout->addWidget(refresh);
		layout->addStretch();
	}
	void refreshScene()
	{
		const QString value = getScene_();
		scene_->setText(value.isEmpty() ? empty_ : value);
	}

private:
	std::function<QString()> getScene_;
	QString empty_;
	QLabel *scene_ = nullptr;
};
