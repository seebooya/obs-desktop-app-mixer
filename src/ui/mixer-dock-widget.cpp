#include "ui/mixer-dock-widget.hpp"
#include "obs/plugin-locale.hpp"
#include "obs/source-registry.hpp"
#include "plugin-support.h"
#include "ui/ui-theme.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QAction>
#include <QActionGroup>
#include <QDockWidget>
#include <QEvent>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QIcon>
#include <QMenu>
#include <QMetaObject>
#include <QPalette>
#include <QPoint>
#include <QPointer>
#include <QScrollBar>
#include <QSettings>
#include <QShowEvent>
#include <QVariant>
#include <QWheelEvent>

#include <algorithm>
#include <unordered_set>

namespace obs_app_mixer::ui {

namespace {

bool hasUnmutedGlobalDesktopAudio()
{
	// OBS global audio channels 1 and 2 are Desktop Audio 1 and Desktop Audio 2
	for (uint32_t ch = 1; ch <= 2; ++ch) {
		obs_source_t *src = obs_get_output_source(ch);
		if (!src) {
			continue;
		}
		const bool unmuted = !obs_source_muted(src);
		obs_source_release(src);
		if (unmuted) {
			return true;
		}
	}
	return false;
}

void muteGlobalDesktopAudio()
{
	for (uint32_t ch = 1; ch <= 2; ++ch) {
		obs_source_t *src = obs_get_output_source(ch);
		if (!src) {
			continue;
		}
		obs_source_set_muted(src, true);
		obs_source_release(src);
	}
}

bool getCurrentSceneInfo(std::string &outKey, std::string &outName)
{
	obs_source_t *sceneSrc = obs_frontend_get_current_scene();
	if (!sceneSrc) {
		return false;
	}
	const char *uuid = obs_source_get_uuid(sceneSrc);
	const char *name = obs_source_get_name(sceneSrc);
	outName = name ? std::string(name) : std::string();
	outKey = (uuid && uuid[0] != '\0') ? std::string(uuid) : outName;
	obs_source_release(sceneSrc);
	return !outKey.empty();
}

uint32_t queryObsTransitionDurationMs()
{
	const int dur = obs_frontend_get_transition_duration();
	return (dur > 0) ? static_cast<uint32_t>(dur) : 0;
}

} // namespace

MixerDockWidget::MixerDockWidget(QWidget *parent) : QWidget(parent)
{
	setMinimumWidth(260);

	QSettings uiSettings("obs-desktop-app-mixer", "DockUI");
	verticalLayout_ = uiSettings.value("verticalLayout", false).toBool();

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 7);
	root->setSpacing(6);

	// 1. "No source in scene" quick-setup banner
	noSourceBanner_ = new QFrame(this);
	noSourceBanner_->setObjectName("NoSourceBanner");
	auto *noSrcLayout = new QVBoxLayout(noSourceBanner_);
	noSrcLayout->setContentsMargins(10, 8, 10, 8);
	noSrcLayout->setSpacing(6);

	noSourceLabel_ = new QLabel(QString::fromUtf8(obs_module_text("Dock.NoSourceText")), noSourceBanner_);
	noSourceLabel_->setWordWrap(true);
	noSourceLabel_->setStyleSheet("border: none; background: transparent;");
	noSrcLayout->addWidget(noSourceLabel_);

	addSourceBtn_ = new QPushButton(QString::fromUtf8(obs_module_text("Dock.AddSourceBtn")), noSourceBanner_);
	addSourceBtn_->setCursor(Qt::PointingHandCursor);
	connect(addSourceBtn_, &QPushButton::clicked, this, &MixerDockWidget::onAddSourceToSceneClicked);
	noSrcLayout->addWidget(addSourceBtn_);
	root->addWidget(noSourceBanner_);

	// 2. Duplicate Desktop Audio warning banner
	echoWarningBanner_ = new QFrame(this);
	echoWarningBanner_->setObjectName("EchoWarningBanner");
	auto *warnLayout = new QHBoxLayout(echoWarningBanner_);
	warnLayout->setContentsMargins(8, 5, 8, 5);
	warnLayout->setSpacing(6);

	echoWarnLabel_ = new QLabel(QString::fromUtf8(obs_module_text("Dock.EchoWarning")), echoWarningBanner_);
	echoWarnLabel_->setWordWrap(true);
	echoWarnLabel_->setStyleSheet("border: none; background: transparent; font-size: 11px;");
	warnLayout->addWidget(echoWarnLabel_, 1);

	muteDesktopBtn_ =
		new QPushButton(QString::fromUtf8(obs_module_text("Dock.MuteDesktopBtn")), echoWarningBanner_);
	muteDesktopBtn_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	muteDesktopBtn_->setCursor(Qt::PointingHandCursor);
	connect(muteDesktopBtn_, &QPushButton::clicked, this, &MixerDockWidget::onMuteDesktopAudioClicked);
	warnLayout->addWidget(muteDesktopBtn_);
	echoWarningBanner_->setVisible(false);
	root->addWidget(echoWarningBanner_);

	// 3. Source selector (shown when multiple mixer sources exist)
	sourceSelector_ = new QComboBox(this);
	sourceSelector_->setVisible(false);
	connect(sourceSelector_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
		&MixerDockWidget::onSourceSelectionChanged);
	root->addWidget(sourceSelector_);

	// 4. Toolbar: Search + Add Window + Layout Toggle + Settings
	auto *toolbar = new QHBoxLayout();
	toolbar->setContentsMargins(0, 0, 0, 0);
	toolbar->setSpacing(4);

	searchEdit_ = new QLineEdit(this);
	searchEdit_->setPlaceholderText(QString::fromUtf8(obs_module_text("Dock.SearchPlaceholder")));
	searchEdit_->setClearButtonEnabled(true);
	searchEdit_->setFixedHeight(27);
	searchIconAction_ = searchEdit_->addAction(QIcon(), QLineEdit::LeadingPosition);
	toolbar->addWidget(searchEdit_, 1);

	addWindowBtn_ = new QToolButton(this);
	addWindowBtn_->setText(QString::fromUtf8(obs_module_text("Dock.AddWindowBtn")));
	addWindowBtn_->setToolTip(QString::fromUtf8(obs_module_text("Dock.AddWindowTooltip")));
	addWindowBtn_->setFixedHeight(27);
	addWindowBtn_->setCursor(Qt::PointingHandCursor);
	connect(addWindowBtn_, &QToolButton::clicked, this, &MixerDockWidget::onShowAddWindowMenu);
	toolbar->addWidget(addWindowBtn_);

	layoutToggleBtn_ = new QToolButton(this);
	layoutToggleBtn_->setCheckable(true);
	layoutToggleBtn_->setChecked(verticalLayout_);
	layoutToggleBtn_->setFixedSize(27, 27);
	layoutToggleBtn_->setIconSize(QSize(15, 15));
	layoutToggleBtn_->setCursor(Qt::PointingHandCursor);
	connect(layoutToggleBtn_, &QToolButton::clicked, this, &MixerDockWidget::onToggleLayoutClicked);
	toolbar->addWidget(layoutToggleBtn_);

	settingsBtn_ = new QToolButton(this);
	settingsBtn_->setFixedSize(27, 27);
	settingsBtn_->setIconSize(QSize(15, 15));
	settingsBtn_->setCursor(Qt::PointingHandCursor);
	settingsBtn_->setToolTip(QString::fromUtf8(obs_module_text("Dock.SettingsTooltip")));
	connect(settingsBtn_, &QToolButton::clicked, this, &MixerDockWidget::onShowSettingsMenu);
	toolbar->addWidget(settingsBtn_);

	root->addLayout(toolbar);

	// 4b. Compact active scene profile bar (shared across scenes vs separate for this scene)
	sceneProfileBar_ = new QFrame(this);
	sceneProfileBar_->setObjectName("SceneProfileBar");
	auto *sceneLayout = new QHBoxLayout(sceneProfileBar_);
	sceneLayout->setContentsMargins(8, 4, 5, 4);
	sceneLayout->setSpacing(6);

	sceneStatusDot_ = new QLabel(sceneProfileBar_);
	sceneStatusDot_->setFixedSize(7, 7);
	sceneLayout->addWidget(sceneStatusDot_);

	sceneScopeLabel_ = new QLabel(sceneProfileBar_);
	sceneScopeLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	sceneScopeLabel_->setStyleSheet("border: none; background: transparent; font-size: 11px;");
	sceneLayout->addWidget(sceneScopeLabel_, 1);

	sceneOverrideBtn_ = new QToolButton(sceneProfileBar_);
	sceneOverrideBtn_->setText(QString::fromUtf8(obs_module_text("Dock.SceneSeparateBtn")));
	sceneOverrideBtn_->setCheckable(true);
	sceneOverrideBtn_->setAutoRaise(false);
	sceneOverrideBtn_->setCursor(Qt::PointingHandCursor);
	connect(sceneOverrideBtn_, &QToolButton::clicked, this, &MixerDockWidget::onSceneOverrideToggled);
	sceneLayout->addWidget(sceneOverrideBtn_);

	sceneProfileBar_->setVisible(false);
	root->addWidget(sceneProfileBar_);

	// 5. Scrollable list of per-window channel cards
	scrollArea_ = new QScrollArea(this);
	scrollArea_->setWidgetResizable(true);
	scrollArea_->setFrameShape(QFrame::NoFrame);
	scrollArea_->viewport()->installEventFilter(this);

	listContainer_ = new QWidget(scrollArea_);
	listLayout_ = new QBoxLayout(QBoxLayout::TopToBottom, listContainer_);
	listLayout_->setSpacing(5);

	emptyStateLabel_ = new QLabel(QString::fromUtf8(obs_module_text("Dock.EmptyState")), listContainer_);
	emptyStateLabel_->setWordWrap(true);
	emptyStateLabel_->setAlignment(Qt::AlignCenter);
	listLayout_->addWidget(emptyStateLabel_, 1);
	listLayout_->addStretch(1);

	scrollArea_->setWidget(listContainer_);
	root->addWidget(scrollArea_, 1);

	applyListLayoutOrientation();

	// 6. Footer divider + status count + Master VU meter + live Master peak dB readout
	footerDivider_ = new QFrame(this);
	footerDivider_->setFixedHeight(1);
	root->addWidget(footerDivider_);

	auto *footer = new QHBoxLayout();
	footer->setContentsMargins(2, 1, 2, 0);
	footer->setSpacing(6);

	statusCountLabel_ = new QLabel(this);
	footer->addWidget(statusCountLabel_);

	masterIconLabel_ = new QLabel(this);
	masterIconLabel_->setFixedSize(14, 14);
	footer->addWidget(masterIconLabel_);

	masterVuMeter_ = new VuMeterWidget(Qt::Horizontal, this);
	masterVuMeter_->setThickness(8);
	footer->addWidget(masterVuMeter_, 1);

	masterDbLabel_ = new QLabel(this);
	masterDbLabel_->setFont(makeTabularFont(masterDbLabel_->font(), -1.0));
	masterDbLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	masterDbLabel_->setFixedWidth(56);
	footer->addWidget(masterDbLabel_);

	root->addLayout(footer);

	applyThemeStyles();

	// Subscribe to source registry changes (marshalled safely onto the Qt UI thread)
	QPointer<MixerDockWidget> guard(this);
	registryListenerId_ = SourceRegistry::instance().addChangeListener([guard]() {
		if (!guard) {
			return;
		}
		QMetaObject::invokeMethod(
			guard,
			[guard]() {
				if (guard) {
					guard->refreshSourceList();
				}
			},
			Qt::QueuedConnection);
	});

	refreshTimer_ = new QTimer(this);
	refreshTimer_->setInterval(33); // ~30 FPS smooth VU metering
	connect(refreshTimer_, &QTimer::timeout, this, &MixerDockWidget::onRefreshTick);

	refreshSourceList();
}

MixerDockWidget::~MixerDockWidget()
{
	if (refreshTimer_) {
		refreshTimer_->stop();
	}
	if (registryListenerId_ != 0) {
		SourceRegistry::instance().removeChangeListener(registryListenerId_);
		registryListenerId_ = 0;
	}
}

void MixerDockWidget::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	applyThemeStyles();
	refreshSourceList();
	if (refreshTimer_ && !refreshTimer_->isActive()) {
		refreshTimer_->start();
	}
}

void MixerDockWidget::hideEvent(QHideEvent *event)
{
	if (refreshTimer_ && refreshTimer_->isActive()) {
		refreshTimer_->stop();
	}
	QWidget::hideEvent(event);
}

void MixerDockWidget::changeEvent(QEvent *event)
{
	QWidget::changeEvent(event);
	if (applyingTheme_) {
		return;
	}
	if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)) {
		applyThemeStyles();
		updateSceneProfileBar();
	}
}

bool MixerDockWidget::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == scrollArea_->viewport() && event->type() == QEvent::Wheel && verticalLayout_) {
		auto *wheelEvent = static_cast<QWheelEvent *>(event);
		QScrollBar *hBar = scrollArea_->horizontalScrollBar();
		QScrollBar *vBar = scrollArea_->verticalScrollBar();
		if (hBar && vBar && hBar->maximum() > hBar->minimum() && vBar->maximum() == vBar->minimum()) {
			if (wheelEvent->angleDelta().x() == 0 && wheelEvent->angleDelta().y() != 0) {
				hBar->setValue(hBar->value() - wheelEvent->angleDelta().y() / 2);
				wheelEvent->accept();
				return true;
			}
		}
	}
	return QWidget::eventFilter(watched, event);
}

void MixerDockWidget::applyThemeStyles()
{
	if (applyingTheme_) {
		return;
	}
	applyingTheme_ = true;
	const UiColors c = resolveUiColors(palette());

	noSourceBanner_->setStyleSheet(QString("#NoSourceBanner { background-color: rgba(58, 114, 196, %1);"
					       " border: 1px solid rgba(80, 140, 230, 120); border-radius: 7px; }")
					       .arg(c.dark ? 42 : 28));

	echoWarningBanner_->setStyleSheet(QString("#EchoWarningBanner { background-color: rgba(212, 155, 36, %1);"
						  " border: 1px solid rgba(230, 175, 46, 130); border-radius: 7px; }")
						  .arg(c.dark ? 40 : 32));

	searchEdit_->setStyleSheet(QString("QLineEdit { background-color: %1; border: 1px solid %2; border-radius: 5px;"
					   " padding: 2px 6px; color: %3; }"
					   "QLineEdit:focus { border-color: %4; }")
					   .arg(rgbaCss(c.dark ? QColor(24, 27, 34, 200) : QColor(255, 255, 255, 235)),
						rgbaCss(c.controlBorder), rgbaCss(c.textPrimary), c.accentBlue.name()));

	if (searchIconAction_) {
		searchIconAction_->setIcon(makeSearchIcon(c.textMuted));
	}

	const QString toolBtnStyle =
		QString("QToolButton { background-color: %1; border: 1px solid %2; border-radius: 5px;"
			" padding: 0px 8px; color: %3; font-size: 11px; }"
			"QToolButton:hover { background-color: %4; border-color: %5; }"
			"QToolButton:disabled { opacity: 0.45; }")
			.arg(rgbaCss(c.controlBg), rgbaCss(c.controlBorder), rgbaCss(c.textPrimary),
			     rgbaCss(c.controlBgHover), rgbaCss(c.cardBorderHover));

	addWindowBtn_->setStyleSheet(toolBtnStyle);

	settingsBtn_->setStyleSheet(
		QString("QToolButton { background-color: %1; border: 1px solid %2; border-radius: 5px; padding: 0px; }"
			"QToolButton:hover { background-color: %3; border-color: %4; }"
			"QToolButton:disabled { opacity: 0.45; }")
			.arg(rgbaCss(c.controlBg), rgbaCss(c.controlBorder), rgbaCss(c.controlBgHover),
			     rgbaCss(c.cardBorderHover)));
	settingsBtn_->setIcon(makeGearIcon(c.textSecondary));

	emptyStateLabel_->setStyleSheet(
		QString("color: %1; padding: 20px 10px; background: transparent;").arg(rgbaCss(c.textSecondary)));

	footerDivider_->setStyleSheet(QString("background-color: %1; border: none;").arg(rgbaCss(c.separator)));

	statusCountLabel_->setStyleSheet(
		QString("color: %1; font-size: 11px; background: transparent;").arg(rgbaCss(c.textSecondary)));

	masterIconLabel_->setPixmap(makeSpeakerPixmap(c.textSecondary));

	lastMasterDbMode_ = -1;
	updateLayoutToggleButton();
	applyingTheme_ = false;
}

void MixerDockWidget::applyListLayoutOrientation()
{
	if (verticalLayout_) {
		listLayout_->setDirection(QBoxLayout::LeftToRight);
		listLayout_->setContentsMargins(0, 0, 0, 2);
		listLayout_->setSpacing(6);
		scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
		scrollArea_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	} else {
		listLayout_->setDirection(QBoxLayout::TopToBottom);
		listLayout_->setContentsMargins(0, 0, 2, 0);
		listLayout_->setSpacing(5);
		scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		scrollArea_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	}
}

void MixerDockWidget::updateLayoutToggleButton()
{
	if (!layoutToggleBtn_) {
		return;
	}
	const UiColors c = resolveUiColors(palette());
	layoutToggleBtn_->setChecked(verticalLayout_);
	if (verticalLayout_) {
		layoutToggleBtn_->setStyleSheet(
			QString("QToolButton { background-color: %1; border: 1px solid rgba(255,255,255,35);"
				" border-radius: 5px; padding: 0px; }"
				"QToolButton:hover { background-color: %2; }")
				.arg(c.accentBlue.name(), c.accentBlueHover.name()));
		layoutToggleBtn_->setIcon(makeSliderLayoutIcon(true, QColor(Qt::white)));
	} else {
		layoutToggleBtn_->setStyleSheet(QString("QToolButton { background-color: %1; border: 1px solid %2;"
							" border-radius: 5px; padding: 0px; }"
							"QToolButton:hover { background-color: %3; border-color: %4; }")
							.arg(rgbaCss(c.controlBg), rgbaCss(c.controlBorder),
							     rgbaCss(c.controlBgHover), rgbaCss(c.cardBorderHover)));
		layoutToggleBtn_->setIcon(makeSliderLayoutIcon(false, c.textSecondary));
	}
	layoutToggleBtn_->setToolTip(QString::fromUtf8(
		obs_module_text(verticalLayout_ ? "Dock.LayoutSwitchToHorizontal" : "Dock.LayoutSwitchToVertical")));
}

void MixerDockWidget::setVerticalLayout(bool vertical)
{
	if (verticalLayout_ == vertical) {
		updateLayoutToggleButton();
		return;
	}
	verticalLayout_ = vertical;

	QSettings uiSettings("obs-desktop-app-mixer", "DockUI");
	uiSettings.setValue("verticalLayout", verticalLayout_);

	clearChannelWidgets();
	applyListLayoutOrientation();
	updateLayoutToggleButton();
	onRefreshTick();
}

void MixerDockWidget::onToggleLayoutClicked()
{
	setVerticalLayout(!verticalLayout_);
}

void MixerDockWidget::onSceneOverrideToggled(bool checked)
{
	auto ctrl = currentController();
	if (!ctrl) {
		return;
	}
	std::string sceneKey;
	std::string sceneName;
	if (getCurrentSceneInfo(sceneKey, sceneName)) {
		ctrl->setActiveScene(sceneKey, sceneName);
	}
	ctrl->setActiveSceneOverrideEnabled(checked, queryObsTransitionDurationMs());
	updateSceneProfileBar();
	onRefreshTick();
}

void MixerDockWidget::retranslateUi()
{
	if (noSourceLabel_) {
		noSourceLabel_->setText(QString::fromUtf8(obs_module_text("Dock.NoSourceText")));
	}
	if (addSourceBtn_) {
		addSourceBtn_->setText(QString::fromUtf8(obs_module_text("Dock.AddSourceBtn")));
	}
	if (echoWarnLabel_) {
		echoWarnLabel_->setText(QString::fromUtf8(obs_module_text("Dock.EchoWarning")));
	}
	if (muteDesktopBtn_) {
		muteDesktopBtn_->setText(QString::fromUtf8(obs_module_text("Dock.MuteDesktopBtn")));
	}
	if (searchEdit_) {
		searchEdit_->setPlaceholderText(QString::fromUtf8(obs_module_text("Dock.SearchPlaceholder")));
	}
	if (addWindowBtn_) {
		addWindowBtn_->setText(QString::fromUtf8(obs_module_text("Dock.AddWindowBtn")));
		addWindowBtn_->setToolTip(QString::fromUtf8(obs_module_text("Dock.AddWindowTooltip")));
	}
	if (settingsBtn_) {
		settingsBtn_->setToolTip(QString::fromUtf8(obs_module_text("Dock.SettingsTooltip")));
	}
	if (sceneOverrideBtn_) {
		sceneOverrideBtn_->setText(QString::fromUtf8(obs_module_text("Dock.SceneSeparateBtn")));
	}
	if (emptyStateLabel_) {
		emptyStateLabel_->setText(QString::fromUtf8(obs_module_text("Dock.EmptyState")));
	}

	if (auto *dock = qobject_cast<QDockWidget *>(parentWidget())) {
		dock->setWindowTitle(QString::fromUtf8(obs_module_text("Dock.Title")));
	}

	updateLayoutToggleButton();
	updateSceneProfileBar();
	clearChannelWidgets();
	refreshSourceList();
}

void MixerDockWidget::updateSceneProfileBar()
{
	if (!sceneProfileBar_) {
		return;
	}
	auto ctrl = currentController();
	if (!ctrl) {
		sceneProfileBar_->setVisible(false);
		return;
	}

	std::string sceneKey;
	std::string sceneName;
	if (getCurrentSceneInfo(sceneKey, sceneName)) {
		ctrl->setActiveScene(sceneKey, sceneName);
	} else {
		sceneKey = ctrl->activeSceneKey();
		sceneName = ctrl->activeSceneName();
	}

	if (sceneKey.empty()) {
		sceneProfileBar_->setVisible(false);
		return;
	}

	const UiColors c = resolveUiColors(palette());
	const bool isSeparate = ctrl->isActiveSceneOverrideEnabled();
	const QString displayScene = QString::fromStdString(!sceneName.empty() ? sceneName : sceneKey);

	sceneProfileBar_->setVisible(true);
	sceneOverrideBtn_->blockSignals(true);
	sceneOverrideBtn_->setChecked(isSeparate);
	sceneOverrideBtn_->blockSignals(false);

	if (isSeparate) {
		sceneProfileBar_->setStyleSheet(
			QString("#SceneProfileBar { background-color: rgba(64, 124, 226, %1);"
				" border: 1px solid rgba(82, 142, 242, 125); border-radius: 6px; }")
				.arg(c.dark ? 36 : 24));
		sceneStatusDot_->setStyleSheet(QString("background-color: %1; border-radius: 3px; border: none;")
						       .arg(c.accentBlueHover.name()));
		sceneScopeLabel_->setText(
			QString::fromUtf8(obs_module_text("Dock.SceneScopeSeparate")).arg(displayScene));
		sceneScopeLabel_->setStyleSheet(
			QString("border: none; background: transparent; font-size: 11px; color: %1;")
				.arg(rgbaCss(c.textPrimary)));
		sceneOverrideBtn_->setStyleSheet(
			QString("QToolButton { background-color: %1; color: white; border: 1px solid rgba(255,255,255,35);"
				" border-radius: 4px; padding: 2px 8px; font-size: 11px; font-weight: bold; }"
				"QToolButton:hover { background-color: %2; }")
				.arg(c.accentBlue.name(), c.accentBlueHover.name()));
		const QString tip = QString::fromUtf8(obs_module_text("Dock.SceneSeparateTooltipOn")).arg(displayScene);
		sceneScopeLabel_->setToolTip(tip);
		sceneOverrideBtn_->setToolTip(tip);
	} else {
		sceneProfileBar_->setStyleSheet(
			QString("#SceneProfileBar { background-color: %1; border: 1px solid %2; border-radius: 6px; }")
				.arg(rgbaCss(c.controlBg), rgbaCss(c.cardBorder)));
		sceneStatusDot_->setStyleSheet(
			QString("background-color: %1; border-radius: 3px; border: none;").arg(rgbaCss(c.textMuted)));
		sceneScopeLabel_->setText(
			QString::fromUtf8(obs_module_text("Dock.SceneScopeShared")).arg(displayScene));
		sceneScopeLabel_->setStyleSheet(
			QString("border: none; background: transparent; font-size: 11px; color: %1;")
				.arg(rgbaCss(c.textSecondary)));
		sceneOverrideBtn_->setStyleSheet(
			QString("QToolButton { background-color: %1; border: 1px solid %2; border-radius: 4px;"
				" padding: 2px 8px; font-size: 11px; color: %3; }"
				"QToolButton:hover { background-color: %4; border-color: %5; }")
				.arg(rgbaCss(c.controlBg), rgbaCss(c.controlBorder), rgbaCss(c.textPrimary),
				     rgbaCss(c.controlBgHover), rgbaCss(c.cardBorderHover)));
		const QString tip =
			QString::fromUtf8(obs_module_text("Dock.SceneSeparateTooltipOff")).arg(displayScene);
		sceneScopeLabel_->setToolTip(tip);
		sceneOverrideBtn_->setToolTip(tip);
	}
}

void MixerDockWidget::updateMasterDbReadout(float masterDb, bool hasSource)
{
	if (!masterDbLabel_) {
		return;
	}
	QString text;
	int mode = 0; // 0 = silent/muted, 1 = normal, 2 = hot (-9..-2 dB), 3 = clip (>-2 dB)
	if (!hasSource || masterDb <= kMinDb + 0.5f) {
		text = QString::fromUtf8("-\xE2\x88\x9E dB");
		mode = 0;
	} else {
		text = QString("%1 dB").arg(masterDb, 0, 'f', 1);
		if (masterDb > -2.0f) {
			mode = 3;
		} else if (masterDb > -9.0f) {
			mode = 2;
		} else {
			mode = 1;
		}
	}

	if (text != lastMasterDbText_) {
		masterDbLabel_->setText(text);
		lastMasterDbText_ = text;
	}
	if (mode != lastMasterDbMode_) {
		const UiColors c = resolveUiColors(palette());
		QColor col = c.textMuted;
		if (mode == 1) {
			col = c.textSecondary;
		} else if (mode == 2) {
			col = c.dark ? QColor(245, 196, 81) : QColor(184, 121, 0);
		} else if (mode == 3) {
			col = QColor(244, 102, 102);
		}
		masterDbLabel_->setStyleSheet(QString("color: %1; background: transparent;").arg(rgbaCss(col)));
		lastMasterDbMode_ = mode;
	}
}

std::shared_ptr<MixerSourceController> MixerDockWidget::currentController() const
{
	if (selectedInstanceId_ != 0) {
		auto ctrl = SourceRegistry::instance().findById(selectedInstanceId_);
		if (ctrl && ctrl->isAlive()) {
			return ctrl;
		}
	}
	auto all = SourceRegistry::instance().listControllers();
	for (const auto &c : all) {
		if (c && c->isAlive()) {
			return c;
		}
	}
	return nullptr;
}

void MixerDockWidget::refreshSourceList()
{
	const auto controllers = SourceRegistry::instance().listControllers();

	sourceSelector_->blockSignals(true);
	sourceSelector_->clear();

	int selectedIdx = -1;
	for (size_t i = 0; i < controllers.size(); ++i) {
		const auto &ctrl = controllers[i];
		if (!ctrl || !ctrl->isAlive()) {
			continue;
		}
		QString name = QString::fromStdString(ctrl->sourceName());
		if (name.isEmpty()) {
			name = QString::fromUtf8(obs_module_text("Source.Name"));
		}
		sourceSelector_->addItem(name, QVariant::fromValue(static_cast<qulonglong>(ctrl->instanceId())));
		if (ctrl->instanceId() == selectedInstanceId_) {
			selectedIdx = sourceSelector_->count() - 1;
		}
	}

	if (selectedIdx < 0 && sourceSelector_->count() > 0) {
		selectedIdx = 0;
	}
	if (selectedIdx >= 0) {
		sourceSelector_->setCurrentIndex(selectedIdx);
		selectedInstanceId_ = sourceSelector_->itemData(selectedIdx).toULongLong();
	} else {
		selectedInstanceId_ = 0;
	}
	sourceSelector_->blockSignals(false);

	const bool hasSource = sourceSelector_->count() > 0;
	noSourceBanner_->setVisible(!hasSource);
	sourceSelector_->setVisible(sourceSelector_->count() > 1);
	addWindowBtn_->setEnabled(hasSource);
	settingsBtn_->setEnabled(hasSource);

	if (!hasSource) {
		clearChannelWidgets();
		emptyStateLabel_->setVisible(false);
		echoWarningBanner_->setVisible(false);
		sceneProfileBar_->setVisible(false);
		statusCountLabel_->setText(QString::fromUtf8(obs_module_text("Dock.StatusNoSource")));
		masterVuMeter_->setLevels(kMinDb, kMinDb, kMinDb, true);
		updateMasterDbReadout(kMinDb, false);
	} else {
		updateSceneProfileBar();
		checkDefaultDesktopAudioWarning();
		onRefreshTick();
	}
}

void MixerDockWidget::onSourceSelectionChanged(int index)
{
	if (index < 0) {
		selectedInstanceId_ = 0;
	} else {
		selectedInstanceId_ = sourceSelector_->itemData(index).toULongLong();
	}
	clearChannelWidgets();
	updateSceneProfileBar();
	onRefreshTick();
}

void MixerDockWidget::onAddSourceToSceneClicked()
{
	obs_source_t *sceneSrc = obs_frontend_get_current_scene();
	if (!sceneSrc) {
		return;
	}
	obs_scene_t *scene = obs_scene_from_source(sceneSrc);
	if (scene) {
		obs_source_t *newSrc = obs_source_create(kMixerSourceId, obs_module_text("Source.DefaultInstanceName"),
							 nullptr, nullptr);
		if (newSrc) {
			obs_scene_add(scene, newSrc);
			obs_source_release(newSrc);
		}
	}
	obs_source_release(sceneSrc);
	refreshSourceList();
}

void MixerDockWidget::onMuteDesktopAudioClicked()
{
	muteGlobalDesktopAudio();
	checkDefaultDesktopAudioWarning();
}

void MixerDockWidget::checkDefaultDesktopAudioWarning()
{
	const bool hasSource = currentController() != nullptr;
	echoWarningBanner_->setVisible(hasSource && hasUnmutedGlobalDesktopAudio());
}

void MixerDockWidget::onShowAddWindowMenu()
{
	auto ctrl = currentController();
	if (!ctrl) {
		return;
	}

	QMenu menu(this);
	auto windows = ctrl->listOpenWindows();

	// Sort alphabetically by title
	std::sort(windows.begin(), windows.end(),
		  [](const win::WindowEntry &a, const win::WindowEntry &b) { return a.title < b.title; });

	if (windows.empty()) {
		QAction *none = menu.addAction(QString::fromUtf8(obs_module_text("Dock.NoOpenWindows")));
		none->setEnabled(false);
	} else {
		std::unordered_set<uint32_t> shownPids;
		for (const auto &w : windows) {
			if (!shownPids.insert(w.pid).second) {
				continue;
			}
			QString label = QString("%1  [%2]")
						.arg(QString::fromStdString(w.title).left(52),
						     QString::fromStdString(w.exeName));
			QAction *act = menu.addAction(label);
			const uint32_t targetPid = w.pid;
			connect(act, &QAction::triggered, this, [this, targetPid]() {
				if (auto c = currentController()) {
					c->addManualWindowPid(targetPid);
				}
			});
		}
	}

	menu.exec(addWindowBtn_->mapToGlobal(QPoint(0, addWindowBtn_->height())));
}

void MixerDockWidget::onShowSettingsMenu()
{
	auto ctrl = currentController();
	if (!ctrl) {
		return;
	}

	const MixerConfig cfg = ctrl->config();
	const win::DeviceScope currentScope = ctrl->deviceScope();

	QMenu menu(this);

	QAction *autoInc = menu.addAction(QString::fromUtf8(obs_module_text("Menu.AutoIncludeNewApps")));
	autoInc->setCheckable(true);
	autoInc->setChecked(cfg.autoIncludeNewApps);
	connect(autoInc, &QAction::triggered, this, [this](bool checked) {
		if (auto c = currentController()) {
			c->setAutoIncludeNewApps(checked);
		}
	});

	QAction *limiter = menu.addAction(QString::fromUtf8(obs_module_text("Menu.SoftLimiter")));
	limiter->setCheckable(true);
	limiter->setChecked(cfg.softLimiterEnabled);
	connect(limiter, &QAction::triggered, this, [this](bool checked) {
		if (auto c = currentController()) {
			c->setSoftLimiterEnabled(checked);
		}
	});

	QAction *onlyAudible = menu.addAction(QString::fromUtf8(obs_module_text("Menu.ShowOnlyAudible")));
	onlyAudible->setCheckable(true);
	onlyAudible->setChecked(showOnlyAudible_);
	connect(onlyAudible, &QAction::triggered, this, [this](bool checked) {
		showOnlyAudible_ = checked;
		onRefreshTick();
	});

	QAction *verticalAct = menu.addAction(QString::fromUtf8(obs_module_text("Menu.VerticalLayout")));
	verticalAct->setCheckable(true);
	verticalAct->setChecked(verticalLayout_);
	connect(verticalAct, &QAction::triggered, this, [this](bool checked) { setVerticalLayout(checked); });

	std::string curSceneKey;
	std::string curSceneName;
	if (getCurrentSceneInfo(curSceneKey, curSceneName)) {
		ctrl->setActiveScene(curSceneKey, curSceneName);
	} else {
		curSceneKey = ctrl->activeSceneKey();
		curSceneName = ctrl->activeSceneName();
	}

	menu.addSeparator();

	if (!curSceneKey.empty()) {
		const QString sceneDisplay = QString::fromStdString(!curSceneName.empty() ? curSceneName : curSceneKey);
		QAction *sceneSepAct = menu.addAction(
			QString::fromUtf8(obs_module_text("Menu.SceneSeparateCurrent")).arg(sceneDisplay));
		sceneSepAct->setCheckable(true);
		sceneSepAct->setChecked(ctrl->isActiveSceneOverrideEnabled());
		connect(sceneSepAct, &QAction::triggered, this,
			[this](bool checked) { onSceneOverrideToggled(checked); });
	}

	const auto sceneOverrides = ctrl->listSceneOverrides();
	if (!sceneOverrides.empty()) {
		QMenu *overridesMenu = menu.addMenu(QString::fromUtf8(obs_module_text("Menu.SceneOverridesList"))
							    .arg(static_cast<int>(sceneOverrides.size())));
		for (const auto &entry : sceneOverrides) {
			const QString label =
				QString::fromUtf8(obs_module_text("Menu.SceneOverrideRemoveItem"))
					.arg(QString::fromStdString(!entry.sceneName.empty() ? entry.sceneName
											     : entry.sceneKey));
			QAction *rmAct = overridesMenu->addAction(label);
			const std::string targetKey = entry.sceneKey;
			connect(rmAct, &QAction::triggered, this, [this, targetKey]() {
				if (auto c = currentController()) {
					c->removeSceneOverride(targetKey, queryObsTransitionDurationMs());
					updateSceneProfileBar();
					onRefreshTick();
				}
			});
		}
	}

	menu.addSeparator();

	QMenu *scopeMenu = menu.addMenu(QString::fromUtf8(obs_module_text("Prop.DeviceScope")));
	auto *scopeGroup = new QActionGroup(scopeMenu);
	scopeGroup->setExclusive(true);

	auto addScopeOption = [&](const char *locKey, win::DeviceScope scope) {
		QAction *a = scopeMenu->addAction(QString::fromUtf8(obs_module_text(locKey)));
		a->setCheckable(true);
		a->setChecked(currentScope == scope);
		scopeGroup->addAction(a);
		connect(a, &QAction::triggered, this, [this, scope]() {
			if (auto c = currentController()) {
				c->setDeviceScope(scope);
			}
		});
	};
	addScopeOption("Prop.DeviceScope.DefaultAndComm", win::DeviceScope::DefaultAndCommunications);
	addScopeOption("Prop.DeviceScope.DefaultOnly", win::DeviceScope::DefaultOnly);
	addScopeOption("Prop.DeviceScope.AllRender", win::DeviceScope::AllRenderDevices);

	QMenu *langMenu = menu.addMenu(QString::fromUtf8(obs_module_text("Menu.Language")));
	auto *langGroup = new QActionGroup(langMenu);
	langGroup->setExclusive(true);
	const std::string curLang = getLanguageOverride();

	auto addLangOption = [&](const char *locKey, const char *code) {
		QAction *a = langMenu->addAction(QString::fromUtf8(obs_module_text(locKey)));
		a->setCheckable(true);
		a->setChecked(curLang == code);
		langGroup->addAction(a);
		const std::string langCode(code);
		connect(a, &QAction::triggered, this, [this, langCode]() {
			setLanguageOverride(langCode);
			retranslateUi();
		});
	};
	addLangOption("Menu.Language.Auto", "auto");
	addLangOption("Menu.Language.Ru", "ru-RU");
	addLangOption("Menu.Language.En", "en-US");

	menu.addSeparator();

	QAction *rescanAct = menu.addAction(QString::fromUtf8(obs_module_text("Menu.RescanWindows")));
	connect(rescanAct, &QAction::triggered, this, [this]() {
		if (auto c = currentController()) {
			c->triggerRescan();
		}
	});

	QAction *resetAct = menu.addAction(QString::fromUtf8(obs_module_text("Menu.ResetAllLevels")));
	connect(resetAct, &QAction::triggered, this, [this]() {
		if (auto c = currentController()) {
			c->resetAllLevels();
		}
	});

	menu.exec(settingsBtn_->mapToGlobal(QPoint(0, settingsBtn_->height())));
}

void MixerDockWidget::onRefreshTick()
{
	auto ctrl = currentController();
	if (!ctrl) {
		return;
	}

	// Periodically re-check global Desktop Audio mute state and current scene name (handles scene renames)
	if (++tickCounter_ % 30 == 0) {
		checkDefaultDesktopAudioWarning();
		updateSceneProfileBar();
	}

	const auto snapshots = ctrl->getChannelSnapshots();
	rebuildOrUpdateChannels(snapshots);

	int activeCount = 0;
	for (const auto &s : snapshots) {
		if (s.active) {
			++activeCount;
		}
	}

	statusCountLabel_->setText(QString::fromUtf8(obs_module_text("Dock.StatusActiveCount")).arg(activeCount));

	const float masterDb = ctrl->masterPeakDb();
	masterVuMeter_->setLevels(masterDb, masterDb, masterDb, false);
	updateMasterDbReadout(masterDb, true);
}

void MixerDockWidget::clearChannelWidgets()
{
	for (auto &[id, widget] : channelWidgets_) {
		if (widget) {
			listLayout_->removeWidget(widget);
			widget->deleteLater();
		}
	}
	channelWidgets_.clear();
	lastOrder_.clear();
}

void MixerDockWidget::rebuildOrUpdateChannels(const std::vector<ChannelSnapshot> &snapshots)
{
	const QString filter = searchEdit_->text().trimmed().toLower();

	std::vector<const ChannelSnapshot *> visible;
	visible.reserve(snapshots.size());
	for (const auto &snap : snapshots) {
		if (showOnlyAudible_ && !snap.pinned && snap.preFaderPeakDb <= -54.0f) {
			continue;
		}
		if (!filter.isEmpty()) {
			const QString disp = QString::fromStdString(snap.displayName).toLower();
			const QString exe = QString::fromStdString(snap.exeName).toLower();
			if (!disp.contains(filter) && !exe.contains(filter)) {
				continue;
			}
		}
		visible.push_back(&snap);
	}

	std::unordered_set<std::string> visibleIds;
	visibleIds.reserve(visible.size());
	std::vector<std::string> newOrder;
	newOrder.reserve(visible.size());
	for (const auto *s : visible) {
		visibleIds.insert(s->channelId);
		newOrder.push_back(s->channelId);
	}

	// Remove widgets no longer present
	for (auto it = channelWidgets_.begin(); it != channelWidgets_.end();) {
		if (visibleIds.find(it->first) == visibleIds.end()) {
			if (it->second) {
				listLayout_->removeWidget(it->second);
				it->second->deleteLater();
			}
			it = channelWidgets_.erase(it);
		} else {
			++it;
		}
	}

	const bool orderChanged = (newOrder != lastOrder_);

	// Create missing widgets & update existing ones
	const Qt::Orientation cardOrientation = verticalLayout_ ? Qt::Vertical : Qt::Horizontal;
	for (const auto *snap : visible) {
		auto it = channelWidgets_.find(snap->channelId);
		if (it == channelWidgets_.end()) {
			auto *card = new AppChannelWidget(*snap, cardOrientation, listContainer_);

			connect(card, &AppChannelWidget::gainChanged, this, [this](const QString &id, float db) {
				if (auto c = currentController()) {
					c->setChannelGainDb(id.toStdString(), db);
				}
			});
			connect(card, &AppChannelWidget::muteToggled, this, [this](const QString &id, bool muted) {
				if (auto c = currentController()) {
					c->setChannelMuted(id.toStdString(), muted);
				}
			});
			connect(card, &AppChannelWidget::soloToggled, this, [this](const QString &id, bool solo) {
				if (auto c = currentController()) {
					c->setChannelSolo(id.toStdString(), solo);
				}
			});
			connect(card, &AppChannelWidget::pinToggled, this, [this](const QString &id, bool pinned) {
				if (auto c = currentController()) {
					c->setChannelPinned(id.toStdString(), pinned);
				}
			});
			connect(card, &AppChannelWidget::removeOfflineRequested, this, [this](const QString &id) {
				if (auto c = currentController()) {
					c->removeOfflineChannel(id.toStdString());
				}
			});

			channelWidgets_.emplace(snap->channelId, card);
			// Insert before the trailing stretch
			listLayout_->insertWidget(std::max(0, listLayout_->count() - 1), card);
		} else {
			it->second->updateFromSnapshot(*snap);
		}
	}

	if (orderChanged) {
		// Reorder widgets cleanly in layout without recreating them
		int insertIdx = 1; // index 0 is emptyStateLabel_
		for (const auto &id : newOrder) {
			auto it = channelWidgets_.find(id);
			if (it != channelWidgets_.end() && it->second) {
				listLayout_->removeWidget(it->second);
				listLayout_->insertWidget(insertIdx++, it->second);
			}
		}
		lastOrder_ = std::move(newOrder);
	}

	emptyStateLabel_->setVisible(visible.empty());
	if (listLayout_->count() >= 2) {
		listLayout_->setStretch(0, 1);
		listLayout_->setStretch(listLayout_->count() - 1, visible.empty() ? 0 : 1);
	}
}

} // namespace obs_app_mixer::ui
