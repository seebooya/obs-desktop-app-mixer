#include "ui/vu-meter-widget.hpp"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace obs_app_mixer::ui {

VuMeterWidget::VuMeterWidget(Qt::Orientation orientation, QWidget *parent)
	: QWidget(parent), orientation_(orientation)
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

void VuMeterWidget::applyOrientationGeometry()
{
	if (orientation_ == Qt::Horizontal) {
		setMinimumWidth(60);
		setMaximumWidth(QWIDGETSIZE_MAX);
		setFixedHeight(7);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	} else {
		setFixedWidth(9);
		setMinimumHeight(80);
		setMaximumHeight(QWIDGETSIZE_MAX);
		setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	}
}

void VuMeterWidget::setLevels(float postPeakDb, float peakHoldDb, float prePeakDb, bool muted)
{
	const bool changed = std::fabs(postPeakDb_ - postPeakDb) > 0.15f ||
			     std::fabs(peakHoldDb_ - peakHoldDb) > 0.15f ||
			     std::fabs(prePeakDb_ - prePeakDb) > 0.25f || muted_ != muted;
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
	return (orientation_ == Qt::Horizontal) ? QSize(140, 7) : QSize(9, 130);
}

QSize VuMeterWidget::minimumSizeHint() const
{
	return (orientation_ == Qt::Horizontal) ? QSize(60, 7) : QSize(9, 80);
}

float VuMeterWidget::dbToNorm(float db) noexcept
{
	return std::clamp((db - kMinDb) / (0.0f - kMinDb), 0.0f, 1.0f);
}

void VuMeterWidget::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);

	const QRectF r = rect().adjusted(0.5, 0.5, -0.5, -0.5);
	const qreal radius = 3.0;

	// Background track
	QPainterPath bgPath;
	bgPath.addRoundedRect(r, radius, radius);
	p.fillPath(bgPath, QColor(28, 30, 36));
	p.setClipPath(bgPath);

	const qreal w = r.width();
	const qreal h = r.height();

	if (orientation_ == Qt::Horizontal) {
		if (muted_) {
			// Show subtle pre-fader ghost meter so the user can tell a muted app is still producing sound
			const qreal preW = w * dbToNorm(prePeakDb_);
			if (preW > 1.0) {
				p.fillRect(QRectF(r.left(), r.top(), preW, h), QColor(115, 122, 138, 120));
			}
		} else {
			const float norm = dbToNorm(postPeakDb_);
			const qreal fillW = w * norm;

			// Standard OBS color thresholds: green up to -20 dB, yellow -20..-9 dB, red -9..0 dB
			const qreal greenEnd = w * dbToNorm(-20.0f);
			const qreal yellowEnd = w * dbToNorm(-9.0f);

			if (fillW > 0.5) {
				const qreal gW = std::min(fillW, greenEnd);
				if (gW > 0.0) {
					p.fillRect(QRectF(r.left(), r.top(), gW, h), QColor(62, 198, 108));
				}
				if (fillW > greenEnd) {
					const qreal yW = std::min(fillW, yellowEnd) - greenEnd;
					if (yW > 0.0) {
						p.fillRect(QRectF(r.left() + greenEnd, r.top(), yW, h),
							   QColor(235, 194, 52));
					}
				}
				if (fillW > yellowEnd) {
					const qreal rW = fillW - yellowEnd;
					if (rW > 0.0) {
						p.fillRect(QRectF(r.left() + yellowEnd, r.top(), rW, h),
							   QColor(232, 74, 74));
					}
				}
			}

			// Peak hold marker
			const float holdNorm = dbToNorm(peakHoldDb_);
			if (holdNorm > 0.01f) {
				const qreal holdX = r.left() + std::clamp<qreal>(w * holdNorm - 1.5, 0.0, w - 2.0);
				QColor holdColor = (peakHoldDb_ > -9.0f)    ? QColor(255, 105, 105)
						   : (peakHoldDb_ > -20.0f) ? QColor(255, 224, 96)
									    : QColor(126, 236, 160);
				p.fillRect(QRectF(holdX, r.top(), 2.0, h), holdColor);
			}
		}

		// Subtle scale ticks at -40, -20, -9 dB
		p.setPen(QColor(255, 255, 255, 32));
		for (float tickDb : {-40.0f, -20.0f, -9.0f}) {
			const qreal x = r.left() + w * dbToNorm(tickDb);
			p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
		}
	} else {
		// Vertical mode: fill bottom-to-top
		if (muted_) {
			const qreal preH = h * dbToNorm(prePeakDb_);
			if (preH > 1.0) {
				p.fillRect(QRectF(r.left(), r.bottom() - preH, w, preH), QColor(115, 122, 138, 120));
			}
		} else {
			const float norm = dbToNorm(postPeakDb_);
			const qreal fillH = h * norm;

			const qreal greenEnd = h * dbToNorm(-20.0f);
			const qreal yellowEnd = h * dbToNorm(-9.0f);

			if (fillH > 0.5) {
				const qreal gH = std::min(fillH, greenEnd);
				if (gH > 0.0) {
					p.fillRect(QRectF(r.left(), r.bottom() - gH, w, gH), QColor(62, 198, 108));
				}
				if (fillH > greenEnd) {
					const qreal yH = std::min(fillH, yellowEnd) - greenEnd;
					if (yH > 0.0) {
						p.fillRect(QRectF(r.left(), r.bottom() - greenEnd - yH, w, yH),
							   QColor(235, 194, 52));
					}
				}
				if (fillH > yellowEnd) {
					const qreal rH = fillH - yellowEnd;
					if (rH > 0.0) {
						p.fillRect(QRectF(r.left(), r.bottom() - yellowEnd - rH, w, rH),
							   QColor(232, 74, 74));
					}
				}
			}

			// Peak hold marker (horizontal bar)
			const float holdNorm = dbToNorm(peakHoldDb_);
			if (holdNorm > 0.01f) {
				const qreal holdY = r.bottom() - std::clamp<qreal>(h * holdNorm + 0.5, 2.0, h);
				QColor holdColor = (peakHoldDb_ > -9.0f)    ? QColor(255, 105, 105)
						   : (peakHoldDb_ > -20.0f) ? QColor(255, 224, 96)
									    : QColor(126, 236, 160);
				p.fillRect(QRectF(r.left(), holdY, w, 2.0), holdColor);
			}
		}

		// Subtle horizontal scale ticks at -40, -20, -9 dB
		p.setPen(QColor(255, 255, 255, 32));
		for (float tickDb : {-40.0f, -20.0f, -9.0f}) {
			const qreal y = r.bottom() - h * dbToNorm(tickDb);
			p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
		}
	}
}

} // namespace obs_app_mixer::ui
