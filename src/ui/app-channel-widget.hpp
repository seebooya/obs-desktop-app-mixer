#pragma once

#include "core/app-channel.hpp"
#include "ui/vu-meter-widget.hpp"

#include <QFrame>
#include <QLabel>
#include <QMouseEvent>
#include <QSlider>
#include <QToolButton>
#include <QWheelEvent>

#include <string>

namespace obs_app_mixer::ui {

class ResettableSlider : public QSlider {
	Q_OBJECT
public:
	explicit ResettableSlider(Qt::Orientation orientation, QWidget *parent = nullptr);

signals:
	void doubleClicked();

protected:
	void wheelEvent(QWheelEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
	int valueFromPos(const QPoint &pos) const;

	bool dragging_ = false;
	int dragOffset_ = 0;
};

class AppChannelWidget : public QFrame {
	Q_OBJECT
public:
	explicit AppChannelWidget(const ChannelSnapshot &initial,
				  Qt::Orientation orientation = Qt::Horizontal,
				  QWidget *parent = nullptr);

	const std::string &channelId() const noexcept { return channelId_; }
	Qt::Orientation orientation() const noexcept { return orientation_; }
	void updateFromSnapshot(const ChannelSnapshot &snap);

signals:
	void gainChanged(const QString &channelId, float db);
	void muteToggled(const QString &channelId, bool muted);
	void soloToggled(const QString &channelId, bool solo);
	void pinToggled(const QString &channelId, bool pinned);
	void removeOfflineRequested(const QString &channelId);

private:
	void updateGainLabel(float db, bool muted);
	void applyIcon(const IconRgba &icon);
	void updateButtonStyles(bool muted, bool solo, bool pinned, bool active);

	std::string channelId_;
	Qt::Orientation orientation_ = Qt::Horizontal;
	bool iconLoaded_ = false;
	bool isActive_ = true;
	bool sliderDragging_ = false;
	bool updatingUi_ = false;

	QLabel *iconLabel_ = nullptr;
	QLabel *activityDot_ = nullptr;
	QLabel *titleLabel_ = nullptr;
	QLabel *exeLabel_ = nullptr;
	QToolButton *muteBtn_ = nullptr;
	QToolButton *soloBtn_ = nullptr;
	QToolButton *pinBtn_ = nullptr;
	QToolButton *removeBtn_ = nullptr;
	VuMeterWidget *vuMeter_ = nullptr;
	ResettableSlider *volumeSlider_ = nullptr;
	QLabel *dbLabel_ = nullptr;
};

} // namespace obs_app_mixer::ui
