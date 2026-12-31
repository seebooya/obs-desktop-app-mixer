#include "ui/app-channel-widget.hpp"
#include "core/gain-math.hpp"
#include "ui/ui-theme.hpp"

#include <obs-module.h>

#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QLinearGradient>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace obs_app_mixer::ui {

namespace {
constexpr int kSliderMax = 1000;
constexpr int kVerticalCardWidth = 106;
constexpr int kVerticalTextMaxWidth = 92;
constexpr qreal kSliderEndMargin = 8.0;
} // namespace

// ============================================================================
// ResettableSlider (custom studio fader with 0 dB unity tick & safe drag)
// ============================================================================

ResettableSlider::ResettableSlider(Qt::Orientation orientation, QWidget *parent) : QSlider(orientation, parent)
{
	// Prevent accidental wheel/keyboard adjustments; volume changes only via press-and-hold drag or double-click reset.
	setFocusPolicy(Qt::NoFocus);
	setAttribute(Qt::WA_Hover, true);
	setCursor(Qt::PointingHandCursor);

	if (orientation == Qt::Horizontal) {
		setFixedHeight(18);
		setMinimumWidth(60);
	} else {
		setFixedWidth(24);
		setMinimumHeight(96);
	}
}

void ResettableSlider::setMutedVisual(bool muted)
{
	if (mutedVisual_ == muted) {
		return;
	}
	mutedVisual_ = muted;
	update();
}

double ResettableSlider::normalizedValue() const noexcept
{
	const int range = maximum() - minimum();
	if (range <= 0) {
		return 0.0;
	}
	return std::clamp(static_cast<double>(value() - minimum()) / static_cast<double>(range), 0.0, 1.0);
}

QPointF ResettableSlider::handleCenter() const noexcept
{
	const double norm = normalizedValue();
	if (orientation() == Qt::Horizontal) {
		const qreal left = kSliderEndMargin;
		const qreal right = std::max(left + 1.0, static_cast<qreal>(width()) - kSliderEndMargin);
		return QPointF(left + norm * (right - left), static_cast<qreal>(height()) * 0.5);
	}
	const qreal top = kSliderEndMargin;
	const qreal bottom = std::max(top + 1.0, static_cast<qreal>(height()) - kSliderEndMargin);
	return QPointF(static_cast<qreal>(width()) * 0.5, bottom - norm * (bottom - top));
}

bool ResettableSlider::hitTestHandle(const QPoint &pos) const noexcept
{
	const QPointF c = handleCenter();
	if (orientation() == Qt::Horizontal) {
		const qreal dx = static_cast<qreal>(pos.x()) - c.x();
		const qreal dy = static_cast<qreal>(pos.y()) - c.y();
		return (dx * dx + dy * dy) <= (10.5 * 10.5);
	}
	return std::fabs(static_cast<qreal>(pos.y()) - c.y()) <= 8.5 &&
	       std::fabs(static_cast<qreal>(pos.x()) - c.x()) <= 12.0;
}

int ResettableSlider::valueFromPos(const QPoint &pos) const
{
	const int range = maximum() - minimum();
	if (range <= 0) {
		return minimum();
	}

	double norm = 0.0;
	if (orientation() == Qt::Horizontal) {
		const qreal left = kSliderEndMargin;
		const qreal right = std::max(left + 1.0, static_cast<qreal>(width()) - kSliderEndMargin);
		const qreal coord = static_cast<qreal>(pos.x() - dragOffset_);
		norm = std::clamp((coord - left) / (right - left), 0.0, 1.0);
	} else {
		const qreal top = kSliderEndMargin;
		const qreal bottom = std::max(top + 1.0, static_cast<qreal>(height()) - kSliderEndMargin);
		const qreal coord = static_cast<qreal>(pos.y() - dragOffset_);
		norm = std::clamp((bottom - coord) / (bottom - top), 0.0, 1.0);
	}

	return minimum() + static_cast<int>(std::lround(norm * static_cast<double>(range)));
}

void ResettableSlider::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const UiColors colors = resolveUiColors(palette());
	const double norm = normalizedValue();
	const double unityNorm = static_cast<double>(dbToSliderNorm(0.0f));
	const QPointF center = handleCenter();

	if (orientation() == Qt::Horizontal) {
		const qreal left = kSliderEndMargin;
		const qreal right = std::max(left + 1.0, static_cast<qreal>(width()) - kSliderEndMargin);
		const qreal span = right - left;
		const qreal cy = static_cast<qreal>(height()) * 0.5;
		const qreal trackH = 4.0;
		const QRectF trackRect(left, cy - trackH * 0.5, span, trackH);

		// Unity (0.0 dB) tick marks above & below track
		const qreal unityX = left + unityNorm * span;
		p.setPen(QPen(colors.faderUnityTick, 1.2, Qt::SolidLine, Qt::RoundCap));
		p.drawLine(QPointF(unityX, cy - 6.5), QPointF(unityX, cy - 3.2));
		p.drawLine(QPointF(unityX, cy + 3.2), QPointF(unityX, cy + 6.5));

		// Recessed groove
		p.setPen(Qt::NoPen);
		p.setBrush(colors.faderTrack);
		p.drawRoundedRect(trackRect, 2.0, 2.0);

		// Active fill (up to unity in blue; boost above 0 dB in warm amber; desaturated when muted)
		const qreal fillEnd = center.x();
		if (fillEnd > left + 0.5) {
			if (mutedVisual_) {
				p.setBrush(colors.faderFillMuted);
				p.drawRoundedRect(QRectF(left, trackRect.top(), fillEnd - left, trackH), 2.0, 2.0);
			} else if (norm <= unityNorm + 0.002) {
				p.setBrush(colors.faderFill);
				p.drawRoundedRect(QRectF(left, trackRect.top(), fillEnd - left, trackH), 2.0, 2.0);
			} else {
				QPainterPath trackClip;
				trackClip.addRoundedRect(trackRect, 2.0, 2.0);
				p.save();
				p.setClipPath(trackClip);
				p.fillRect(QRectF(left, trackRect.top(), unityX - left, trackH), colors.faderFill);
				p.fillRect(QRectF(unityX, trackRect.top(), fillEnd - unityX, trackH),
					   colors.faderFillBoost);
				p.restore();
			}
		}

		// Circular thumb with hover/drag halo
		const qreal r = dragging_ ? 6.4 : (hovered_ ? 6.2 : 5.6);
		if (hovered_ || dragging_) {
			QColor halo = mutedVisual_
					      ? colors.faderFillMuted
					      : (norm > unityNorm + 0.002 ? colors.faderFillBoost : colors.faderFill);
			halo.setAlpha(dragging_ ? 90 : 52);
			p.setPen(Qt::NoPen);
			p.setBrush(halo);
			p.drawEllipse(center, r + 2.6, r + 2.6);
		}

		p.setPen(QPen(dragging_ ? colors.accentBlue : colors.faderThumbBorder, dragging_ ? 1.4 : 1.0));
		p.setBrush(colors.faderThumbBg);
		p.drawEllipse(center, r, r);
	} else {
		// Vertical broadcast console fader
		const qreal top = kSliderEndMargin;
		const qreal bottom = std::max(top + 1.0, static_cast<qreal>(height()) - kSliderEndMargin);
		const qreal span = bottom - top;
		const qreal cx = static_cast<qreal>(width()) * 0.5;
		const qreal trackW = 4.0;
		const QRectF trackRect(cx - trackW * 0.5, top, trackW, span);

		// Unity (0.0 dB) tick marks left & right of track
		const qreal unityY = bottom - unityNorm * span;
		p.setPen(QPen(colors.faderUnityTick, 1.2, Qt::SolidLine, Qt::RoundCap));
		p.drawLine(QPointF(cx - 8.0, unityY), QPointF(cx - 3.6, unityY));
		p.drawLine(QPointF(cx + 3.6, unityY), QPointF(cx + 8.0, unityY));

		// Recessed vertical slot
		p.setPen(Qt::NoPen);
		p.setBrush(colors.faderTrack);
		p.drawRoundedRect(trackRect, 2.0, 2.0);

		// Active vertical fill bottom -> thumb
		const qreal fillTop = center.y();
		if (bottom - fillTop > 0.5) {
			if (mutedVisual_) {
				p.setBrush(colors.faderFillMuted);
				p.drawRoundedRect(QRectF(trackRect.left(), fillTop, trackW, bottom - fillTop), 2.0,
						  2.0);
			} else if (norm <= unityNorm + 0.002) {
				p.setBrush(colors.faderFill);
				p.drawRoundedRect(QRectF(trackRect.left(), fillTop, trackW, bottom - fillTop), 2.0,
						  2.0);
			} else {
				QPainterPath trackClip;
				trackClip.addRoundedRect(trackRect, 2.0, 2.0);
				p.save();
				p.setClipPath(trackClip);
				p.fillRect(QRectF(trackRect.left(), unityY, trackW, bottom - unityY), colors.faderFill);
				p.fillRect(QRectF(trackRect.left(), fillTop, trackW, unityY - fillTop),
					   colors.faderFillBoost);
				p.restore();
			}
		}

		// Studio console fader cap (18x10 rounded knob with center hairline)
		const qreal capW = 18.0;
		const qreal capH = 10.0;
		const QRectF capRect(cx - capW * 0.5, center.y() - capH * 0.5, capW, capH);

		if (hovered_ || dragging_) {
			QColor halo = mutedVisual_
					      ? colors.faderFillMuted
					      : (norm > unityNorm + 0.002 ? colors.faderFillBoost : colors.faderFill);
			halo.setAlpha(dragging_ ? 88 : 48);
			p.setPen(Qt::NoPen);
			p.setBrush(halo);
			p.drawRoundedRect(capRect.adjusted(-2.0, -2.0, 2.0, 2.0), 4.0, 4.0);
		}

		// Subtle 3D cap gradient
		QLinearGradient capGrad(capRect.topLeft(), capRect.bottomLeft());
		if (colors.dark) {
			capGrad.setColorAt(0.0, QColor(246, 249, 255));
			capGrad.setColorAt(0.5, QColor(220, 226, 238));
			capGrad.setColorAt(1.0, QColor(196, 203, 218));
		} else {
			capGrad.setColorAt(0.0, QColor(255, 255, 255));
			capGrad.setColorAt(0.5, QColor(242, 245, 250));
			capGrad.setColorAt(1.0, QColor(226, 231, 240));
		}

		p.setPen(QPen(dragging_ ? colors.accentBlue : colors.faderThumbBorder, dragging_ ? 1.3 : 1.0));
		p.setBrush(capGrad);
		p.drawRoundedRect(capRect, 2.8, 2.8);

		// Center precision hairline indicator
		QColor lineCol = dragging_ ? colors.accentBlue : colors.faderThumbLine;
		p.setPen(QPen(lineCol, 1.4, Qt::SolidLine, Qt::RoundCap));
		p.drawLine(QPointF(capRect.left() + 3.2, center.y()), QPointF(capRect.right() - 3.2, center.y()));
	}
}

void ResettableSlider::wheelEvent(QWheelEvent *event)
{
	// Always ignore wheel events so scrolling the mixer never alters volume and propagates to the scroll area.
	event->ignore();
}

void ResettableSlider::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		if (hitTestHandle(event->pos())) {
			const QPointF c = handleCenter();
			dragOffset_ = (orientation() == Qt::Horizontal)
					      ? static_cast<int>(std::lround(event->pos().x() - c.x()))
					      : static_cast<int>(std::lround(event->pos().y() - c.y()));
			dragging_ = true;
			setSliderDown(true);
			update();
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
		update();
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
			update();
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
		update();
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
		update();
		emit doubleClicked();
		event->accept();
		return;
	}
	event->ignore();
}

void ResettableSlider::enterEvent(QEnterEvent *event)
{
	hovered_ = true;
	update();
	QSlider::enterEvent(event);
}

void ResettableSlider::leaveEvent(QEvent *event)
{
	hovered_ = false;
	update();
	QSlider::leaveEvent(event);
}

// ============================================================================
// AppIconBadge (app icon + corner status indicator dot with clean cutout)
// ============================================================================

AppIconBadge::AppIconBadge(QWidget *parent) : QWidget(parent)
{
	setFixedSize(25, 25);
}

void AppIconBadge::setIconPixmap(const QPixmap &pm)
{
	pixmap_ = pm;
	update();
}

void AppIconBadge::setStatus(Status status)
{
	if (status_ == status) {
		return;
	}
	status_ = status;
	update();
}

void AppIconBadge::setCutoutColor(const QColor &color)
{
	if (cutoutColor_ == color) {
		return;
	}
	cutoutColor_ = color;
	update();
}

void AppIconBadge::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);

	const QRectF iconRect(1.0, 1.0, 20.0, 20.0);
	if (!pixmap_.isNull()) {
		QPainterPath clip;
		clip.addRoundedRect(iconRect, 4.0, 4.0);
		p.save();
		p.setClipPath(clip);
		if (status_ == Status::Offline) {
			p.setOpacity(0.5);
		}
		p.drawPixmap(iconRect.toRect(), pixmap_);
		p.restore();
	}

	// Status badge dot at bottom-right corner
	const QPointF dotCenter(20.0, 20.0);
	const qreal outerR = 4.6;
	const qreal innerR = 3.2;

	// Cutout ring matching card background
	p.setPen(Qt::NoPen);
	p.setBrush(cutoutColor_);
	p.drawEllipse(dotCenter, outerR, outerR);

	QColor dotCol;
	switch (status_) {
	case Status::Playing:
		dotCol = QColor(52, 208, 117);
		break;
	case Status::PlayingMuted:
		dotCol = QColor(232, 174, 46);
		break;
	case Status::Silent:
		dotCol = QColor(112, 120, 136);
		break;
	case Status::Offline:
		dotCol = QColor(82, 87, 98);
		break;
	}

	if (status_ == Status::Offline) {
		p.setPen(QPen(dotCol, 1.3));
		p.setBrush(Qt::NoBrush);
		p.drawEllipse(dotCenter, innerR - 0.6, innerR - 0.6);
	} else {
		p.setPen(Qt::NoPen);
		p.setBrush(dotCol);
		p.drawEllipse(dotCenter, innerR, innerR);
	}
}

// ============================================================================
// FaderScaleWidget (vertical dB scale marks aligned to cubic fader curve)
// ============================================================================

FaderScaleWidget::FaderScaleWidget(QWidget *parent) : QWidget(parent)
{
	setFixedWidth(24);
	setMinimumHeight(96);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
}

void FaderScaleWidget::setMaxGainDb(float maxDb)
{
	const float clamped = (maxDb > kMaxDb + 0.5f) ? kExtendedMaxDb : kMaxDb;
	if (std::fabs(maxGainDb_ - clamped) < 0.05f) {
		return;
	}
	maxGainDb_ = clamped;
	update();
}

void FaderScaleWidget::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const UiColors colors = resolveUiColors(palette());
	const qreal top = kSliderEndMargin;
	const qreal bottom = std::max(top + 1.0, static_cast<qreal>(height()) - kSliderEndMargin);
	const qreal span = bottom - top;

	QFont f = makeTabularFont(font(), -1.8);
	f.setPointSizeF(7.2);
	p.setFont(f);

	struct ScaleMark {
		float db;
		const char *label;
		bool highlight;
	};
	const bool extended = (maxGainDb_ > kMaxDb + 0.5f);
	const ScaleMark marks[] = {
		{extended ? kExtendedMaxDb : kMaxDb, extended ? "+30" : "+12", false},
		{0.0f, "0", true},
		{-12.0f, "-12", false},
		{-30.0f, "-30", false},
		{-60.0f, "-60", false},
	};

	const qreal w = static_cast<qreal>(width());
	for (const auto &m : marks) {
		const double norm = static_cast<double>(dbToSliderNorm(m.db, maxGainDb_));
		const qreal y = bottom - norm * span;

		QColor col = m.highlight ? colors.textPrimary : colors.textMuted;
		if (m.highlight) {
			col.setAlpha(210);
		} else {
			col.setAlpha(colors.dark ? 155 : 175);
		}

		// Tiny tick pointing toward fader on the right
		p.setPen(QPen(col, m.highlight ? 1.2 : 0.9));
		p.drawLine(QPointF(w - 3.5, y), QPointF(w - 0.5, y));

		// Label left-aligned inside scale column
		p.setPen(col);
		const QRectF textRect(0.0, y - 5.5, w - 5.0, 11.0);
		p.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, QString::fromLatin1(m.label));
	}
}

// ============================================================================
// AppChannelWidget
// ============================================================================

AppChannelWidget::AppChannelWidget(const ChannelSnapshot &initial, Qt::Orientation orientation, float maxGainDb,
				   QWidget *parent)
	: QFrame(parent),
	  channelId_(initial.channelId),
	  exeKey_(initial.exeKey),
	  fullDisplayName_(initial.displayName),
	  orientation_(orientation),
	  maxGainDb_((maxGainDb > kMaxDb + 0.5f) ? kExtendedMaxDb : kMaxDb),
	  lastGainDb_(initial.gainDb)
{
	setObjectName("AppChannelCard");
	setFrameShape(QFrame::StyledPanel);
	setAttribute(Qt::WA_Hover, true);

	iconBadge_ = new AppIconBadge(this);

	titleLabel_ = new QLabel(this);
	QFont titleFont = titleLabel_->font();
	titleFont.setBold(true);
	titleLabel_->setFont(titleFont);
	titleLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

	exeLabel_ = new QLabel(this);
	QFont exeFont = exeLabel_->font();
	exeFont.setPointSizeF(std::max<qreal>(7.5, exeFont.pointSizeF() - 1.5));
	exeLabel_->setFont(exeFont);
	exeLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

	muteBtn_ = new QToolButton(this);
	muteBtn_->setText("M");
	muteBtn_->setCheckable(true);
	muteBtn_->setFixedSize(24, 22);
	muteBtn_->setCursor(Qt::PointingHandCursor);
	muteBtn_->setToolTip(QString::fromUtf8(obs_module_text("Channel.MuteTooltip")));

	soloBtn_ = new QToolButton(this);
	soloBtn_->setText("S");
	soloBtn_->setCheckable(true);
	soloBtn_->setFixedSize(24, 22);
	soloBtn_->setCursor(Qt::PointingHandCursor);
	soloBtn_->setToolTip(QString::fromUtf8(obs_module_text("Channel.SoloTooltip")));

	pinBtn_ = new QToolButton(this);
	pinBtn_->setCheckable(true);
	pinBtn_->setFixedSize(24, 22);
	pinBtn_->setIconSize(QSize(13, 13));
	pinBtn_->setCursor(Qt::PointingHandCursor);
	pinBtn_->setToolTip(QString::fromUtf8(obs_module_text("Channel.PinTooltip")));

	removeBtn_ = new QToolButton(this);
	removeBtn_->setFixedSize(22, 22);
	removeBtn_->setIconSize(QSize(11, 11));
	removeBtn_->setCursor(Qt::PointingHandCursor);
	removeBtn_->setToolTip(QString::fromUtf8(obs_module_text("Channel.RemoveOfflineTooltip")));
	removeBtn_->setVisible(false);

	vuMeter_ = new VuMeterWidget(orientation_, this);

	volumeSlider_ = new ResettableSlider(orientation_, this);
	volumeSlider_->setRange(0, kSliderMax);
	volumeSlider_->setPageStep(25);
	volumeSlider_->setToolTip(QString::fromUtf8(obs_module_text("Channel.SliderTooltip")));

	dbLabel_ = new QLabel(this);
	dbLabel_->setFont(makeTabularFont(dbLabel_->font(), -0.5));

	auto *root = new QVBoxLayout(this);

	if (orientation_ == Qt::Horizontal) {
		root->setContentsMargins(8, 5, 8, 5);
		root->setSpacing(3);

		// Top row: Icon+StatusBadge + Title/Exe + Buttons (M / S / Pin / Remove)
		auto *topRow = new QHBoxLayout();
		topRow->setContentsMargins(0, 0, 0, 0);
		topRow->setSpacing(6);

		topRow->addWidget(iconBadge_);

		auto *nameCol = new QVBoxLayout();
		nameCol->setContentsMargins(0, 0, 0, 0);
		nameCol->setSpacing(1);
		titleLabel_->setMinimumHeight(16);
		exeLabel_->setMinimumHeight(13);
		nameCol->addWidget(titleLabel_);
		nameCol->addWidget(exeLabel_);

		topRow->addLayout(nameCol, 1);

		auto *btnGroup = new QHBoxLayout();
		btnGroup->setContentsMargins(0, 0, 0, 0);
		btnGroup->setSpacing(3);
		btnGroup->addWidget(muteBtn_);
		btnGroup->addWidget(soloBtn_);
		btnGroup->addWidget(pinBtn_);
		btnGroup->addWidget(removeBtn_);
		topRow->addLayout(btnGroup);
		root->addLayout(topRow);

		// Middle row: horizontal studio VU meter
		root->addWidget(vuMeter_);

		// Bottom row: Custom fader slider + tabular dB pill readout
		auto *sliderRow = new QHBoxLayout();
		sliderRow->setContentsMargins(0, 0, 0, 0);
		sliderRow->setSpacing(6);
		sliderRow->addWidget(volumeSlider_, 1);

		dbLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		dbLabel_->setFixedWidth(60);
		sliderRow->addWidget(dbLabel_);

		root->addLayout(sliderRow);
	} else {
		setFixedWidth(kVerticalCardWidth);
		setMinimumHeight(246);
		setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

		root->setContentsMargins(6, 6, 6, 6);
		root->setSpacing(3);

		// Top header: centered Icon+StatusBadge (+ remove button when offline)
		auto *topRow = new QHBoxLayout();
		topRow->setContentsMargins(0, 0, 0, 0);
		topRow->setSpacing(2);
		topRow->addStretch(1);
		topRow->addWidget(iconBadge_);
		removeBtn_->setFixedSize(18, 18);
		topRow->addWidget(removeBtn_);
		topRow->addStretch(1);
		root->addLayout(topRow);

		titleLabel_->setAlignment(Qt::AlignCenter);
		exeLabel_->setAlignment(Qt::AlignCenter);
		root->addWidget(titleLabel_);
		root->addWidget(exeLabel_);

		// Center broadcast fader bay: vertical VU meter + aligned dB scale + console fader
		auto *faderRow = new QHBoxLayout();
		faderRow->setContentsMargins(0, 4, 0, 2);
		faderRow->setSpacing(4);
		faderRow->addStretch(1);

		vuMeter_->setThickness(9);
		faderRow->addWidget(vuMeter_);

		faderScale_ = new FaderScaleWidget(this);
		faderRow->addWidget(faderScale_);

		volumeSlider_->setMinimumHeight(104);
		volumeSlider_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
		faderRow->addWidget(volumeSlider_);

		faderRow->addStretch(1);
		root->addLayout(faderRow, 1);

		dbLabel_->setAlignment(Qt::AlignCenter);
		dbLabel_->setFixedHeight(18);
		root->addWidget(dbLabel_);

		// Bottom buttons: M / S / Pin
		auto *btnRow = new QHBoxLayout();
		btnRow->setContentsMargins(0, 2, 0, 0);
		btnRow->setSpacing(4);
		muteBtn_->setFixedSize(28, 22);
		soloBtn_->setFixedSize(28, 22);
		pinBtn_->setFixedSize(28, 22);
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
		const float db = sliderNormToDb(norm, maxGainDb_);
		lastGainDb_ = db;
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
		isMuted_ = checked;
		volumeSlider_->setMutedVisual(checked);
		applyVisualStyles();
		emit muteToggled(QString::fromStdString(channelId_), checked);
	});

	connect(soloBtn_, &QToolButton::toggled, this, [this](bool checked) {
		if (updatingUi_) {
			return;
		}
		isSolo_ = checked;
		applyVisualStyles();
		emit soloToggled(QString::fromStdString(channelId_), checked);
	});

	connect(pinBtn_, &QToolButton::toggled, this, [this](bool checked) {
		if (updatingUi_) {
			return;
		}
		isPinned_ = checked;
		applyVisualStyles();
		emit pinToggled(QString::fromStdString(channelId_), checked);
	});

	connect(removeBtn_, &QToolButton::clicked, this,
		[this]() { emit removeOfflineRequested(QString::fromStdString(channelId_)); });

	if (faderScale_) {
		faderScale_->setMaxGainDb(maxGainDb_);
	}
	updateFromSnapshot(initial);
}

void AppChannelWidget::setMaxGainDb(float maxDb)
{
	const float clamped = (maxDb > kMaxDb + 0.5f) ? kExtendedMaxDb : kMaxDb;
	if (std::fabs(maxGainDb_ - clamped) < 0.05f) {
		return;
	}
	maxGainDb_ = clamped;
	if (faderScale_) {
		faderScale_->setMaxGainDb(maxGainDb_);
	}
	if (!sliderDragging_ && volumeSlider_) {
		updatingUi_ = true;
		const int sliderVal =
			static_cast<int>(std::lround(dbToSliderNorm(lastGainDb_, maxGainDb_) * kSliderMax));
		if (volumeSlider_->value() != sliderVal) {
			volumeSlider_->setValue(sliderVal);
		}
		updatingUi_ = false;
	}
}

void AppChannelWidget::enterEvent(QEnterEvent *event)
{
	isHovered_ = true;
	applyVisualStyles();
	QFrame::enterEvent(event);
}

void AppChannelWidget::leaveEvent(QEvent *event)
{
	isHovered_ = false;
	applyVisualStyles();
	QFrame::leaveEvent(event);
}

void AppChannelWidget::changeEvent(QEvent *event)
{
	QFrame::changeEvent(event);
	if (applyingStyles_) {
		return;
	}
	if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)) {
		lastDbStyleMode_ = -1;
		applyVisualStyles(true);
		updateGainLabel(sliderNormToDb(static_cast<float>(volumeSlider_->value()) / kSliderMax, maxGainDb_),
				isMuted_);
	}
}

void AppChannelWidget::contextMenuEvent(QContextMenuEvent *event)
{
	if (!event) {
		return;
	}

	QMenu menu(this);

	QAction *resetAct = menu.addAction(QString::fromUtf8(obs_module_text("Context.ResetGain")));
	connect(resetAct, &QAction::triggered, this, [this]() {
		const int unityPos = static_cast<int>(std::lround(dbToSliderNorm(0.0f) * kSliderMax));
		volumeSlider_->setValue(unityPos);
	});

	menu.addSeparator();

	QAction *muteAct = menu.addAction(QString::fromUtf8(obs_module_text("Context.Mute")));
	muteAct->setCheckable(true);
	muteAct->setChecked(isMuted_);
	connect(muteAct, &QAction::triggered, this, [this](bool checked) { muteBtn_->setChecked(checked); });

	QAction *soloAct = menu.addAction(QString::fromUtf8(obs_module_text("Context.Solo")));
	soloAct->setCheckable(true);
	soloAct->setChecked(isSolo_);
	soloAct->setEnabled(isActive_);
	connect(soloAct, &QAction::triggered, this, [this](bool checked) { soloBtn_->setChecked(checked); });

	QAction *pinAct = menu.addAction(QString::fromUtf8(obs_module_text("Context.Pin")));
	pinAct->setCheckable(true);
	pinAct->setChecked(isPinned_);
	connect(pinAct, &QAction::triggered, this, [this](bool checked) { pinBtn_->setChecked(checked); });

	if (!exeKey_.empty()) {
		menu.addSeparator();
		const QString labelName =
			QString::fromStdString(!fullDisplayName_.empty() ? fullDisplayName_ : exeKey_).left(40);
		QAction *ignoreAct =
			menu.addAction(QString::fromUtf8(obs_module_text("Context.IgnoreApp")).arg(labelName));
		connect(ignoreAct, &QAction::triggered, this, [this]() {
			emit ignoreAppRequested(QString::fromStdString(exeKey_),
						QString::fromStdString(fullDisplayName_));
		});
	}

	if (!isActive_) {
		QAction *removeAct = menu.addAction(QString::fromUtf8(obs_module_text("Channel.RemoveOfflineTooltip")));
		connect(removeAct, &QAction::triggered, this,
			[this]() { emit removeOfflineRequested(QString::fromStdString(channelId_)); });
	}

	menu.exec(event->globalPos());
	event->accept();
}

void AppChannelWidget::applyIcon(const std::shared_ptr<const IconRgba> &icon)
{
	if (icon && icon->valid()) {
		QImage img(icon->pixels.data(), icon->width, icon->height, icon->width * 4, QImage::Format_RGBA8888);
		iconBadge_->setIconPixmap(
			QPixmap::fromImage(img.copy()).scaled(40, 40, Qt::KeepAspectRatio, Qt::SmoothTransformation));
		iconLoaded_ = true;
	} else if (!iconLoaded_) {
		const QIcon fallback = style()->standardIcon(QStyle::SP_MediaVolume);
		iconBadge_->setIconPixmap(fallback.pixmap(20, 20));
	}
}

void AppChannelWidget::updateGainLabel(float db, bool muted)
{
	QString text;
	int mode = 0; // 0 = normal, 1 = muted, 2 = boost, 3 = -inf

	if (muted) {
		text = QString::fromUtf8(obs_module_text("Channel.MutedShort"));
		mode = 1;
	} else if (db <= kMinDb + 0.1f) {
		text = QString::fromUtf8("-\xE2\x88\x9E dB");
		mode = 3;
	} else if (db > 0.05f) {
		text = QString("+%1 dB").arg(db, 0, 'f', 1);
		mode = 2;
	} else {
		text = QString("%1 dB").arg(db, 0, 'f', 1);
		mode = 0;
	}

	if (text != lastDbText_) {
		dbLabel_->setText(text);
		lastDbText_ = text;
	}

	if (mode != lastDbStyleMode_) {
		const UiColors c = resolveUiColors(palette());
		if (orientation_ == Qt::Horizontal) {
			dbLabel_->setAlignment((mode == 1 || mode == 2) ? Qt::AlignCenter
									: (Qt::AlignRight | Qt::AlignVCenter));
		}
		switch (mode) {
		case 1: // Muted badge
			dbLabel_->setStyleSheet("QLabel { color: #f46666; background-color: rgba(212, 63, 63, 34);"
						" border: 1px solid rgba(212, 63, 63, 65);"
						" border-radius: 4px; padding: 0px 4px; font-weight: bold; }");
			break;
		case 2: // Boost (+dB) badge
			dbLabel_->setStyleSheet(QString("QLabel { color: %1; background-color: rgba(235, 178, 52, 30);"
							" border: 1px solid rgba(235, 178, 52, 70);"
							" border-radius: 4px; padding: 0px 4px; font-weight: bold; }")
							.arg(c.dark ? "#f5c451" : "#b87900"));
			break;
		case 3: // -inf
			dbLabel_->setStyleSheet(
				QString("QLabel { color: %1; background: transparent; border: none; padding: 1px 2px; }")
					.arg(rgbaCss(c.textMuted)));
			break;
		default: // Normal dB
			dbLabel_->setStyleSheet(
				QString("QLabel { color: %1; background: transparent; border: none; padding: 1px 2px; }")
					.arg(rgbaCss(c.textPrimary)));
			break;
		}
		lastDbStyleMode_ = mode;
	}
}

void AppChannelWidget::applyVisualStyles(bool force)
{
	if (applyingStyles_) {
		return;
	}
	const UiColors c = resolveUiColors(palette());
	const int visualHash = (c.dark ? 1 : 0) | (isMuted_ ? 2 : 0) | (isSolo_ ? 4 : 0) | (isPinned_ ? 8 : 0) |
			       (isActive_ ? 16 : 0) | (isHovered_ ? 32 : 0);

	if (!force && visualHash == lastVisualHash_) {
		return;
	}
	applyingStyles_ = true;
	lastVisualHash_ = visualHash;

	// Determine card background and crisp semantic border
	QColor cardBg = c.cardBg;
	QColor cardBorder = isHovered_ ? c.cardBorderHover : c.cardBorder;
	QString borderStyle = "solid";

	if (!isActive_) {
		cardBg = isHovered_ ? c.cardBg : c.cardBgOffline;
		borderStyle = "dashed";
	} else if (isSolo_) {
		cardBg = c.cardBgSolo;
		cardBorder = c.cardBorderSolo;
	} else if (isMuted_) {
		cardBg = isHovered_ ? c.cardBg : c.cardBgMuted;
		cardBorder = c.cardBorderMuted;
	} else if (isHovered_) {
		cardBg = c.cardBgHover;
	}

	setStyleSheet(QString("#AppChannelCard {"
			      "  border: 1px %1 %2;"
			      "  border-radius: 7px;"
			      "  background-color: %3;"
			      "}")
			      .arg(borderStyle, rgbaCss(cardBorder), rgbaCss(cardBg)));

	// Match icon status badge cutout ring to card surface
	QColor cutout = cardBg;
	cutout.setAlpha(255);
	iconBadge_->setCutoutColor(cutout);

	// Title and exe label contrast (slightly dimmed when muted or offline)
	QColor titleCol = c.textPrimary;
	if (!isActive_) {
		titleCol.setAlpha(155);
	} else if (isMuted_) {
		titleCol.setAlpha(185);
	}
	titleLabel_->setStyleSheet(QString("color: %1; background: transparent; border: none;").arg(rgbaCss(titleCol)));
	exeLabel_->setStyleSheet(
		QString("color: %1; background: transparent; border: none;").arg(rgbaCss(c.textSecondary)));

	// Unified studio button styles with crisp hover transitions
	const QString idleBtnStyle =
		QString("QToolButton { background-color: %1; border: 1px solid %2; border-radius: 4px;"
			" font-weight: bold; font-size: 11px; padding: 0px; color: %3; }"
			"QToolButton:hover { background-color: %4; border-color: %5; }"
			"QToolButton:disabled { opacity: 0.4; }")
			.arg(rgbaCss(c.controlBg), rgbaCss(c.controlBorder), rgbaCss(c.textPrimary),
			     rgbaCss(c.controlBgHover), rgbaCss(c.cardBorderHover));

	muteBtn_->setStyleSheet(
		isMuted_
			? QString("QToolButton { background-color: %1; border: 1px solid rgba(255,255,255,35);"
				  " color: white; font-weight: bold; font-size: 11px; border-radius: 4px; padding: 0px; }"
				  "QToolButton:hover { background-color: #e24b4b; }")
				  .arg(c.muteRed.name())
			: idleBtnStyle);

	soloBtn_->setStyleSheet(
		isSolo_ ? QString("QToolButton { background-color: %1; border: 1px solid rgba(255,255,255,40);"
				  " color: #14161a; font-weight: bold; font-size: 11px; border-radius: 4px; padding: 0px; }"
				  "QToolButton:hover { background-color: #edb236; }")
				  .arg(c.soloAmber.name())
			: idleBtnStyle);

	pinBtn_->setStyleSheet(
		isPinned_ ? QString("QToolButton { background-color: %1; border: 1px solid rgba(255,255,255,35);"
				    " color: white; border-radius: 4px; padding: 0px; }"
				    "QToolButton:hover { background-color: %2; }")
				    .arg(c.accentBlue.name(), c.accentBlueHover.name())
			  : idleBtnStyle);

	pinBtn_->setIcon(makePinIcon(isPinned_ ? QColor(Qt::white) : c.textSecondary));

	removeBtn_->setStyleSheet(
		QString("QToolButton { background-color: %1; border: 1px solid %2; border-radius: 4px; padding: 0px; }"
			"QToolButton:hover { background-color: rgba(212, 63, 63, 180); border-color: rgba(235, 85, 85, 220); }")
			.arg(rgbaCss(c.controlBg), rgbaCss(c.controlBorder)));
	removeBtn_->setIcon(makeCloseIcon(c.textSecondary));

	soloBtn_->setEnabled(isActive_);
	removeBtn_->setVisible(!isActive_);
	applyingStyles_ = false;
}

void AppChannelWidget::updateFromSnapshot(const ChannelSnapshot &snap)
{
	updatingUi_ = true;

	if (!snap.exeKey.empty()) {
		exeKey_ = snap.exeKey;
	}
	fullDisplayName_ = snap.displayName;

	// Only format QStrings, elided text, and tooltips when metadata actually changes
	if (!textInitialized_ || snap.displayName != lastRawDisplayName_ || snap.exeName != lastRawExeName_ ||
	    snap.active != lastTextActive_ || snap.pid != lastTextPid_) {
		textInitialized_ = true;
		lastRawDisplayName_ = snap.displayName;
		lastRawExeName_ = snap.exeName;
		lastTextActive_ = snap.active;
		lastTextPid_ = snap.pid;

		const QString display = QString::fromStdString(snap.displayName);
		const QString exe = QString::fromStdString(snap.exeName);
		const QString exeText =
			snap.active
				? exe
				: QString("%1 • %2").arg(exe, QString::fromUtf8(obs_module_text("Channel.Offline")));

		QString renderedTitle = display;
		QString renderedExe = exeText;
		if (orientation_ == Qt::Vertical) {
			renderedTitle = QFontMetrics(titleLabel_->font())
						.elidedText(display, Qt::ElideRight, kVerticalTextMaxWidth);
			renderedExe = QFontMetrics(exeLabel_->font())
					      .elidedText(exeText, Qt::ElideRight, kVerticalTextMaxWidth);
		}

		if (renderedTitle != lastTitleText_) {
			titleLabel_->setText(renderedTitle);
			lastTitleText_ = renderedTitle;
		}
		if (renderedExe != lastExeText_) {
			exeLabel_->setText(renderedExe);
			lastExeText_ = renderedExe;
		}

		const QString tip = snap.active ? QString("%1\n%2 (PID: %3)").arg(display, exe).arg(snap.pid) : display;
		if (titleLabel_->toolTip() != tip) {
			titleLabel_->setToolTip(tip);
			exeLabel_->setToolTip(tip);
		}
	}

	isActive_ = snap.active;
	isMuted_ = snap.muted;
	isSolo_ = snap.solo;
	isPinned_ = snap.pinned;

	if (!iconLoaded_) {
		applyIcon(snap.icon);
	}

	const bool hasSound = snap.active && snap.preFaderPeakDb > -52.0f;
	if (!snap.active) {
		iconBadge_->setStatus(AppIconBadge::Status::Offline);
	} else if (hasSound && !snap.muted) {
		iconBadge_->setStatus(AppIconBadge::Status::Playing);
	} else if (hasSound && snap.muted) {
		iconBadge_->setStatus(AppIconBadge::Status::PlayingMuted);
	} else {
		iconBadge_->setStatus(AppIconBadge::Status::Silent);
	}

	muteBtn_->setChecked(snap.muted);
	soloBtn_->setChecked(snap.solo);
	pinBtn_->setChecked(snap.pinned);
	volumeSlider_->setMutedVisual(snap.muted);
	applyVisualStyles();

	lastGainDb_ = snap.gainDb;
	if (!sliderDragging_) {
		const int sliderVal =
			static_cast<int>(std::lround(dbToSliderNorm(snap.gainDb, maxGainDb_) * kSliderMax));
		if (volumeSlider_->value() != sliderVal) {
			volumeSlider_->setValue(sliderVal);
		}
	}

	updateGainLabel(snap.gainDb, snap.muted);
	vuMeter_->setLevels(snap.postFaderPeakDb, snap.peakHoldDb, snap.preFaderPeakDb, snap.muted);

	updatingUi_ = false;
}

} // namespace obs_app_mixer::ui
