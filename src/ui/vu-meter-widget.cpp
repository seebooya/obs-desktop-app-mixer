#include "ui/vu-meter-widget.hpp"
#include "ui/ui-theme.hpp"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace obs_app_mixer::ui {

VuMeterWidget::VuMeterWidget(Qt::Orientation orientation, QWidget *parent) : QWidget(parent), orientation_(orientation)
{
	applyOrientationGeometry();
}

void VuMeterWidget::setOrientation(Qt::Orientation orientation)
{
	if (orientation_ == orientation) {
		return;
	}
	orientation_ = orientation;
	applyOrientationGeometry();
	updateGeometry();
	update();
}

void VuMeterWidget::setThickness(int px)
{
	if (thickness_ == px) {
		return;
	}
	thickness_ = std::max(0, px);
	applyOrientationGeometry();
	updateGeometry();
	update();
}

void VuMeterWidget::applyOrientationGeometry()
{
	if (orientation_ == Qt::Horizontal) {
		const int h = (thickness_ > 0) ? thickness_ : 7;
		setMinimumWidth(60);
		setMaximumWidth(QWIDGETSIZE_MAX);
		setFixedHeight(h);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	} else {
		const int w = (thickness_ > 0) ? thickness_ : 9;
		setFixedWidth(w);
		setMinimumHeight(80);
		setMaximumHeight(QWIDGETSIZE_MAX);
		setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	}
}

void VuMeterWidget::setLevels(float postPeakDb, float peakHoldDb, float prePeakDb, bool muted)
{
	const bool postSilent = (postPeakDb <= kMinDb + 0.2f && postPeakDb_ <= kMinDb + 0.2f);
	const bool holdSilent = (peakHoldDb <= kMinDb + 0.2f && peakHoldDb_ <= kMinDb + 0.2f);
	const bool preSilent = (prePeakDb <= kMinDb + 0.2f && prePeakDb_ <= kMinDb + 0.2f);

	const bool changed = (!postSilent && std::fabs(postPeakDb_ - postPeakDb) > 0.35f) ||
			     (!holdSilent && std::fabs(peakHoldDb_ - peakHoldDb) > 0.35f) ||
			     (muted && !preSilent && std::fabs(prePeakDb_ - prePeakDb) > 0.45f) || muted_ != muted;
	postPeakDb_ = postPeakDb;
	peakHoldDb_ = peakHoldDb;
	prePeakDb_ = prePeakDb;
	muted_ = muted;
	if (changed) {
		update();
	}
}

QSize VuMeterWidget::sizeHint() const
{
	if (orientation_ == Qt::Horizontal) {
		return QSize(140, (thickness_ > 0) ? thickness_ : 7);
	}
	return QSize((thickness_ > 0) ? thickness_ : 9, 136);
}

QSize VuMeterWidget::minimumSizeHint() const
{
	if (orientation_ == Qt::Horizontal) {
		return QSize(60, (thickness_ > 0) ? thickness_ : 7);
	}
	return QSize((thickness_ > 0) ? thickness_ : 9, 80);
}

float VuMeterWidget::dbToNorm(float db) noexcept
{
	return std::clamp((db - kMinDb) / (0.0f - kMinDb), 0.0f, 1.0f);
}

void VuMeterWidget::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const UiColors colors = resolveUiColors(palette());
	const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	const qreal radius = std::min<qreal>(3.5, std::min(r.width(), r.height()) * 0.48);

	// Recessed background track
	QPainterPath bgPath;
	bgPath.addRoundedRect(r, radius, radius);
	p.fillPath(bgPath, colors.meterTrack);

	p.save();
	p.setClipPath(bgPath);

	const qreal w = r.width();
	const qreal h = r.height();

	// Standard OBS zones with smooth studio transitions around -20 dB and -9 dB
	const qreal greenPos = static_cast<qreal>(dbToNorm(-20.0f));
	const qreal yellowPos = static_cast<qreal>(dbToNorm(-9.0f));

	const QColor greenLow(38, 178, 96);
	const QColor greenHigh(56, 212, 118);
	const QColor yellowCol(240, 194, 52);
	const QColor redCol(238, 76, 76);

	if (orientation_ == Qt::Horizontal) {
		if (muted_) {
			const qreal preW = w * dbToNorm(prePeakDb_);
			if (preW > 1.0) {
				const QRectF fillRect(r.left(), r.top(), preW, h);
				QColor ghostCol = colors.dark ? QColor(118, 126, 146, 115) : QColor(124, 134, 152, 120);
				p.fillRect(fillRect, ghostCol);

				// Subtle diagonal striping so muted ghost signal is instantly readable
				p.setPen(
					QPen(colors.dark ? QColor(255, 255, 255, 22) : QColor(255, 255, 255, 55), 1.0));
				for (qreal x = r.left() - h; x < r.left() + preW; x += 6.0) {
					p.drawLine(QPointF(x, r.bottom()), QPointF(x + h, r.top()));
				}
			}
		} else {
			const qreal fillW = w * dbToNorm(postPeakDb_);
			if (fillW > 0.5) {
				QLinearGradient grad(r.left(), 0.0, r.right(), 0.0);
				grad.setColorAt(0.0, greenLow);
				grad.setColorAt(std::max<qreal>(0.0, greenPos - 0.04), greenHigh);
				grad.setColorAt(std::min<qreal>(1.0, greenPos + 0.03), yellowCol);
				grad.setColorAt(std::max<qreal>(0.0, yellowPos - 0.025), yellowCol);
				grad.setColorAt(std::min<qreal>(1.0, yellowPos + 0.02), redCol);
				grad.setColorAt(1.0, redCol);

				const QRectF fillRect(r.left(), r.top(), fillW, h);
				p.fillRect(fillRect, grad);

				// Subtle top highlight sheen for studio polish
				p.fillRect(QRectF(r.left(), r.top(), fillW, std::max<qreal>(1.0, h * 0.32)),
					   QColor(255, 255, 255, 34));
			}

			// Peak hold marker with soft glow halo
			const float holdNorm = dbToNorm(peakHoldDb_);
			if (holdNorm > 0.01f) {
				const qreal holdX = r.left() + std::clamp<qreal>(w * holdNorm - 1.5, 0.0, w - 2.5);
				QColor holdColor = (peakHoldDb_ > -9.0f)    ? QColor(255, 112, 112)
						   : (peakHoldDb_ > -20.0f) ? QColor(255, 228, 108)
									    : QColor(124, 242, 166);
				QColor glowColor = holdColor;
				glowColor.setAlpha(60);
				p.fillRect(QRectF(holdX - 1.5, r.top(), 5.5, h), glowColor);
				p.fillRect(QRectF(holdX, r.top(), 2.2, h), holdColor);
			}
		}

		// Subtle scale ticks at -48, -30, -20, -9 dB
		p.setPen(colors.meterTick);
		for (float tickDb : {-48.0f, -30.0f, -20.0f, -9.0f}) {
			const qreal x = r.left() + w * dbToNorm(tickDb);
			p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
		}
	} else {
		// Vertical mode: fill bottom-to-top
		if (muted_) {
			const qreal preH = h * dbToNorm(prePeakDb_);
			if (preH > 1.0) {
				const QRectF fillRect(r.left(), r.bottom() - preH, w, preH);
				QColor ghostCol = colors.dark ? QColor(118, 126, 146, 115) : QColor(124, 134, 152, 120);
				p.fillRect(fillRect, ghostCol);

				p.setPen(
					QPen(colors.dark ? QColor(255, 255, 255, 22) : QColor(255, 255, 255, 55), 1.0));
				for (qreal y = r.bottom(); y > r.bottom() - preH - w; y -= 6.0) {
					p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y - w));
				}
			}
		} else {
			const qreal fillH = h * dbToNorm(postPeakDb_);
			if (fillH > 0.5) {
				QLinearGradient grad(0.0, r.bottom(), 0.0, r.top());
				grad.setColorAt(0.0, greenLow);
				grad.setColorAt(std::max<qreal>(0.0, greenPos - 0.04), greenHigh);
				grad.setColorAt(std::min<qreal>(1.0, greenPos + 0.03), yellowCol);
				grad.setColorAt(std::max<qreal>(0.0, yellowPos - 0.025), yellowCol);
				grad.setColorAt(std::min<qreal>(1.0, yellowPos + 0.02), redCol);
				grad.setColorAt(1.0, redCol);

				const QRectF fillRect(r.left(), r.bottom() - fillH, w, fillH);
				p.fillRect(fillRect, grad);

				// Subtle left edge sheen
				p.fillRect(QRectF(r.left(), r.bottom() - fillH, std::max<qreal>(1.2, w * 0.30), fillH),
					   QColor(255, 255, 255, 34));
			}

			// Peak hold marker (horizontal bar with glow)
			const float holdNorm = dbToNorm(peakHoldDb_);
			if (holdNorm > 0.01f) {
				const qreal holdY = r.bottom() - std::clamp<qreal>(h * holdNorm + 0.5, 2.2, h);
				QColor holdColor = (peakHoldDb_ > -9.0f)    ? QColor(255, 112, 112)
						   : (peakHoldDb_ > -20.0f) ? QColor(255, 228, 108)
									    : QColor(124, 242, 166);
				QColor glowColor = holdColor;
				glowColor.setAlpha(60);
				p.fillRect(QRectF(r.left(), holdY - 1.5, w, 5.2), glowColor);
				p.fillRect(QRectF(r.left(), holdY, w, 2.2), holdColor);
			}
		}

		// Subtle horizontal scale ticks at -48, -30, -20, -9 dB
		p.setPen(colors.meterTick);
		for (float tickDb : {-48.0f, -30.0f, -20.0f, -9.0f}) {
			const qreal y = r.bottom() - h * dbToNorm(tickDb);
			p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
		}
	}

	p.restore();

	// Crisp subtle recessed outline
	p.setPen(QPen(colors.meterTrackBorder, 1.0));
	p.setBrush(Qt::NoBrush);
	p.drawPath(bgPath);
}

} // namespace obs_app_mixer::ui
