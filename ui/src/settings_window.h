#pragma once

#include <QWidget>
#include <array>
#include <QString>
#include <QColor>
#include <QHash>
#include <functional>
#include <map>

#include <string>
#include <vector>

#include "stud/settings.h"

class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QPlainTextEdit;
class QVBoxLayout;
class QJsonObject;
class QSlider;
class QSpinBox;
class QDoubleSpinBox;
class QToolButton;

namespace stud::ui {
class SettingsPages;

class KeyMapEditor;
class ParallaxEditor;

// What the rest of Stud hears from the Settings window.
class SettingsEvents : public QObject {
    Q_OBJECT
public:
    static SettingsEvents* instance();
Q_SIGNALS:
    // The settings as the window shows them, saved or not: for what can be previewed.
    void shown(const stud::config::StudSettings& settings);
    // The config has changed.
    void saved(const stud::config::StudSettings& settings);
};

// Loads stud-config's JSON file on construction and writes it on Save.
class SettingsWindow : public QWidget {
    Q_OBJECT

public:
    explicit SettingsWindow(QWidget* parent = nullptr);

    // Only one exists, across processes too: two windows would each save the whole
    // file and the last one would silently undo the other.
    static SettingsWindow* showSingleton(const QString& status = QString());

    // The desktop entry's Settings action starts a new stud-ui; this hands the
    // request to the running one. True when handed off and this process should exit.
    static bool handOffToRunningInstance(const QString& link = QString());
    // Ends the running Stud and its Roblox, as its tray's Exit Stud does.
    static bool askRunningInstanceToExit();

    static void listenForOpenRequests();

    // Explains why Stud opened this window, above Save.
    void setStatusMessage(const QString& text);

private:
    void showIdleStatus();

private slots:
    bool onSaveClicked();
    void onRestartClicked();
    void onImportFlagsClicked();
    void onBackgroundFpsChanged(int value);

protected:
    // Right-click resets the control under the pointer.
    bool eventFilter(QObject* watched, QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void saveWindowGeometry() const;
    void loadFromDisk();
    void installResets();
    void setBackgroundFps(int fps);
    // Shows the chosen frame generation layer's installed and newest versions, and what the button does.
    void refreshFrameGeneration();
    void lockPresentation();
    void lockUpscaler();

    QComboBox* gpuCombo_;
    QComboBox* presentationCombo_;
    QSpinBox* renderScaleSpin_;
    QComboBox* upscalerCombo_;
    // Themes.
    QComboBox* studTextureCombo_;
    QLabel* studTextureState_;
    QString studTextureFile_;
    std::array<QToolButton*, 8> studCornerButtons_{};
    std::array<QColor, 8> studCorners_{};  // invalid: the stud's own colour
    QToolButton* logoTextButton_ = nullptr;
    QCheckBox* logoWaveCheck_ = nullptr;
    QComboBox* themeModeCombo_ = nullptr;
    QToolButton* themeToneButton_ = nullptr;
    QToolButton* themeAccentButton_ = nullptr;
    QCheckBox* themeToneSystem_ = nullptr;
    QCheckBox* themeToneRainbow_ = nullptr;
    QCheckBox* themeAccentSystem_ = nullptr;
    QCheckBox* themeAccentRainbow_ = nullptr;
    QLabel* themeBackgroundState_ = nullptr;
    QComboBox* themeBackgroundFitCombo_ = nullptr;
    QSpinBox* themeRadiusSpin_ = nullptr;
    QSpinBox* themeTransparencySpin_ = nullptr;
    QCheckBox* themeBlurCheck_ = nullptr;
    QSpinBox* themeElementOpacitySpin_ = nullptr;
    QSpinBox* glowSpin_ = nullptr;
    QComboBox* themeBackgroundCombo_ = nullptr;
    QCheckBox* legacyUiCheck_ = nullptr;
    QSpinBox* themeOverlaySpin_ = nullptr;
    QCheckBox* themeSnowCheck_ = nullptr;
    std::string themeSnow_ = "default";
    QSpinBox* themeWindowRadiusSpin_ = nullptr;
    QComboBox* themeTitleBarCombo_ = nullptr;
    QComboBox* themeFontCombo_ = nullptr;
    QComboBox* themeMonoFontCombo_ = nullptr;
    QToolButton* themeTitleButtons_[3] = {};
    QColor themeTitleColours_[3];
    QSpinBox* themeTitleOpacitySpin_ = nullptr;
    QToolButton* themeTitleReset_ = nullptr;
    QSpinBox* themeShadowBlurSpin_ = nullptr;
    QSpinBox* themeShadowOpacitySpin_ = nullptr;
    QCheckBox* themeOutlinesCheck_ = nullptr;
    // What legacy leaves unapplied: dimmed while it is on.
    QList<QWidget*> themeControls_;
    QComboBox* loadingLayoutCombo_ = nullptr;
    QComboBox* loadingPositionCombo_ = nullptr;
    QComboBox* themeScrollbarCombo_ = nullptr;
    QComboBox* settingsLayoutCombo_ = nullptr;
    SettingsPages* pages_ = nullptr;
    QSpinBox* slideshowBlurSpin_ = nullptr;
    QComboBox* slideshowGradientCombo_ = nullptr;
    QSpinBox* slideshowGradientSpin_ = nullptr;
    QComboBox* welcomeLayoutCombo_ = nullptr;
    QComboBox* themeMotionCombo_ = nullptr;
    QComboBox* themeHoverCombo_ = nullptr;
    QComboBox* themeBorderCombo_ = nullptr;
    QSpinBox* themeBackgroundBlurSpin_ = nullptr;
    ParallaxEditor* themeParallax_ = nullptr;
    QSpinBox* themeParallaxSpeedSpin_ = nullptr;
    QSpinBox* themeOverlayTextureSpin_ = nullptr;
    QString themeOverlayTexture_;
    QPlainTextEdit* welcomeQuotesEdit_ = nullptr;
    QPlainTextEdit* loadingQuotesEdit_ = nullptr;
    QCheckBox* onlyOwnQuotesCheck_ = nullptr;
    QComboBox* themeProgressCombo_ = nullptr;
    QComboBox* themeTransitionCombo_ = nullptr;
    QColor themeTone_;
    QColor themeAccent_;
    QString themeBackground_;
    bool themeGrid_ = true;
    std::map<std::string, std::string> themeColours_;
    QString themeButtonTexture_;
    QString installedTheme_;
    QComboBox* sharedThemeCombo_ = nullptr;
    QPushButton* sharedThemeRemove_ = nullptr;
    QCheckBox* updateThemesCheck_ = nullptr;
    QLabel* sharedThemeStatus_ = nullptr;
    QString themeIcons_;
    QComboBox* themeGradientCombo_ = nullptr;
    struct ElementSwatch {
        QString key;
        const QColor* colour;
        QToolButton* from;
        QToolButton* reset;
    };
    std::vector<ElementSwatch> elementSwatches_;
    struct GradientSwatch {
        QString key;
        const QColor* colour;
        QCheckBox* on;
        QToolButton* from;
        QToolButton* to;
        QToolButton* reset;
    };
    std::vector<GradientSwatch> gradientSwatches_;
    std::map<std::string, bool> themeGradients_;
    QCheckBox* studGradientCheck_ = nullptr;
    QCheckBox* logoGradientCheck_ = nullptr;
    bool isGradient(const QString& key) const;
    void setGradient(const QString& key, bool on);
    void buildGradientsCard(QVBoxLayout* tab);
    std::string themePattern_ = "grid";
    QComboBox* studBlendCombo_ = nullptr;
    std::vector<QToolButton*> logoStopButtons_;
    QColor logoText_;                 // invalid: the title's own
    std::vector<QColor> logoStops_;   // invalid entries: the title's own
    QComboBox* studAnimationCombo_;
    QDoubleSpinBox* studSpeedEdit_;
    QCheckBox* studDepthCheck_;
    QSpinBox* studRadiusSpin_ = nullptr;
    QCheckBox* fastMixCheck_ = nullptr;
    // The frame generation card: "off", "mako" or "openfg", and what shows it.
    QString frameGenChoice_;      // off, or the tool when on
    QString frameGenToolChoice_;  // the tool, kept while off
    QLabel* frameGenPreview_;
    QLabel* frameGenName_;
    QLabel* frameGenAbout_ = nullptr;
    QLabel* frameGenError_;
    QWidget* frameGenBody_;
    QLabel* frameGenVersion_;
    QToolButton* frameGenTool_;
    QPushButton* frameGenUpdate_;
    QPushButton* frameGenPage_;
    QCheckBox* frameGenSwitch_;
    QCheckBox* frameGenStats_ = nullptr;
    // The presentation chosen before MAKO FG held it at VSync; empty while it does not.
    QString presentationChoice_;
    // The upscaler chosen for Vulkan, kept while OpenGL shows its only one.
    QString upscalerChoice_;
    QComboBox* rendererCombo_;
    QComboBox* titleBarCombo_;
    QComboBox* notificationsCombo_;
    QCheckBox* robloxNotificationsCheck_;
    QComboBox* displayBackendCombo_;
    QComboBox* languageCombo_;
    QCheckBox* gamemodeCheck_;
    QCheckBox* mangohudCheck_;
    QLineEdit* wrapperEdit_;
    QPlainTextEdit* environmentEdit_;
    KeyMapEditor* keyMapEditor_;
    // The launch sound and the music: the file and the button that names it.
    struct Sound {
        QString file;
        QPushButton* choose = nullptr;
        void set(const QString& to);
    };
    Sound launchSound_, music_;
    QString screenshotsFolder_;
    QPushButton* screenshotsButton_;
    void setScreenshotsFolder(const QString& folder);
    QSpinBox* soundVolumeSpin_;
    QCheckBox* trayCheck_;
    QCheckBox* playerDirectlyCheck_;
    QSlider* backgroundFpsSlider_;
    QLabel* backgroundFpsLabel_;
    QCheckBox* discordCheck_;
    QCheckBox* discordJoinCheck_;
    QCheckBox* controllersCheck_;
    QCheckBox* closeOnLeaveCheck_;
    QCheckBox* jsdelivrCheck_;
    QCheckBox* serverRegionCheck_;
    QCheckBox* historyGamesCheck_;
    QCheckBox* historyServersCheck_;
    QSpinBox* cleanerSpin_;
    void buildHistoryTab(QVBoxLayout* tab);
    void buildThemesTab(const std::vector<QVBoxLayout*>& parts);
    void buildSharedThemesCard(QVBoxLayout* tab);
    void buildSoundsCard(QVBoxLayout* tab);
    void refreshSharedThemes();
    void wearTheme(const QString& id);
    void buildColoursCard(QVBoxLayout* tab);
    void pickElement(const QString& key, const QString& name, const QColor& own, bool second);
    QString choosePicture(const QString& title);
    // Shows the Stud card's choices on its preview, and says what the texture is.
    void previewStud();
    void previewLogo();
    void previewTheme();
    // Tells SettingsEvents once the changes pause.
    void previewWelcome();
    static void announceSaved();
    QTimer* welcomeTimer_ = nullptr;
    void refreshTitleSwatches();
    void chooseBackground();
    void buildRobloxTab(QVBoxLayout* tab);
    void buildDebugTab(QVBoxLayout* tab);
    void buildStudioTab(QVBoxLayout* tab);
    QPlainTextEdit* flagsEdit_;
    QLabel* flagsWarning_;
    std::vector<std::function<void(const QJsonObject&)>> flagRefresh_;
    void buildFlagsTab(QVBoxLayout* presets_tab, QVBoxLayout* tab);
    QPushButton* restartButton_;
    // Recoloured on palette changes.
    void paintRestartIcon();

    QLabel* statusLabel_;

    // Reset actions keyed by widget, with defaults from a fresh StudSettings.
    QHash<QObject*, std::function<void()>> resets_;
};

}  // namespace stud::ui
