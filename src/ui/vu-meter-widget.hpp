#pragma once

#include "core/gain-math.hpp"

#include <QWidget>

namespace obs_app_mixer::ui {

class VuMeterWidget : public QWidget {
	Q_OBJECT
public:
	explicit VuMeterWidget(Qt::Orientation orientation = Qt::Horizontal, QWidget *parent = nullptr);

	void setOrientation(Qt::Orientation orientation);
	Qt::Orientation orientation() const noexcept { return orientation_; }

	void setThickness(int px);
	void setLevels(float postPeakDb, float peakHoldDb, float prePeakDb, bool muted);

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	static float dbToNorm(float db) noexcept;
	void applyOrientationGeometry();

	Qt::Orientation orientation_ = Qt::Horizontal;
	int thickness_ = 0; // 0 = default (7px horizontal, 9px vertical)
	float postPeakDb_ = kMinDb;
	float peakHoldDb_ = kMinDb;
	float prePeakDb_ = kMinDb;
	bool muted_ = false;
};

} // namespace obs_app_mixer::ui
