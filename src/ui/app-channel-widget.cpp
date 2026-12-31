#include "ui/app-channel-widget.hpp"
#include "core/gain-math.hpp"

#include <obs-module.h>

#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace obs_app_mixer::ui {

namespace {
constexpr int kSliderMax = 1000;
constexpr int kVerticalCardWidth = 100;
constexpr int kVerticalTextMaxWidth = 86;

QIcon makePinIcon(const QColor &color)
{
	QPixmap pm(14, 14);
	pm.fill(Qt::transparent);

	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	p.setBrush(color);

	// Crisp vertical pushpin silhouette
	p.drawRoundedRect(QRectF(3.5, 1.5, 7.0, 2.0), 0.8, 0.8);
	p.drawRect(QRectF(5.2, 3.3, 3.6, 3.8));
	p.drawRoundedRect(QRectF(2.8, 6.8, 8.4, 2.0), 0.8, 0.8);

	QPen needlePen(color, 1.5, Qt::SolidLine, Qt::RoundCap);
	p.setPen(needlePen);
	p.drawLine(QPointF(7.0, 8.8), QPointF(7.0, 12.6));
	return QIcon(pm);
}
} // namespace

ResettableSlider::ResettableSlider(Qt::Orientation orientation, QWidget *parent)
	: QSlider(orientation, parent)
{
	// Prevent accidental wheel/keyboard adjustments; volume changes only via press-and-hold drag or double-click reset.
	setFocusPolicy(Qt::NoFocus);
}

void ResettableSlider::wheelEvent(QWheelEvent *event)
{
	// Always ignore wheel events so scrolling the mixer never alters volume and propagates to the scroll area.
	event->ignore();
}

int ResettableSlider::valueFromPos(const QPoint &pos) const
{
	QStyleOptionSlider opt;
	initStyleOption(&opt);
	const QRect groove = style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderGroove, this);
	const QRect handle = style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, this);

	int sliderMin = 0;
	int sliderMax = 0;
	int coord = 0;

	if (orientation() == Qt::Horizontal) {
		const int handleHalf = handle.width() / 2;
		sliderMin = groove.x() + handleHalf;
		sliderMax = groove.right() - handle.width() + 1 + handleHalf;
		coord = pos.x() - dragOffset_;
	} else {
		const int handleHalf = handle.height() / 2;
		sliderMin = groove.y() + handleHalf;
		sliderMax = groove.bottom() - handle.height() + 1 + handleHalf;
		coord = pos.y() - dragOffset_;
	}

	const int span = sliderMax - sliderMin;
	if (span <= 0) {
		return minimum();
	}

	const bool upsideDown = (orientation() == Qt::Vertical) ? !invertedAppearance() : invertedAppearance();
	return QStyle::sliderValueFromPosition(minimum(), maximum(), coord - sliderMin, span, upsideDown);
}

void ResettableSlider::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		QStyleOptionSlider opt;
		initStyleOption(&opt);
		const QStyle::SubControl hit =
			style()->hitTestComplexControl(QStyle::CC_Slider, &opt, event->pos(), this);

		if (hit == QStyle::SC_SliderHandle) {
			const QRect handleRect =
				style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, this);
			dragOffset_ = (orientation() == Qt::Horizontal)
					      ? (event->pos().x() - handleRect.center().x())
					      : (event->pos().y() - handleRect.center().y());
			dragging_ = true;
			setSliderDown(true);
			event->accept();
			return;
		}

		// Click-and-hold on the slider track grabs immediately and drags from the cursor position.
		dragOffset_ = 0;
		dragging_ = true;
		setSliderDown(true);
		const int val = valueFromPos(event->pos());
		setSliderPosition(val);
		setValue(val);
		event->accept();
		return;
	}
	event->ignore();
}

void ResettableSlider::mouseMoveEvent(QMouseEvent *event)
{
	if (dragging_) {
		if (!(event->buttons() & Qt::LeftButton)) {
			dragging_ = false;
			setSliderDown(false);
			event->ignore();
			return;
		}
		const int val = valueFromPos(event->pos());
		setSliderPosition(val);
		setValue(val);
		event->accept();
		return;
	}
	event->ignore();
}

void ResettableSlider::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && dragging_) {
		dragging_ = false;
		setSliderDown(false);
		event->accept();
		return;
	}
	event->ignore();
}

void ResettableSlider::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		dragging_ = false;
		setSliderDown(false);
		emit doubleClicked();
		event->accept();
		return;
	}
	event->ignore();
}

AppChannelWidget::AppChannelWidget(const ChannelSnapshot &initial, Qt::Orientation orientation, QWidget *parent)
	: QFrame(parent), channelId_(initial.channelId), orientation_(orientation)
{
	setObjectName("AppChannelCard");
	setFrameShape(QFrame::StyledPanel);
	setStyleSheet(
		"#AppChannelCard {"
		"  border: 1px solid rgba(140, 148, 165, 55);"
		"  border-radius: 6px;"
		"  background-color: rgba(128, 136, 152, 18);"
		"}");

	iconLabel_ = new QLabel(this);
	iconLabel_->setFixedSize(20, 20);
	iconLabel_->setScaledContents(true);

	activityDot_ = new QLabel(this);
	activityDot_->setFixedSize(8, 8);

	titleLabel_ = new QLabel(this);
	QFont titleFont = titleLabel_->font();
	titleFont.setBold(true);
	titleLabel_->setFont(titleFont);
	titleLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

	exeLabel_ = new QLabel(this);
	QFont exeFont = exeLabel_->font();
	exeFont.setPointSizeF(std::max(7.5, exeFont.pointSizeF() - 1.5));
	exeLabel_->setFont(exeFont);
	exeLabel_->setStyleSheet("color: rgba(165, 172, 188, 190);");
	exeLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

	muteBtn_ = new QToolButton(this);
	muteBtn_->setText("M");
	muteBtn_->setCheckable(true);
	muteBtn_->setFixedSize(24, 22);
	muteBtn_->setToolTip(QString::fromUtf8(obs_module_text("Channel.MuteTooltip")));

	soloBtn_ = new QToolButton(this);
	soloBtn_->setText("S");
	soloBtn_->setCheckable(true);
	soloBtn_->setFixedSize(24, 22);
	soloBtn_->setToolTip(QString::fromUtf8(obs_module_text("Channel.SoloTooltip")));

	pinBtn_ = new QToolButton(this);
	pinBtn_->setCheckable(true);
	pinBtn_->setFixedSize(24, 22);
	pinBtn_->setIconSize(QSize(14, 14));
	pinBtn_->setToolTip(QString::fromUtf8(obs_module_text("Channel.PinTooltip")));

	removeBtn_ = new QToolButton(this);
	removeBtn_->setText(QString::fromUtf8("\xC3\x97")); // multiplication sign x
	removeBtn_->setFixedSize(22, 22);
	removeBtn_->setToolTip(QString::fromUtf8(obs_module_text("Channel.RemoveOfflineTooltip")));
	removeBtn_->setVisible(false);

	vuMeter_ = new VuMeterWidget(orientation_, this);

	volumeSlider_ = new ResettableSlider(orientation_, this);
	volumeSlider_->setRange(0, kSliderMax);
	volumeSlider_->setPageStep(25);
	volumeSlider_->setToolTip(QString::fromUtf8(obs_module_text("Channel.SliderTooltip")));

	dbLabel_ = new QLabel(this);
	QFont dbFont = dbLabel_->font();
	dbFont.setPointSizeF(std::max(8.0, dbFont.pointSizeF() - 0.5));
	dbLabel_->setFont(dbFont);

	auto *root = new QVBoxLayout(this);

	if (orientation_ == Qt::Horizontal) {
		root->setContentsMargins(8, 6, 8, 6);
		root->setSpacing(4);

		// Top row: Icon + Activity dot + Title + Buttons (M / S / Pin / Remove)
		auto *topRow = new QHBoxLayout();
		topRow->setContentsMargins(0, 0, 0, 0);
		topRow->setSpacing(6);

		topRow->addWidget(iconLabel_);
		topRow->addWidget(activityDot_);

		auto *nameCol = new QVBoxLayout();
		nameCol->setContentsMargins(0, 0, 0, 0);
		nameCol->setSpacing(0);
		nameCol->addWidget(titleLabel_);
		nameCol->addWidget(exeLabel_);

		topRow->addLayout(nameCol, 1);
		topRow->addWidget(muteBtn_);
		topRow->addWidget(soloBtn_);
		topRow->addWidget(pinBtn_);
		topRow->addWidget(removeBtn_);
		root->addLayout(topRow);

		// Middle row: horizontal VU meter
		root->addWidget(vuMeter_);

		// Bottom row: Volume slider + dB readout
		auto *sliderRow = new QHBoxLayout();
		sliderRow->setContentsMargins(0, 0, 0, 0);
		sliderRow->setSpacing(6);
		sliderRow->addWidget(volumeSlider_, 1);

		dbLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		dbLabel_->setMinimumWidth(56);
		sliderRow->addWidget(dbLabel_);

		root->addLayout(sliderRow);
	} else {
		setFixedWidth(kVerticalCardWidth);
		setMinimumHeight(230);
		setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

		root->setContentsMargins(6, 6, 6, 6);
		root->setSpacing(4);

		// Top header: icon + activity dot (+ remove button when offline)
		auto *topRow = new QHBoxLayout();
		topRow->setContentsMargins(0, 0, 0, 0);
		topRow->setSpacing(4);
		topRow->addStretch(1);
		topRow->addWidget(iconLabel_);
		topRow->addWidget(activityDot_);
		removeBtn_->setFixedSize(20, 20);
		topRow->addWidget(removeBtn_);
		topRow->addStretch(1);
		root->addLayout(topRow);

		titleLabel_->setAlignment(Qt::AlignCenter);
		exeLabel_->setAlignment(Qt::AlignCenter);
		root->addWidget(titleLabel_);
		root->addWidget(exeLabel_);

		// Center fader area: vertical VU meter + vertical volume slider side by side
		auto *faderRow = new QHBoxLayout();
		faderRow->setContentsMargins(0, 4, 0, 4);
		faderRow->setSpacing(8);
		faderRow->addStretch(1);
		faderRow->addWidget(vuMeter_);
		volumeSlider_->setMinimumHeight(100);
		volumeSlider_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
		faderRow->addWidget(volumeSlider_);
		faderRow->addStretch(1);
		root->addLayout(faderRow, 1);

		dbLabel_->setAlignment(Qt::AlignCenter);
		root->addWidget(dbLabel_);

		// Bottom buttons: M / S / Pin
		auto *btnRow = new QHBoxLayout();
		btnRow->setContentsMargins(0, 0, 0, 0);
		btnRow->setSpacing(3);
		muteBtn_->setFixedSize(26, 22);
		soloBtn_->setFixedSize(26, 22);
		pinBtn_->setFixedSize(26, 22);
		btnRow->addStretch(1);
		btnRow->addWidget(muteBtn_);
		btnRow->addWidget(soloBtn_);
		btnRow->addWidget(pinBtn_);
		btnRow->addStretch(1);
		root->addLayout(btnRow);
	}

	// Signal connections
	connect(volumeSlider_, &QSlider::sliderPressed, this, [this]() { sliderDragging_ = true; });
	connect(volumeSlider_, &QSlider::sliderReleased, this, [this]() { sliderDragging_ = false; });
	connect(volumeSlider_, &QSlider::valueChanged, this, [this](int val) {
		if (updatingUi_) {
			return;
		}
		const float norm = static_cast<float>(val) / static_cast<float>(kSliderMax);
		const float db = sliderNormToDb(norm);
		updateGainLabel(db, muteBtn_->isChecked());
		emit gainChanged(QString::fromStdString(channelId_), db);
	});
	connect(volumeSlider_, &ResettableSlider::doubleClicked, this, [this]() {
		const int unityPos = static_cast<int>(std::lround(dbToSliderNorm(0.0f) * kSliderMax));
		volumeSlider_->setValue(unityPos);
	});

	connect(muteBtn_, &QToolButton::toggled, this, [this](bool checked) {
		if (updatingUi_) {
			return;
		}
		updateButtonStyles(checked, soloBtn_->isChecked(), pinBtn_->isChecked(), isActive_);
		emit muteToggled(QString::fromStdString(channelId_), checked);
	});

	connect(soloBtn_, &QToolButton::toggled, this, [this](bool checked) {
		if (updatingUi_) {
			return;
		}
		updateButtonStyles(muteBtn_->isChecked(), checked, pinBtn_->isChecked(), isActive_);
		emit soloToggled(QString::fromStdString(channelId_), checked);
	});

	connect(pinBtn_, &QToolButton::toggled, this, [this](bool checked) {
		if (updatingUi_) {
			return;
		}
		updateButtonStyles(muteBtn_->isChecked(), soloBtn_->isChecked(), checked, isActive_);
		emit pinToggled(QString::fromStdString(channelId_), checked);
	});

	connect(removeBtn_, &QToolButton::clicked, this, [this]() {
		emit removeOfflineRequested(QString::fromStdString(channelId_));
	});

	updateFromSnapshot(initial);
}

void AppChannelWidget::applyIcon(const IconRgba &icon)
{
	if (icon.valid()) {
		QImage img(icon.pixels.data(), icon.width, icon.height, icon.width * 4, QImage::Format_RGBA8888);
		iconLabel_->setPixmap(QPixmap::fromImage(img.copy()).scaled(
			20, 20, Qt::KeepAspectRatio, Qt::SmoothTransformation));
		iconLoaded_ = true;
	} else if (!iconLoaded_) {
		const QIcon fallback = style()->standardIcon(QStyle::SP_MediaVolume);
		iconLabel_->setPixmap(fallback.pixmap(20, 20));
	}
}

void AppChannelWidget::updateGainLabel(float db, bool muted)
{
	if (muted) {
		dbLabel_->setText(QString::fromUtf8(obs_module_text("Channel.MutedShort")));
		dbLabel_->setStyleSheet("color: #e85555;");
		return;
	}
	if (db <= kMinDb + 0.1f) {
		dbLabel_->setText(QString::fromUtf8("-\xE2\x88\x9E dB"));
		dbLabel_->setStyleSheet("color: rgba(165, 172, 188, 190);");
	} else if (db > 0.05f) {
		dbLabel_->setText(QString("+%1 dB").arg(db, 0, 'f', 1));
		dbLabel_->setStyleSheet("color: #f0b840;");
	} else {
		dbLabel_->setText(QString("%1 dB").arg(db, 0, 'f', 1));
		dbLabel_->setStyleSheet("");
	}
}

void AppChannelWidget::updateButtonStyles(bool muted, bool solo, bool pinned, bool active)
{
	muteBtn_->setStyleSheet(
		muted ? "QToolButton { background-color: #c93b3b; color: white; font-weight: bold; border-radius: 3px; padding: 0px; }"
		      : "QToolButton { font-weight: bold; border-radius: 3px; padding: 0px; }");

	soloBtn_->setStyleSheet(
		solo ? "QToolButton { background-color: #d49b24; color: #111; font-weight: bold; border-radius: 3px; padding: 0px; }"
		     : "QToolButton { font-weight: bold; border-radius: 3px; padding: 0px; }");

	pinBtn_->setStyleSheet(
		pinned ? "QToolButton { background-color: #3a72c4; color: white; border-radius: 3px; padding: 0px; }"
		       : "QToolButton { border-radius: 3px; padding: 0px; }");
	pinBtn_->setIcon(makePinIcon(pinned ? QColor(Qt::white) : palette().color(QPalette::ButtonText)));

	soloBtn_->setEnabled(active);
	removeBtn_->setVisible(!active);
}

void AppChannelWidget::updateFromSnapshot(const ChannelSnapshot &snap)
{
	updatingUi_ = true;

	const QString display = QString::fromStdString(snap.displayName);
	const QString exe = QString::fromStdString(snap.exeName);
	const QString exeText =
		snap.active ? exe
			    : QString("%1 • %2").arg(exe, QString::fromUtf8(obs_module_text("Channel.Offline")));

	if (orientation_ == Qt::Vertical) {
		titleLabel_->setText(
			QFontMetrics(titleLabel_->font()).elidedText(display, Qt::ElideRight, kVerticalTextMaxWidth));
		exeLabel_->setText(
			QFontMetrics(exeLabel_->font()).elidedText(exeText, Qt::ElideRight, kVerticalTextMaxWidth));
	} else {
		titleLabel_->setText(display);
		exeLabel_->setText(exeText);
	}

	const QString tip = snap.active ? QString("%1\n%2 (PID: %3)").arg(display, exe).arg(snap.pid) : display;
	titleLabel_->setToolTip(tip);
	exeLabel_->setToolTip(tip);

	isActive_ = snap.active;

	if (!iconLoaded_) {
		applyIcon(snap.icon);
	}

	const bool hasSound = snap.active && snap.preFaderPeakDb > -52.0f;
	if (!snap.active) {
		activityDot_->setStyleSheet("background-color: #555964; border-radius: 4px;");
	} else if (hasSound && !snap.muted) {
		activityDot_->setStyleSheet("background-color: #3ec66c; border-radius: 4px;");
	} else if (hasSound && snap.muted) {
		activityDot_->setStyleSheet("background-color: #d49b24; border-radius: 4px;");
	} else {
		activityDot_->setStyleSheet("background-color: #6b7280; border-radius: 4px;");
	}

	muteBtn_->setChecked(snap.muted);
	soloBtn_->setChecked(snap.solo);
	pinBtn_->setChecked(snap.pinned);
	updateButtonStyles(snap.muted, snap.solo, snap.pinned, snap.active);

	if (!sliderDragging_) {
		const int sliderVal = static_cast<int>(std::lround(dbToSliderNorm(snap.gainDb) * kSliderMax));
		if (volumeSlider_->value() != sliderVal) {
			volumeSlider_->setValue(sliderVal);
		}
	}

	updateGainLabel(snap.gainDb, snap.muted);
	vuMeter_->setLevels(snap.postFaderPeakDb, snap.peakHoldDb, snap.preFaderPeakDb, snap.muted);

	updatingUi_ = false;
}

} // namespace obs_app_mixer::ui
