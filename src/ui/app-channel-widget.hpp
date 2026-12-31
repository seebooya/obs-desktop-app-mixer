#pragma once

#include "core/app-channel.hpp"
#include "ui/vu-meter-widget.hpp"

#include <QColor>
#include <QContextMenuEvent>
#include <QEnterEvent>
#include <QFrame>
#include <QLabel>
#include <QMouseEvent>
#include <QPixmap>
#include <QSlider>
#include <QToolButton>
#include <QWheelEvent>

#include <memory>
#include <string>

namespace obs_app_mixer::ui {

class ResettableSlider : public QSlider {
	Q_OBJECT
public:
	explicit ResettableSlider(Qt::Orientation orientation, QWidget *parent = nullptr);

	void setMutedVisual(bool muted);

signals:
	void doubleClicked();

protected:
	void paintEvent(QPaintEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void enterEvent(QEnterEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:
	double normalizedValue() const noexcept;
	QPointF handleCenter() const noexcept;
	bool hitTestHandle(const QPoint &pos) const noexcept;
	int valueFromPos(const QPoint &pos) const;

	bool dragging_ = false;
	bool hovered_ = false;
	bool mutedVisual_ = false;
	int dragOffset_ = 0;
};

class AppIconBadge : public QWidget {
public:
	enum class Status {
		Offline,
		Silent,
		Playing,
		PlayingMuted,
	};

	explicit AppIconBadge(QWidget *parent = nullptr);

	void setIconPixmap(const QPixmap &pm);
	void setStatus(Status status);
	void setCutoutColor(const QColor &color);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	QPixmap pixmap_;
	Status status_ = Status::Silent;
	QColor cutoutColor_{42, 46, 55};
};

class FaderScaleWidget : public QWidget {
public:
	explicit FaderScaleWidget(QWidget *parent = nullptr);
	void setMaxGainDb(float maxDb);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	float maxGainDb_ = kMaxDb;
};

class AppChannelWidget : public QFrame {
	Q_OBJECT
public:
	explicit AppChannelWidget(const ChannelSnapshot &initial, Qt::Orientation orientation = Qt::Horizontal,
				  float maxGainDb = kMaxDb, QWidget *parent = nullptr);

	const std::string &channelId() const noexcept { return channelId_; }
	Qt::Orientation orientation() const noexcept { return orientation_; }
	void setMaxGainDb(float maxDb);
	void updateFromSnapshot(const ChannelSnapshot &snap);

signals:
	void gainChanged(const QString &channelId, float db);
	void muteToggled(const QString &channelId, bool muted);
	void soloToggled(const QString &channelId, bool solo);
	void pinToggled(const QString &channelId, bool pinned);
	void removeOfflineRequested(const QString &channelId);
	void ignoreAppRequested(const QString &exeKey, const QString &displayName);

protected:
	void enterEvent(QEnterEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void changeEvent(QEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	void updateGainLabel(float db, bool muted);
	void applyIcon(const std::shared_ptr<const IconRgba> &icon);
	void applyVisualStyles(bool force = false);

	std::string channelId_;
	std::string exeKey_;
	std::string fullDisplayName_;
	Qt::Orientation orientation_ = Qt::Horizontal;
	float maxGainDb_ = kMaxDb;
	float lastGainDb_ = 0.0f;
	bool iconLoaded_ = false;
	bool isActive_ = true;
	bool isMuted_ = false;
	bool isSolo_ = false;
	bool isPinned_ = false;
	bool isHovered_ = false;
	bool sliderDragging_ = false;
	bool updatingUi_ = false;
	bool applyingStyles_ = false;

	// Cached style & text state to avoid redundant setStyleSheet / QString / QFontMetrics work
	int lastVisualHash_ = -1;
	int lastDbStyleMode_ = -1;
	bool textInitialized_ = false;
	bool lastTextActive_ = false;
	uint32_t lastTextPid_ = 0;
	std::string lastRawDisplayName_;
	std::string lastRawExeName_;
	QString lastTitleText_;
	QString lastExeText_;
	QString lastDbText_;

	AppIconBadge *iconBadge_ = nullptr;
	QLabel *titleLabel_ = nullptr;
	QLabel *exeLabel_ = nullptr;
	QToolButton *muteBtn_ = nullptr;
	QToolButton *soloBtn_ = nullptr;
	QToolButton *pinBtn_ = nullptr;
	QToolButton *removeBtn_ = nullptr;
	VuMeterWidget *vuMeter_ = nullptr;
	FaderScaleWidget *faderScale_ = nullptr;
	ResettableSlider *volumeSlider_ = nullptr;
	QLabel *dbLabel_ = nullptr;
};

} // namespace obs_app_mixer::ui
