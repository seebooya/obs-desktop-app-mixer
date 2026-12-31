#pragma once

#include "obs/mixer-source.hpp"
#include "ui/app-channel-widget.hpp"
#include "ui/vu-meter-widget.hpp"

#include <QAction>
#include <QBoxLayout>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace obs_app_mixer::ui {

class MixerDockWidget : public QWidget {
	Q_OBJECT
public:
	explicit MixerDockWidget(QWidget *parent = nullptr);
	~MixerDockWidget() override;

	void refreshSourceList();
	void maybePromptFirstRunSetup();
	void resetKnownScenes();
	void onSceneListChanged();

protected:
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	void changeEvent(QEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
	void onRefreshTick();
	void onSourceSelectionChanged(int index);
	void onAddSourceToSceneClicked();
	void onMuteDesktopAudioClicked();
	void onShowAddWindowMenu();
	void onToggleLayoutClicked();
	void onSceneOverrideToggled(bool checked);
	void onShowSettingsMenu();

private:
	std::shared_ptr<MixerSourceController> currentController() const;
	obs_source_t *acquireOrCreateMixerSource() const;
	void addMixerSourceToCurrentScene();
	void addMixerSourceToAllScenes();
	void setVerticalLayout(bool vertical);
	void applyListLayoutOrientation();
	void applyThemeStyles();
	void updateLayoutToggleButton();
	void updateSceneProfileBar();
	void updateMasterDbReadout(float masterDb, bool hasSource);
	void retranslateUi();
	void checkDefaultDesktopAudioWarning();
	void rebuildOrUpdateChannels(const std::vector<ChannelSnapshot> &snapshots);
	void clearChannelWidgets();

	uint64_t registryListenerId_ = 0;
	uint64_t selectedInstanceId_ = 0;
	bool showOnlyAudible_ = false;
	bool verticalLayout_ = false;
	bool autoAddToNewScenes_ = false;
	bool applyingTheme_ = false;
	bool firstRunPromptChecked_ = false;
	bool knownScenesInitialized_ = false;
	std::unordered_set<std::string> knownSceneKeys_;
	int tickCounter_ = 0;
	QString lastMasterDbText_;
	int lastMasterDbMode_ = -1;

	QTimer *refreshTimer_ = nullptr;

	// Banners
	QFrame *noSourceBanner_ = nullptr;
	QLabel *noSourceLabel_ = nullptr;
	QPushButton *addSourceBtn_ = nullptr;

	QFrame *echoWarningBanner_ = nullptr;
	QLabel *echoWarnLabel_ = nullptr;
	QPushButton *muteDesktopBtn_ = nullptr;

	// Header toolbar
	QComboBox *sourceSelector_ = nullptr;
	QLineEdit *searchEdit_ = nullptr;
	QAction *searchIconAction_ = nullptr;
	QToolButton *addWindowBtn_ = nullptr;
	QToolButton *layoutToggleBtn_ = nullptr;
	QToolButton *settingsBtn_ = nullptr;

	// Active scene profile bar (shared vs per-scene override)
	QFrame *sceneProfileBar_ = nullptr;
	QLabel *sceneStatusDot_ = nullptr;
	QLabel *sceneScopeLabel_ = nullptr;
	QToolButton *sceneOverrideBtn_ = nullptr;

	// Channel list
	QScrollArea *scrollArea_ = nullptr;
	QWidget *listContainer_ = nullptr;
	QBoxLayout *listLayout_ = nullptr;
	QLabel *emptyStateLabel_ = nullptr;
	std::unordered_map<std::string, AppChannelWidget *> channelWidgets_;
	std::vector<std::string> lastOrder_;

	// Footer master strip
	QFrame *footerDivider_ = nullptr;
	QLabel *statusCountLabel_ = nullptr;
	QLabel *masterIconLabel_ = nullptr;
	VuMeterWidget *masterVuMeter_ = nullptr;
	QLabel *masterDbLabel_ = nullptr;
};

} // namespace obs_app_mixer::ui
