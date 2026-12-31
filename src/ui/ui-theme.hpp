#pragma once

#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QPointF>
#include <QRectF>

#include <cmath>

namespace obs_app_mixer::ui {

struct UiColors {
	bool dark = true;

	QColor cardBg;
	QColor cardBgHover;
	QColor cardBgMuted;
	QColor cardBgSolo;
	QColor cardBgOffline;
	QColor cardBorder;
	QColor cardBorderHover;
	QColor cardBorderMuted;
	QColor cardBorderSolo;

	QColor textPrimary;
	QColor textSecondary;
	QColor textMuted;

	QColor controlBg;
	QColor controlBgHover;
	QColor controlBorder;

	QColor meterTrack;
	QColor meterTrackBorder;
	QColor meterTick;

	QColor faderTrack;
	QColor faderFill;
	QColor faderFillBoost;
	QColor faderFillMuted;
	QColor faderUnityTick;
	QColor faderThumbBg;
	QColor faderThumbBorder;
	QColor faderThumbLine;

	QColor accentBlue;
	QColor accentBlueHover;
	QColor muteRed;
	QColor soloAmber;
	QColor activeGreen;
	QColor separator;
};

inline bool isDarkPalette(const QPalette &pal)
{
	return pal.color(QPalette::Window).lightnessF() < 0.5;
}

inline UiColors resolveUiColors(const QPalette &pal)
{
	UiColors c;
	c.dark = isDarkPalette(pal);

	if (c.dark) {
		c.cardBg = QColor(42, 46, 55, 215);
		c.cardBgHover = QColor(49, 54, 65, 235);
		c.cardBgMuted = QColor(37, 39, 46, 185);
		c.cardBgSolo = QColor(56, 50, 38, 225);
		c.cardBgOffline = QColor(35, 38, 45, 145);

		c.cardBorder = QColor(255, 255, 255, 24);
		c.cardBorderHover = QColor(255, 255, 255, 48);
		c.cardBorderMuted = QColor(218, 72, 72, 95);
		c.cardBorderSolo = QColor(232, 174, 46, 170);

		c.textPrimary = pal.color(QPalette::WindowText);
		c.textSecondary = QColor(156, 165, 182);
		c.textMuted = QColor(122, 130, 146);

		c.controlBg = QColor(255, 255, 255, 15);
		c.controlBgHover = QColor(255, 255, 255, 30);
		c.controlBorder = QColor(255, 255, 255, 28);

		c.meterTrack = QColor(22, 24, 30);
		c.meterTrackBorder = QColor(255, 255, 255, 18);
		c.meterTick = QColor(255, 255, 255, 36);

		c.faderTrack = QColor(24, 27, 34);
		c.faderFill = QColor(76, 139, 245);
		c.faderFillBoost = QColor(235, 178, 52);
		c.faderFillMuted = QColor(96, 104, 120);
		c.faderUnityTick = QColor(255, 255, 255, 95);
		c.faderThumbBg = QColor(234, 238, 246);
		c.faderThumbBorder = QColor(24, 28, 36, 190);
		c.faderThumbLine = QColor(42, 48, 60);

		c.accentBlue = QColor(64, 124, 226);
		c.accentBlueHover = QColor(82, 142, 242);
		c.muteRed = QColor(212, 63, 63);
		c.soloAmber = QColor(224, 163, 38);
		c.activeGreen = QColor(52, 208, 117);
		c.separator = QColor(255, 255, 255, 20);
	} else {
		c.cardBg = QColor(255, 255, 255, 215);
		c.cardBgHover = QColor(248, 250, 254, 245);
		c.cardBgMuted = QColor(242, 240, 242, 195);
		c.cardBgSolo = QColor(255, 249, 234, 235);
		c.cardBgOffline = QColor(242, 244, 248, 160);

		c.cardBorder = QColor(20, 28, 45, 28);
		c.cardBorderHover = QColor(20, 28, 45, 58);
		c.cardBorderMuted = QColor(204, 58, 58, 105);
		c.cardBorderSolo = QColor(212, 148, 24, 175);

		c.textPrimary = pal.color(QPalette::WindowText);
		c.textSecondary = QColor(96, 104, 120);
		c.textMuted = QColor(132, 140, 154);

		c.controlBg = QColor(18, 24, 38, 12);
		c.controlBgHover = QColor(18, 24, 38, 24);
		c.controlBorder = QColor(18, 24, 38, 30);

		c.meterTrack = QColor(216, 220, 228);
		c.meterTrackBorder = QColor(18, 24, 38, 28);
		c.meterTick = QColor(18, 24, 38, 45);

		c.faderTrack = QColor(208, 213, 224);
		c.faderFill = QColor(56, 118, 224);
		c.faderFillBoost = QColor(218, 154, 28);
		c.faderFillMuted = QColor(154, 162, 176);
		c.faderUnityTick = QColor(20, 28, 45, 115);
		c.faderThumbBg = QColor(255, 255, 255);
		c.faderThumbBorder = QColor(68, 78, 96, 185);
		c.faderThumbLine = QColor(56, 118, 224);

		c.accentBlue = QColor(52, 112, 218);
		c.accentBlueHover = QColor(68, 128, 234);
		c.muteRed = QColor(206, 56, 56);
		c.soloAmber = QColor(218, 152, 26);
		c.activeGreen = QColor(36, 176, 94);
		c.separator = QColor(20, 28, 45, 24);
	}

	return c;
}

inline QString rgbaCss(const QColor &c)
{
	return QString("rgba(%1, %2, %3, %4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}

inline QFont makeTabularFont(const QFont &base, qreal pointDelta = -0.5)
{
	QFont f(QStringLiteral("Consolas"));
	f.setStyleHint(QFont::Monospace);
	const qreal basePt = (base.pointSizeF() > 0.0) ? base.pointSizeF() : 9.0;
	f.setPointSizeF(std::max<qreal>(7.5, basePt + pointDelta));
	return f;
}

inline QPixmap makeHiDpiPixmap(int logicalSize, qreal dpr = 2.0)
{
	QPixmap pm(static_cast<int>(std::lround(logicalSize * dpr)), static_cast<int>(std::lround(logicalSize * dpr)));
	pm.setDevicePixelRatio(dpr);
	pm.fill(Qt::transparent);
	return pm;
}

inline QIcon makePinIcon(const QColor &color)
{
	QPixmap pm = makeHiDpiPixmap(14);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	p.setBrush(color);

	// Crisp vertical pushpin silhouette
	p.drawRoundedRect(QRectF(3.5, 1.5, 7.0, 1.9), 0.9, 0.9);
	p.drawRect(QRectF(5.2, 3.2, 3.6, 3.8));
	p.drawRoundedRect(QRectF(2.8, 6.7, 8.4, 1.9), 0.9, 0.9);

	QPen needlePen(color, 1.5, Qt::SolidLine, Qt::RoundCap);
	p.setPen(needlePen);
	p.drawLine(QPointF(7.0, 8.6), QPointF(7.0, 12.6));
	return QIcon(pm);
}

inline QIcon makeGearIcon(const QColor &color)
{
	QPixmap pm = makeHiDpiPixmap(16);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.translate(8.0, 8.0);

	// 8 subtle gear teeth
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	for (int i = 0; i < 8; ++i) {
		p.save();
		p.rotate(i * 45.0);
		p.drawRoundedRect(QRectF(-1.15, -6.7, 2.3, 2.5), 0.8, 0.8);
		p.restore();
	}

	// Outer ring with hollow center
	QPainterPath ring;
	ring.addEllipse(QPointF(0.0, 0.0), 4.7, 4.7);
	ring.addEllipse(QPointF(0.0, 0.0), 2.1, 2.1);
	ring.setFillRule(Qt::OddEvenFill);
	p.drawPath(ring);

	return QIcon(pm);
}

inline QIcon makeSliderLayoutIcon(bool verticalBars, const QColor &color)
{
	QPixmap pm = makeHiDpiPixmap(16);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	p.setBrush(color);

	if (verticalBars) {
		const qreal xs[3] = {3.2, 8.0, 12.8};
		const qreal knobYs[3] = {5.2, 10.6, 7.2};
		for (int i = 0; i < 3; ++i) {
			p.drawRoundedRect(QRectF(xs[i] - 0.75, 2.0, 1.5, 12.0), 0.75, 0.75);
			p.drawRoundedRect(QRectF(xs[i] - 2.1, knobYs[i] - 1.4, 4.2, 2.8), 1.0, 1.0);
		}
	} else {
		const qreal ys[3] = {3.2, 8.0, 12.8};
		const qreal knobXs[3] = {10.2, 5.2, 11.2};
		for (int i = 0; i < 3; ++i) {
			p.drawRoundedRect(QRectF(2.0, ys[i] - 0.75, 12.0, 1.5), 0.75, 0.75);
			p.drawRoundedRect(QRectF(knobXs[i] - 1.4, ys[i] - 2.1, 2.8, 4.2), 1.0, 1.0);
		}
	}

	return QIcon(pm);
}

inline QIcon makeSearchIcon(const QColor &color)
{
	QPixmap pm = makeHiDpiPixmap(14);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);

	QPen pen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);
	p.drawEllipse(QPointF(6.0, 6.0), 3.7, 3.7);
	p.drawLine(QPointF(8.9, 8.9), QPointF(12.2, 12.2));
	return QIcon(pm);
}

inline QIcon makeCloseIcon(const QColor &color)
{
	QPixmap pm = makeHiDpiPixmap(12);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);

	QPen pen(color, 1.6, Qt::SolidLine, Qt::RoundCap);
	p.setPen(pen);
	p.drawLine(QPointF(3.0, 3.0), QPointF(9.0, 9.0));
	p.drawLine(QPointF(9.0, 3.0), QPointF(3.0, 9.0));
	return QIcon(pm);
}

inline QPixmap makeSpeakerPixmap(const QColor &color)
{
	QPixmap pm = makeHiDpiPixmap(14);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);

	// Speaker body
	QPainterPath body;
	body.moveTo(2.0, 5.2);
	body.lineTo(4.4, 5.2);
	body.lineTo(7.4, 2.6);
	body.lineTo(7.4, 11.4);
	body.lineTo(4.4, 8.8);
	body.lineTo(2.0, 8.8);
	body.closeSubpath();
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	p.drawPath(body);

	// Sound waves
	QPen wavePen(color, 1.3, Qt::SolidLine, Qt::RoundCap);
	p.setPen(wavePen);
	p.setBrush(Qt::NoBrush);
	p.drawArc(QRectF(7.2, 4.4, 3.2, 5.2), -55 * 16, 110 * 16);
	p.drawArc(QRectF(7.6, 2.6, 5.0, 8.8), -55 * 16, 110 * 16);
	return pm;
}

} // namespace obs_app_mixer::ui
