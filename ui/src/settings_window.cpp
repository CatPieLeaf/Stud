#include "project_links.h"
#include "key_map.h"
#include "screenshots.h"
#include "settings_pages.h"
#include "sounds.h"
#include "mono_icon.h"
#include "loading_screen.h"
#include "parallax_editor.h"
#include "settings_window.h"
#include <QSignalBlocker>
#include "grid_rows.h"
#include "chooser.h"
#include "cube.h"
#include "glow.h"
#include "logo.h"
#include "logo_view.h"
#include "cube_view.h"
#include "theme.h"
#include "theme_store.h"
#include "frame_generation.h"
#include "translations.h"

#include "update_check.h"

#include "cube_view.h"
#include "gpu_enum.h"
#include "fflags.h"
#include "desktop_entry.h"
#include "history.h"
#include "launch_uri.h"
#include "launcher_portal.h"
#include "log_export.h"
#include "diagnose.h"
#include "mac_client.h"
#include "roblox_settings.h"
#include "stud1_cleanup.h"
#include "notifications.h"
#include "flatpak_permissions.h"
#include "command_warning.h"
#include "stud/settings.h"
#include "stud/stud_paths.h"

#include <QStyle>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include "open_location.h"
#include <QGuiApplication>
#include <QScreen>
#include <QUrl>
#include <QLocalServer>
#include <QLocalSocket>
#include <QGroupBox>
#include <QMenu>
#include <QTimer>
#include <QToolButton>
#include <QColorDialog>
#include <QDoubleValidator>
#include <QFormLayout>
#include <QPointer>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QLabel>
#include <QMessageBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QInputDialog>
#include <limits>
#include <QStandardPaths>
#include <QProcess>
#include <QJsonParseError>
#include <QDirIterator>
#include <QLocale>
#include <QSpinBox>
#include <QTextBrowser>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <functional>
#include <memory>
#include <thread>
#include <QDateTime>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTreeWidget>
#include <QMouseEvent>
#include <QHeaderView>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSlider>
#include <QSaveFile>
#include <QCloseEvent>
#include <QProgressBar>
#include <QImageReader>
#include <QPushButton>
#include <QVBoxLayout>
#include <QTabBar>
#include <QListWidget>
#include <QScrollArea>
#include <QPixmap>
#include <QEvent>
#include <QPainter>
#include <QGraphicsOpacityEffect>

#include <cstdio>

#include <unistd.h>

// Defined in main.cpp.
namespace stud::ui {
void terminate_stud_session();
void kill_stud_session();
bool stud_session_is_running();
void relaunch_stud();
void deliver_link(const QString& link);
}  // namespace stud::ui

namespace stud::ui {

namespace {

// The About page's text: who made what Stud is built from, its licences and its disclaimers.
QString credits_html() {
    struct Credit {
        const char* name;
        const char* url;
        QString about;
    };
    const Credit credits[] = {
        {"Rosemary", "https://github.com/microlift/rosemary", SettingsWindow::tr("Runs the macOS client on Linux. GPL-3.0")},
        {"MAKO FG", "https://github.com/eugeniosegala/MAKO", SettingsWindow::tr("Frame generation, by Eugenio Segala. GPL-3.0-or-later, its model CC BY-NC 4.0")},
        {"OpenFG", "https://github.com/sky-is-green/openfg", SettingsWindow::tr("Frame generation, by sky-is-green. MIT")},
        {"mpv-prescalers", "https://github.com/bjin/mpv-prescalers", SettingsWindow::tr("The RAVU-Zoom upscaler. LGPL-3.0-or-later")},
        {"Snapdragon Game Super Resolution", "https://github.com/SnapdragonStudios/snapdragon-gsr",
         SettingsWindow::tr("The SGSR upscaler. BSD-3-Clause")},
        {"AMD FidelityFX Super Resolution 1", "https://github.com/GPUOpen-Effects/FidelityFX-FSR",
         SettingsWindow::tr("The sharpening after RAVU. MIT")},
        {"Komi's Manga", "https://github.com/komi-store/komi-store", SettingsWindow::tr("Inspiration for Stud's theme.")},
        {"Quadra's Grid", "https://github.com/QuadraHQ/Quadra-Legacy", SettingsWindow::tr("Inspiration for Stud's theme.")},
        {"miniz", "https://github.com/richgel999/miniz", SettingsWindow::tr("Unpacks the client. MIT")},
        {"Qt", "https://www.qt.io", SettingsWindow::tr("Stud's windows. LGPL-3.0")},
        {"Inter", "https://github.com/rsms/inter", SettingsWindow::tr("Stud's typeface. OFL-1.1")},
        {"mononoki", "https://github.com/madmalik/mononoki", SettingsWindow::tr("The title bars' typeface. OFL-1.1")},
        {"Boblox Classic", "https://www.deviantart.com/ripoof/art/Roblox-Classic-FONT-880246616",
         SettingsWindow::tr("The typeface in Stud's logo, by ripoof.")},
        {"Simple Icons", "https://simpleicons.org", SettingsWindow::tr("The GitHub and Discord logos. CC0-1.0")},
    };
    QString html = QStringLiteral("<h3>%1</h3>").arg(SettingsWindow::tr("Credits"));
    for (const Credit& credit : credits) {
        html += QStringLiteral("<p><a href=\"%1\">%2</a><br>%3</p>")
                    .arg(QLatin1String(credit.url), QLatin1String(credit.name), credit.about.toHtmlEscaped());
    }
    html += QStringLiteral("<h3>%1</h3><p>%2</p><p><a href=\"%3\">LICENSE</a> &nbsp; <a href=\"%4\">NOTICE</a></p>")
                .arg(SettingsWindow::tr("Licence"),
                     SettingsWindow::tr("Stud is free software under the GNU Affero General Public License, version 3 or later, with "
                        "one additional permission for the Roblox client it runs. It comes with no warranty.")
                         .toHtmlEscaped(),
                     QStringLiteral("https://github.com/CatPieLeaf/Stud/blob/main/LICENSE"),
                     QStringLiteral("https://github.com/CatPieLeaf/Stud/blob/main/NOTICE.md"));
    html += QStringLiteral("<h3>%1</h3><p>%2</p><p>%3</p>")
                .arg(SettingsWindow::tr("Disclaimers"),
                     SettingsWindow::tr("Stud is an independent, non-commercial project. It is not affiliated with, endorsed by or "
                        "supported by Roblox Corporation or Apple Inc.")
                         .toHtmlEscaped(),
                     SettingsWindow::tr("Roblox is a trademark of Roblox Corporation. Apple and macOS are trademarks of Apple Inc. "
                        "Other names belong to their owners.")
                         .toHtmlEscaped());
    return html;
}

// The bar under the pages: the buttons' colour, partly see-through, with a line along its top.
class Footer : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        QColor face = theme::kRaised;
        face.setAlphaF(0.6f * face.alphaF());
        theme::fill(&p, rect(), face);
        // Only along the straight part of the top edge, between the rounded corners.
        const int corner = std::min(theme::element_radius(), std::min(width(), height()) / 2);
        if (theme::outlines()) theme::line(&p, corner, 0, width() - 2 * corner, theme::kOutline);
    }
};

// A line a grid page turns into a row: the title, what it does shown under it, and a short
// button that does it.
QPushButton* action(QVBoxLayout* page, QWidget* parent, const QString& title, const QString& about,
                    const QString& verb, const QIcon& icon, QLabel** title_label = nullptr) {
    auto* line = new QHBoxLayout();
    auto* name = new QLabel(title, parent);
    auto* button = new QPushButton(verb, parent);
    button->setIcon(icon);
    button->setToolTip(about);
    line->addWidget(name);
    line->addWidget(button);
    page->addLayout(line);
    if (title_label != nullptr) *title_label = name;
    return button;
}

// The history list: a selected row is one outlined box, an expandable row's chevron looks like a
// button, and clicking anywhere on that row opens or closes it.
class HistoryTree : public QTreeWidget {
public:
    explicit HistoryTree(QWidget* parent) : QTreeWidget(parent) {
        setMouseTracking(true);
        setExpandsOnDoubleClick(false);
    }

protected:
    void drawRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QTreeWidget::drawRow(painter, option, index);
        if (selectionModel()->isSelected(index)) theme::outline(painter, option.rect, theme::kAccent);
    }

    void drawBranches(QPainter* painter, const QRect& rect, const QModelIndex& index) const override {
        if (model()->hasChildren(index)) {
            // The chevron's own square, divided from the row by a line, lit while the pointer is on it.
            const QRect box(rect.right() - indentation() + 1, rect.top(), indentation(), rect.height());
            const bool on_box = box.contains(hover_);
            if (on_box) theme::fill(painter, box, theme::kRaised);
            painter->fillRect(QRect(box.right(), box.top(), 1, box.height()), theme::kLine);
            const QPointF c = QRectF(box).center();
            const double arm = std::min(box.width(), box.height()) / 8.0;
            QPolygonF tip = isExpanded(index) ? QPolygonF({c + QPointF(-arm * 1.5, -arm * 0.75), c + QPointF(0, arm * 0.75),
                                                           c + QPointF(arm * 1.5, -arm * 0.75)})
                                              : QPolygonF({c + QPointF(-arm * 0.75, -arm * 1.5), c + QPointF(arm * 0.75, 0),
                                                           c + QPointF(-arm * 0.75, arm * 1.5)});
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(on_box ? theme::kAccent : theme::kText, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter->drawPolyline(tip);
            painter->restore();
            return;
        }
        QTreeWidget::drawBranches(painter, rect, index);
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        hover_ = event->position().toPoint();
        viewport()->update();
        QTreeWidget::mouseMoveEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        hover_ = QPoint(-1, -1);
        viewport()->update();
        QTreeWidget::leaveEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override {
        const QModelIndex at = indexAt(event->position().toPoint());
        // The chevron itself is Qt's own; anywhere else on the row toggles it here.
        const bool on_branch = at.isValid() && event->position().x() < visualRect(at.siblingAtColumn(0)).left();
        QTreeWidget::mousePressEvent(event);
        if (event->button() == Qt::LeftButton && at.isValid() && !on_branch && model()->hasChildren(at.siblingAtColumn(0))) {
            setExpanded(at.siblingAtColumn(0), !isExpanded(at.siblingAtColumn(0)));
        }
    }

private:
    QPoint hover_{-1, -1};
};

// A heading over the rows that follow it, as a group box's title looks.
QLabel* section_title(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("gridSection"));
    label->setContentsMargins(2, 10, 0, 0);
    return label;
}
void select_data(QComboBox* combo, const std::string& value) {
    const int index = combo->findData(QString::fromStdString(value));
    combo->setCurrentIndex(index >= 0 ? index : 0);
}

std::string selected_data(const QComboBox* combo) {
    return combo->currentData().toString().toStdString();
}

// A yellow warning with the `flatpak override` command that grants `missing`, shown
// while `toggle` is on. Null outside the Flatpak or with nothing missing; overrides
// apply on the next start, so this is read once.
QFrame* permission_box(QWidget* parent, QCheckBox* toggle, const QString& what,
                       QStringList (*missing_of)(const QString&)) {
    QFile info(QStringLiteral("/.flatpak-info"));
    if (!info.open(QIODevice::ReadOnly)) return nullptr;
    const QStringList missing = missing_of(QString::fromUtf8(info.readAll()));
    if (missing.isEmpty()) return nullptr;
    QFrame* box = command_warning(
        parent,
        QCoreApplication::translate("stud::ui::SettingsWindow",
                                    "%1 need a permission the Flatpak doesn't have. Run this in a terminal, "
                                    "then restart Stud:")
            .arg(what),
        flatpak_override_command(missing));
    box->setVisible(toggle->isChecked());
    QObject::connect(toggle, &QCheckBox::toggled, box, &QWidget::setVisible);
    return box;
}

}  // namespace

SettingsWindow::SettingsWindow(QWidget* parent) : QWidget(parent) {
    setWindowTitle(tr("Stud Settings"));

    // The categories down the left as outlined buttons, each page a column of Quadra's cards
    // (grid_rows.h).
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    pages_ = new SettingsPages([this] { return themeTransitionCombo_->currentData().toString(); }, this);
    layout->addWidget(pages_, 1);
    const auto add_tab = [this](const QString& title, const char* icon, const QString& about, const QString& group) {
        return pages_->add(title, mono_resource_icon(QString::fromLatin1(icon)), about, group, {}).front();
    };
    const QString of_stud = tr("Stud"), of_roblox = tr("Roblox"), of_help = tr("Help");

    // ---- General -------------------------------------------------------
    auto* general = add_tab(tr("General"), ":/icons/general.png", tr("Language, tray and notifications"), of_stud);
    general->addWidget(new QLabel(tr("Language"), this));
    languageCombo_ = new QComboBox(this);
    languageCombo_->addItem(tr("System language"), QStringLiteral("system"));
    languageCombo_->addItem(QStringLiteral("English"), QStringLiteral("en"));
    for (const QString& code : translation::languages()) {
        languageCombo_->addItem(translation::language_name(code), code);
    }
    general->addWidget(languageCombo_);
    trayCheck_ = new QCheckBox(tr("Show in system tray"), this);
    general->addWidget(trayCheck_);
    playerDirectlyCheck_ = new QCheckBox(tr("Open Roblox Player directly, without the welcome page"), this);
    general->addWidget(playerDirectlyCheck_);
    gamemodeCheck_ = new QCheckBox(tr("GameMode"), this);
    gamemodeCheck_->setToolTip(tr("Runs Roblox with Feral GameMode."));
    general->addWidget(gamemodeCheck_);
    controllersCheck_ = new QCheckBox(tr("Game controllers"), this);
    controllersCheck_->setVisible(stud::config::in_flatpak());
    general->addWidget(controllersCheck_);
    if (QFrame* box =
            permission_box(this, controllersCheck_, tr("Game controllers"), missing_controller_permissions)) {
        general->addWidget(box);
    }
    auto* cleanerRow = new QHBoxLayout();
    cleanerRow->addWidget(new QLabel(tr("Delete logs and caches older than"), this));
    cleanerSpin_ = new QSpinBox(this);
    cleanerSpin_->setRange(0, std::numeric_limits<int>::max());
    cleanerSpin_->setSpecialValueText(tr("Never"));
    cleanerSpin_->setSuffix(tr(" days"));
    cleanerRow->addWidget(cleanerSpin_);
    cleanerRow->addStretch();
    general->addLayout(cleanerRow);

    closeOnLeaveCheck_ = new QCheckBox(tr("Close Roblox when leaving a game"), this);
    general->addWidget(closeOnLeaveCheck_);
    serverRegionCheck_ = new QCheckBox(tr("Notify the server region on join"), this);
    serverRegionCheck_->setToolTip(tr("Names the country of the game server each time you join one."));
    general->addWidget(serverRegionCheck_);

    general->addWidget(new QLabel(tr("MacOS title bar")));
    titleBarCombo_ = new QComboBox(this);
    titleBarCombo_->addItem(tr("MacOS title bar only"), QStringLiteral("macos-no-menu"));
    titleBarCombo_->addItem(tr("MacOS title bar and menu bar"), QStringLiteral("macos"));
    titleBarCombo_->addItem(tr("Linux native title bar"), QStringLiteral("native"));
    general->addWidget(titleBarCombo_);

    general->addWidget(new QLabel(tr("Notifications")));
    notificationsCombo_ = new QComboBox(this);
    notificationsCombo_->addItem(tr("In Roblox when it is fullscreen"), QStringLiteral("fullscreen"));
    notificationsCombo_->addItem(tr("Always in Roblox"), QStringLiteral("always"));
    notificationsCombo_->addItem(tr("System notifications"), QStringLiteral("system"));
    notificationsCombo_->setToolTip(
        tr("Where Stud's notifications show while Roblox or Studio is open."));
    general->addWidget(notificationsCombo_);

    // Only offered on Wayland desktops that also run XWayland.
    auto* displayBackendLabel = new QLabel(tr("Display server"), this);
    general->addWidget(displayBackendLabel);
    displayBackendCombo_ = new QComboBox(this);
    displayBackendCombo_->addItem(tr("Wayland"), QStringLiteral("wayland"));
    displayBackendCombo_->addItem(tr("X11 (XWayland)"), QStringLiteral("x11"));
    general->addWidget(displayBackendCombo_);
    const bool backend_choice = !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") &&
                                !qEnvironmentVariableIsEmpty("DISPLAY");
    displayBackendLabel->setVisible(backend_choice);
    displayBackendCombo_->setVisible(backend_choice);

    general->addWidget(new QLabel(tr("Launch Roblox through"), this));
    wrapperEdit_ = new QLineEdit(this);
    wrapperEdit_->setPlaceholderText(tr("gamescope -f --"));
    wrapperEdit_->setToolTip(tr("A command Roblox starts through, such as gamescope or prime-run."));
    general->addWidget(wrapperEdit_);
    general->addWidget(new QLabel(tr("Environment variables"), this));
    environmentEdit_ = new QPlainTextEdit(this);
    environmentEdit_->setPlaceholderText(tr("NAME=value, one a line"));
    environmentEdit_->setToolTip(tr("Environment variables for Roblox, one NAME=value per line."));
    environmentEdit_->setTabChangesFocus(true);
    environmentEdit_->setMaximumHeight(environmentEdit_->fontMetrics().lineSpacing() * 5);
    general->addWidget(environmentEdit_);

    jsdelivrCheck_ = new QCheckBox(tr("Use jsDelivr mirror instead of GitHub"), this);
    jsdelivrCheck_->setToolTip(tr("Update checks use jsDelivr's mirror of GitHub first."));
    general->addWidget(jsdelivrCheck_);

    general->addStretch();

    // ---- Graphics ------------------------------------------------------
    auto* graphics = add_tab(tr("Graphics"), ":/icons/graphics.png", tr("GPU, renderer, resolution and frame generation"), of_roblox);
    graphics->addWidget(new QLabel(tr("GPU")));
    gpuCombo_ = new QComboBox(this);
    for (const auto& gpu : enumerate_gpus()) {
        gpuCombo_->addItem(QString::fromStdString(gpu.name), gpu.device_index);
        gpuCombo_->setItemData(gpuCombo_->count() - 1, gpu.vendor_id, Qt::UserRole + 1);
        gpuCombo_->setItemData(gpuCombo_->count() - 1, QString::fromStdString(gpu.uuid),
                               Qt::UserRole + 2);
    }
    if (gpuCombo_->count() == 0) {
        gpuCombo_->addItem(tr("No GPUs found"));
        gpuCombo_->setEnabled(false);
    }
    graphics->addWidget(gpuCombo_);

    graphics->addWidget(new QLabel(tr("Renderer")));
    rendererCombo_ = new QComboBox(this);
    rendererCombo_->addItem(tr("Vulkan"), QStringLiteral("vulkan"));
    rendererCombo_->addItem(tr("OpenGL"), QStringLiteral("opengl"));
    rendererCombo_->setToolTip(tr("Vulkan: the fast one. OpenGL: for GPUs without Vulkan."));
    graphics->addWidget(rendererCombo_);

    graphics->addWidget(new QLabel(tr("Presentation")));
    presentationCombo_ = new QComboBox(this);
    presentationCombo_->addItem(tr("VSync"), QStringLiteral("vsync"));
    presentationCombo_->addItem(tr("Adaptive VSync"), QStringLiteral("adaptive"));
    presentationCombo_->addItem(tr("No VSync, no tearing"), QStringLiteral("mailbox"));
    presentationCombo_->addItem(tr("No VSync"), QStringLiteral("immediate"));
    presentationCombo_->setToolTip(
        tr("How frames reach the screen. VSync is the smoothest; No VSync has the lowest latency and may tear."));
    graphics->addWidget(presentationCombo_);

    auto* scaleRow = new QHBoxLayout();
    scaleRow->addWidget(new QLabel(tr("Render resolution"), this));
    renderScaleSpin_ = new QSpinBox(this);
    renderScaleSpin_->setRange(1, 100);
    renderScaleSpin_->setSuffix(tr("%"));
    renderScaleSpin_->setToolTip(tr("The share of the window's size the game is drawn at, and the filter that scales it up."));
    scaleRow->addWidget(renderScaleSpin_);
    upscalerCombo_ = new QComboBox(this);
    upscalerCombo_->addItem(tr("RAVU-Zoom AR"), QStringLiteral("ravu-ar"));
    upscalerCombo_->addItem(tr("SGSR1 ED"), QStringLiteral("sgsr-ed"));
    upscalerCombo_->setToolTip(
        tr("RAVU-Zoom AR: sharper. SGSR1 ED: lighter."));
    scaleRow->addWidget(upscalerCombo_);
    graphics->addLayout(scaleRow);
    connect(renderScaleSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this] { lockUpscaler(); });

    // A layer someone else makes; MAKO is downloaded from its own releases, never shipped (frame_generation.h).
    // Laid out like the Customization page's cards: preview, name over state, Change, reset.
    auto* frameGenBox = new QGroupBox(tr("Frame generation"), this);
    auto* frameGenColumn = new QVBoxLayout(frameGenBox);
    auto* frameGenTop = new QHBoxLayout();
    frameGenTop->setSpacing(12);
    // Everything but the switch, dimmed with it when frame generation is off.
    frameGenBody_ = new QWidget(frameGenBox);
    auto* frameGenRow = new QHBoxLayout(frameGenBody_);
    frameGenRow->setContentsMargins(0, 0, 0, 0);
    frameGenRow->setSpacing(12);
    const int side = style()->pixelMetric(QStyle::PM_LargeIconSize);
    frameGenPreview_ = new QLabel(frameGenBody_);
    frameGenPreview_->setFixedSize(side, side);
    frameGenPreview_->setAlignment(Qt::AlignCenter);
    frameGenRow->addWidget(frameGenPreview_);
    auto* frameGenText = new QVBoxLayout();
    frameGenText->setSpacing(2);
    frameGenName_ = new QLabel(frameGenBody_);
    frameGenName_->setObjectName(QStringLiteral("gridRowHeading"));
    frameGenText->addWidget(frameGenName_);
    frameGenVersion_ = new QLabel(frameGenBody_);
    frameGenVersion_->setObjectName(QStringLiteral("gridRowSubtitle"));
    frameGenVersion_->setTextFormat(Qt::PlainText);
    frameGenVersion_->setWordWrap(true);
    frameGenText->addWidget(frameGenVersion_);
    frameGenRow->addLayout(frameGenText, 1);
    frameGenTool_ = new QToolButton(frameGenBody_);
    frameGenTool_->setPopupMode(QToolButton::InstantPopup);
    frameGenTool_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    auto* frameGenMenu = new QMenu(frameGenTool_);
    const auto choose = [this](const QString& tool) {
        frameGenToolChoice_ = tool;
        refreshFrameGeneration();
    };
    frameGenMenu->addAction(QStringLiteral("MAKO FG"), this, [choose] { choose(QStringLiteral("mako")); });
    frameGenMenu->addAction(QStringLiteral("OpenFG"), this, [choose] { choose(QStringLiteral("openfg")); });
    frameGenTool_->setMenu(frameGenMenu);
    frameGenRow->addWidget(frameGenTool_);
    frameGenUpdate_ = new QPushButton(tr("Update"), frameGenBody_);
    frameGenUpdate_->setEnabled(false);
    frameGenRow->addWidget(frameGenUpdate_);
    frameGenPage_ = github_button(frameGenBody_, false);
    frameGenPage_->disconnect();
    connect(frameGenPage_, &QPushButton::clicked, this, [this] {
        open_location(QUrl(frameGenToolChoice_ == QLatin1String("openfg")
                               ? QStringLiteral("https://github.com/sky-is-green/openfg")
                               : QStringLiteral("https://github.com/eugeniosegala/MAKO")));
    });
    frameGenPage_->setFixedWidth(frameGenUpdate_->sizeHint().height());
    frameGenRow->addWidget(frameGenPage_);
    frameGenTop->addWidget(frameGenBody_, 1);
    frameGenSwitch_ = new QCheckBox(frameGenBox);
    frameGenSwitch_->setToolTip(tr("Frame generation on or off"));
    connect(frameGenSwitch_, &QCheckBox::toggled, this, [this] { refreshFrameGeneration(); });
    connect(rendererCombo_, &QComboBox::currentIndexChanged, this, [this] {
        lockPresentation();
        lockUpscaler();
    });
    frameGenTop->addWidget(frameGenSwitch_, 0, Qt::AlignVCenter);
    frameGenColumn->addLayout(frameGenTop);

    frameGenAbout_ = new QLabel(frameGenBox);
    frameGenAbout_->setObjectName(QStringLiteral("gridRowSubtitle"));
    frameGenAbout_->setWordWrap(true);
    frameGenAbout_->setTextFormat(Qt::PlainText);
    frameGenColumn->addWidget(frameGenAbout_);
    frameGenStats_ = new QCheckBox(tr("Show statistics"), frameGenBox);
    frameGenStats_->setToolTip(tr("Real and generated frames per second, over Roblox."));
    frameGenColumn->addWidget(frameGenStats_);
    frameGenError_ = new QLabel(frameGenBox);
    frameGenError_->setWordWrap(true);
    frameGenError_->setTextFormat(Qt::PlainText);
    frameGenError_->setStyleSheet(QStringLiteral("color:#d62f2f;"));
    frameGenColumn->addWidget(frameGenError_);
    graphics->addWidget(frameGenBox);

    // Frame rate while Roblox is hidden or unfocused; one step past the top is Unlimited.
    backgroundFpsLabel_ = new QLabel(this);
    graphics->addWidget(backgroundFpsLabel_);
    backgroundFpsSlider_ = new QSlider(Qt::Horizontal, this);
    backgroundFpsSlider_->setRange(1, stud::config::kBackgroundFpsUnlimited + 1);
    backgroundFpsSlider_->setPageStep(10);
    backgroundFpsSlider_->setToolTip(
        tr("Frame rate while Roblox is not the window you are using."));
    graphics->addWidget(backgroundFpsSlider_);
    connect(backgroundFpsSlider_, &QSlider::valueChanged, this,
            &SettingsWindow::onBackgroundFpsChanged);

    mangohudCheck_ = new QCheckBox(tr("MangoHud overlay"), this);
    mangohudCheck_->setToolTip(tr("Shows MangoHud's performance overlay over Roblox."));
    graphics->addWidget(mangohudCheck_);

    graphics->addWidget(section_title(tr("Experimental"), this));
    fastMixCheck_ = new QCheckBox(tr("Fast shader blending"), this);
    fastMixCheck_->setToolTip(tr("Slightly cheaper shaders. Fog can have the wrong colour in some games. Vulkan only."));
    graphics->addWidget(fastMixCheck_);

    graphics->addStretch();

    // ---- Discord RPC ---------------------------------------------------
    auto* discord = add_tab(tr("Discord RPC"), ":/discord.png", tr("What Discord shows while you play"), of_stud);
    discordCheck_ = new QCheckBox(tr("Discord Rich Presence"), this);
    discordCheck_->setToolTip(tr("Shows the current game on Discord."));
    discord->addWidget(discordCheck_);
    discordJoinCheck_ = new QCheckBox(tr("Show a Join server button"), this);
    discord->addWidget(discordJoinCheck_);
    connect(discordCheck_, &QCheckBox::toggled, discordJoinCheck_, &QWidget::setEnabled);
    if (QFrame* box = permission_box(this, discordCheck_, tr("Discord Rich Presence"), missing_discord_permissions)) {
        discord->addWidget(box);
    }
    discord->addStretch();

    // ---- Customizations ----------------------------------------------------------

    {
        const auto parts = pages_->add(tr("Themes"), mono_resource_icon(QStringLiteral(":/icons/themes.png")), tr("Looks, colours, animations and sounds"), of_stud,
                                     {tr("Appearance"), tr("Colours"), tr("Animations"), tr("Windows"), tr("Stud"), tr("Sounds")});
        buildThemesTab(parts);
    }

    // ---- FFlags --------------------------------------------------------
    buildRobloxTab(add_tab(tr("Roblox"), ":/icons/roblox.png", tr("Keymapping, notifications and in-game settings"), of_roblox));
    buildHistoryTab(add_tab(tr("History"), ":/icons/history.png", tr("The games and servers you played"), of_roblox));
    {
        const auto parts = pages_->add(tr("FFlags"), mono_resource_icon(QStringLiteral(":/icons/fflags.png")), tr("Presets and the FFlag editor"), of_roblox, {tr("Presets"), tr("FFlag editor")});
        buildFlagsTab(parts[0], parts[1]);
    }

    buildStudioTab(add_tab(tr("Studio"), ":/icons/studio.png", tr("Roblox Studio and its FFlags"), of_roblox));
    buildDebugTab(add_tab(tr("Debug"), ":/icons/debug.png", tr("Logs, storage and the settings file"), of_help));

    // ---- About ---------------------------------------------------------
    auto* about = add_tab(tr("About"), ":/icons/about.png", tr("Version, credits and links"), of_help);
    auto* aboutColumns = new QHBoxLayout();
    auto* aboutColumn = new QVBoxLayout();
    aboutColumn->setSpacing(0);  // else it takes the columns' wide one
    // As wide as its text needs, so the credits never run into it.
    aboutColumns->addLayout(aboutColumn);
    aboutColumns->setSpacing(theme::layout_unit() * 2);
    auto* cube = new CubeView(this);
    cube->setFixedSize(128, 128);
    cube->set_glow(true);
    // Ten clicks on the cube, with an NVIDIA GPU selected.
    cube->on_tenth_click = [this] {
        if (gpuCombo_->currentData(Qt::UserRole + 1).toUInt() != kVendorNvidia) return;
        send_notification(QStringLiteral("Stud"), QString::fromLatin1(kNvidiaNote));
    };
    aboutColumn->addStretch();
    aboutColumn->addWidget(cube, 0, Qt::AlignHCenter);
    aboutColumn->addWidget(new LogoView(138, true, this), 0, Qt::AlignHCenter);
    auto* aboutText = new QLabel(
        tr("<div style='text-align:center'>"
           "<p><b>Version %1</b></p>"
           "<p>Runs Roblox's real, unmodified macOS client<br>"
           "on Linux.</p>"
           "</div>")
            .arg(QString::fromLatin1(STUD_VERSION))
            .replace(QStringLiteral("<p><b>"), QStringLiteral("<p style='margin-top:0'><b>")),
        this);
    aboutText->setTextFormat(Qt::RichText);
    aboutText->setAlignment(Qt::AlignCenter);
    // Rich text would let itself be squeezed, and then clips.
    aboutText->setMinimumWidth(aboutText->sizeHint().width());
    aboutColumn->addWidget(aboutText);
    const int buttonGap = theme::layout_unit() * 2 / 3;
    aboutColumn->addSpacing(buttonGap);
    auto* links = new QHBoxLayout();
    links->setSpacing(buttonGap);
    links->addStretch();
    links->addWidget(github_button(this));
    links->addWidget(discord_button(this));
    links->addStretch();
    aboutColumn->addLayout(links);
    aboutColumn->addSpacing(buttonGap);
    auto* changelog = new QPushButton(mono_icon("help-about", QStyle::SP_MessageBoxInformation), tr("Changelog"), this);
    connect(changelog, &QPushButton::clicked, this, [this] { show_release_notes(this); });
    aboutColumn->addWidget(changelog, 0, Qt::AlignHCenter);
    aboutColumn->addStretch();
    auto* credits = new QTextBrowser(this);
    credits->setOpenExternalLinks(true);
    credits->setHtml(credits_html());
    aboutColumns->addWidget(credits, 1);
    about->addLayout(aboutColumns, 1);


    // ---- Save, shared by every tab -------------------------------------
        auto* footer = new Footer(this);
    auto* buttonRow = new QHBoxLayout(footer);
    // Shown only while a session runs, to compare settings quickly.
    restartButton_ = new QPushButton(this);
    paintRestartIcon();
    restartButton_->setToolTip(tr("Save and restart Stud"));
    // Icon only; paintRestartIcon() falls back to a word when there is no glyph.
    if (!restartButton_->icon().isNull()) {
        restartButton_->setFixedWidth(36);
    }
    restartButton_->setVisible(stud_session_is_running());
    buttonRow->addWidget(restartButton_);
    connect(restartButton_, &QPushButton::clicked, this, &SettingsWindow::onRestartClicked);

    // Quadra's primary action: the accent button, at the end of the row.
    auto* saveButton = new QPushButton(tr("Save"), this);
    saveButton->setIcon(mono_icon("document-save", QStyle::SP_DialogSaveButton));
    buttonRow->setContentsMargins(16, 10, 16, 10);
    buttonRow->setSpacing(8);
    connect(saveButton, &QPushButton::clicked, this, &SettingsWindow::onSaveClicked);

    statusLabel_ = new QLabel(this);
    // Also announces updates, so it renders and opens links.
    statusLabel_->setTextFormat(Qt::RichText);
    statusLabel_->setTextInteractionFlags(Qt::TextBrowserInteraction);
    statusLabel_->setOpenExternalLinks(false);
    connect(statusLabel_, &QLabel::linkActivated, this, [](const QString& link) {
        if (link == UpdateCheck::releasesUrl()) {
            UpdateCheck::open();
        } else {
            open_location(QUrl(link));
        }
    });
    // The status on the left, centred on the buttons' height.
    statusLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    buttonRow->insertWidget(0, statusLabel_, 1);
    buttonRow->addWidget(saveButton);
    layout->addWidget(footer);

    connect(UpdateCheck::instance(), &UpdateCheck::updateFound, this,
            [this] { showIdleStatus(); });
    UpdateCheck::start();

    loadFromDisk();
    installResets();
    const auto arrange = [this] { pages_->arrange(theme::legacy() ? QStringLiteral("classic") : settingsLayoutCombo_->currentData().toString()); };
    arrange();
    // Once the dropdown is done with, as it moves too.
    connect(settingsLayoutCombo_, &QComboBox::currentIndexChanged, this, [this, arrange] {
        QTimer::singleShot(0, this, [this, arrange] {
            arrange();
            pages_->reveal(settingsLayoutCombo_, false);
        });
    });
    welcomeTimer_ = new QTimer(this);
    welcomeTimer_->setSingleShot(true);
    welcomeTimer_->setInterval(100);
    connect(welcomeTimer_, &QTimer::timeout, this, [this] {
        try {
            auto settings = stud::config::load_settings(stud::config::default_config_path());
            settings.theme_icons = themeIcons_.toStdString();
            settings.welcome_layout = selected_data(welcomeLayoutCombo_);
            settings.welcome_quotes = welcomeQuotesEdit_->toPlainText().toStdString();
            settings.only_own_quotes = onlyOwnQuotesCheck_->isChecked();
            settings.record_game_history = historyGamesCheck_->isChecked();
            settings.music = music_.file.toStdString();
            settings.sound_volume = soundVolumeSpin_->value();
            emit SettingsEvents::instance()->shown(settings);
        } catch (const stud::config::SettingsError&) {
        }
    });
    connect(welcomeLayoutCombo_, &QComboBox::currentIndexChanged, this, &SettingsWindow::previewWelcome);
    connect(welcomeQuotesEdit_, &QPlainTextEdit::textChanged, this, &SettingsWindow::previewWelcome);
    connect(onlyOwnQuotesCheck_, &QCheckBox::toggled, this, &SettingsWindow::previewWelcome);
    connect(historyGamesCheck_, &QCheckBox::toggled, this, &SettingsWindow::previewWelcome);
    connect(soundVolumeSpin_, &QSpinBox::valueChanged, this, &SettingsWindow::previewWelcome);
    // The tray's check usually finished before this window opened, so the signal
    // has already fired; ask for the remembered answer now.
    showIdleStatus();
}

// Right-click a control to reset it to the default of a fresh StudSettings.
void SettingsWindow::installResets() {
    const stud::config::StudSettings d;
    auto add = [this](QWidget* widget, std::function<void()> reset) {
        if (widget == nullptr) return;
        widget->installEventFilter(this);
        resets_.insert(widget, std::move(reset));
    };

    add(gpuCombo_, [this] {
        // The device Stud would pick on its own, not the first row.
        const int index = gpuCombo_->findData(default_gpu_index());
        gpuCombo_->setCurrentIndex(index >= 0 ? index : 0);
    });
    add(fastMixCheck_, [this, d] { fastMixCheck_->setChecked(d.fast_mix); });
    add(presentationCombo_, [this, d] {
        if (presentationChoice_.isEmpty()) select_data(presentationCombo_, d.presentation);
    });
    add(frameGenStats_, [this, d] { frameGenStats_->setChecked(d.frame_generation_stats); });
    add(renderScaleSpin_, [this, d] { renderScaleSpin_->setValue(d.render_scale); });
    add(upscalerCombo_, [this, d] {
        if (upscalerChoice_.isEmpty()) select_data(upscalerCombo_, d.upscaler);
        else upscalerChoice_ = QString::fromStdString(d.upscaler);
    });
    add(rendererCombo_, [this, d] { select_data(rendererCombo_, d.renderer); });
    add(titleBarCombo_, [this, d] { select_data(titleBarCombo_, d.title_bar); });
    add(notificationsCombo_, [this, d] { select_data(notificationsCombo_, d.notifications); });
    add(robloxNotificationsCheck_, [this, d] { robloxNotificationsCheck_->setChecked(d.roblox_notifications); });
    add(displayBackendCombo_, [this, d] { select_data(displayBackendCombo_, d.display_backend); });
    add(languageCombo_, [this, d] { select_data(languageCombo_, d.language); });
    add(gamemodeCheck_, [this, d] { gamemodeCheck_->setChecked(d.gamemode); });
    add(mangohudCheck_, [this, d] { mangohudCheck_->setChecked(d.mangohud); });
    add(screenshotsButton_, [this] { setScreenshotsFolder(QString()); });
    add(wrapperEdit_, [this, d] { wrapperEdit_->setText(QString::fromStdString(d.launch_wrapper)); });
    add(environmentEdit_,
        [this, d] { environmentEdit_->setPlainText(QString::fromStdString(d.environment)); });
    add(backgroundFpsSlider_, [this, d] { setBackgroundFps(d.background_fps); });
    add(discordCheck_, [this, d] { discordCheck_->setChecked(d.discord_rich_presence); });
    add(discordJoinCheck_, [this, d] { discordJoinCheck_->setChecked(d.discord_join_button); });
    add(controllersCheck_, [this, d] { controllersCheck_->setChecked(d.game_controllers); });
    add(closeOnLeaveCheck_, [this, d] { closeOnLeaveCheck_->setChecked(d.close_on_leave); });
    add(jsdelivrCheck_, [this, d] { jsdelivrCheck_->setChecked(d.use_jsdelivr); });
    add(serverRegionCheck_,
        [this, d] { serverRegionCheck_->setChecked(d.server_region_notification); });
    add(historyGamesCheck_, [this, d] { historyGamesCheck_->setChecked(d.record_game_history); });
    add(historyServersCheck_, [this, d] { historyServersCheck_->setChecked(d.record_server_history); });
    add(trayCheck_, [this, d] { trayCheck_->setChecked(d.system_tray); });
    add(playerDirectlyCheck_, [this, d] { playerDirectlyCheck_->setChecked(d.open_player_directly); });
    add(cleanerSpin_, [this, d] { cleanerSpin_->setValue(d.cleaner_days); });
}

bool SettingsWindow::eventFilter(QObject* watched, QEvent* event) {
    // ContextMenu, so keyboard-triggered menus work too.
    if (event->type() == QEvent::ContextMenu) {
        const auto reset = resets_.constFind(watched);
        if (reset != resets_.constEnd()) {
            (*reset)();
            statusLabel_->setText(tr("Reset to default. Save to keep it."));
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

namespace {

QString flags_path() { return QString::fromStdString(stud::config::default_flag_overrides_path()); }

// An empty editor means no flags; nullopt with `error` set when it isn't a JSON object.
std::optional<QJsonObject> parse_flags(const QString& text, QString* error) {
    if (text.trimmed().isEmpty()) return QJsonObject();
    QJsonParseError parse{};
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &parse);
    if (parse.error != QJsonParseError::NoError) {
        *error = QCoreApplication::translate("stud::ui::SettingsWindow", "%1 (at character %2)")
                     .arg(parse.errorString())
                     .arg(parse.offset);
        return std::nullopt;
    }
    if (!doc.isObject()) {
        *error = QCoreApplication::translate("stud::ui::SettingsWindow", "it is not a JSON object");
        return std::nullopt;
    }
    return doc.object();
}

// `imported` over `current`: a flag both have takes the imported value.
QJsonObject merged_flags(QJsonObject current, const QJsonObject& imported) {
    for (auto it = imported.begin(); it != imported.end(); ++it) current.insert(it.key(), it.value());
    return current;
}

QString format_flags(const QJsonObject& flags) {
    return flags.isEmpty() ? QString()
                           : QString::fromUtf8(QJsonDocument(flags).toJson(QJsonDocument::Indented));
}

}  // namespace

// Unlimited is stored as 0, one step past the slider's top.
void SettingsWindow::setBackgroundFps(int fps) {
    const int position =
        fps <= stud::config::kBackgroundFpsNoLimit ? stud::config::kBackgroundFpsUnlimited + 1 : fps;
    backgroundFpsSlider_->setValue(position);
    onBackgroundFpsChanged(position);
}

void SettingsWindow::onBackgroundFpsChanged(int value) {
    backgroundFpsLabel_->setText(value > stud::config::kBackgroundFpsUnlimited
                                     ? tr("Background frame rate: Unlimited")
                                     : tr("Background frame rate: %1 FPS").arg(value));
}

// The JSON editor is the single source: presets rewrite it, and it sets the presets.
void SettingsWindow::buildFlagsTab(QVBoxLayout* presets_tab, QVBoxLayout* tab) {
    flagsEdit_ = new QPlainTextEdit(this);
    flagsEdit_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    flagsEdit_->setPlaceholderText(tr("{\n    \"FIntDebugForceMSAASamples\": \"4\"\n}"));

    const auto edit_flags = [this](const std::function<void(QJsonObject&)>& change) {
        QString error;
        auto flags = parse_flags(flagsEdit_->toPlainText(), &error);
        if (!flags) {
            statusLabel_->setText(tr("Fix the flags first: %1").arg(error).toHtmlEscaped());
            return;
        }
        change(*flags);
        flagsEdit_->setPlainText(format_flags(*flags));
    };
    const auto combo = [&](const char* label, fflags::Preset preset,
                           const QList<QPair<QString, int>>& choices) {
        auto* box = new QComboBox(this);
        for (const auto& [text, value] : choices) box->addItem(text, value);
        presets_tab->addWidget(new QLabel(QString::fromLatin1(label), this));
        presets_tab->addWidget(box);
        connect(box, &QComboBox::activated, this, [box, preset, edit_flags] {
            edit_flags([&](QJsonObject& f) { fflags::set(f, preset, box->currentData().toInt()); });
        });
        flagRefresh_.push_back([box, preset](const QJsonObject& f) {
            const int index = box->findData(fflags::get(f, preset));
            box->setCurrentIndex(index >= 0 ? index : 0);
        });
    };
    const auto check_box = [&](const char* label, fflags::Preset preset) {
        auto* box = new QCheckBox(QString::fromLatin1(label), this);
        presets_tab->addWidget(box);
        connect(box, &QCheckBox::clicked, this, [box, preset, edit_flags] {
            edit_flags([&](QJsonObject& f) { fflags::set(f, preset, box->isChecked() ? 1 : 0); });
        });
        flagRefresh_.push_back([box, preset](const QJsonObject& f) {
            box->setChecked(fflags::get(f, preset) == 1);
        });
    };
    combo("Anti-aliasing (MSAA)", fflags::Preset::Msaa,
          {{"Default", -1}, {"1x", 1}, {"2x", 2}, {"4x", 4}});
    combo("Texture quality", fflags::Preset::TextureQuality,
          {{"Default", -1}, {"Lowest", 0}, {"Low", 1}, {"Medium", 2}, {"High", 3}});
    QList<QPair<QString, int>> levels{{"Default", -1}};
    for (int level = 1; level <= 21; ++level) levels.append({QString::number(level), level});
    combo("Graphics quality override", fflags::Preset::QualityLevel, levels);
    QList<QPair<QString, int>> meshes{{"Default", -1}};
    for (int level = 0; level <= 9; ++level) meshes.append({QString::number(level), level});
    combo("Mesh detail", fflags::Preset::MeshDetail, meshes);
    check_box("Disable grass", fflags::Preset::DisableGrass);
    check_box("Gray sky", fflags::Preset::GraySky);
    check_box("Pause voxelizer", fflags::Preset::PauseVoxelizer);
    check_box("Keep rendering quality with display scaling", fflags::Preset::KeepQualityWhenScaled);
    presets_tab->addStretch();

    auto* profiles = new QHBoxLayout();
    auto* profileBox = new QComboBox(this);
    profileBox->addItems(fflags::profiles());
    profileBox->setMinimumContentsLength(12);
    auto* load = new QPushButton(tr("Load"), this);
    auto* saveAs = new QPushButton(tr("Save as..."), this);
    auto* remove = new QPushButton(tr("Delete"), this);
    load->setIcon(mono_icon("document-open", QStyle::SP_DialogOpenButton));
    saveAs->setIcon(mono_icon("document-save-as", QStyle::SP_DialogSaveButton));
    remove->setIcon(mono_icon("edit-delete", QStyle::SP_TrashIcon));
    profiles->addWidget(new QLabel(tr("Profile"), this));
    profiles->addWidget(profileBox, 1);
    profiles->addWidget(load);
    profiles->addWidget(saveAs);
    profiles->addWidget(remove);
    tab->addLayout(profiles);
    connect(load, &QPushButton::clicked, this, [this, profileBox] {
        if (profileBox->currentText().isEmpty()) return;
        flagsEdit_->setPlainText(format_flags(fflags::load_profile(profileBox->currentText())));
        statusLabel_->setText(tr("Profile loaded. Save to use it."));
    });
    connect(saveAs, &QPushButton::clicked, this, [this, profileBox] {
        QString error;
        const auto flags = parse_flags(flagsEdit_->toPlainText(), &error);
        if (!flags) {
            statusLabel_->setText(tr("Fix the flags first: %1").arg(error).toHtmlEscaped());
            return;
        }
        const QString name = QInputDialog::getText(this, tr("Save FFlag profile"), tr("Name"));
        if (name.trimmed().isEmpty() || !fflags::save_profile(name.trimmed(), *flags)) return;
        profileBox->clear();
        profileBox->addItems(fflags::profiles());
        profileBox->setCurrentText(name.trimmed());
    });
    connect(remove, &QPushButton::clicked, this, [profileBox] {
        if (profileBox->currentText().isEmpty()) return;
        fflags::delete_profile(profileBox->currentText());
        profileBox->removeItem(profileBox->currentIndex());
    });

    tab->addWidget(flagsEdit_, 1);

    flagsWarning_ = new QLabel(this);
    flagsWarning_->setWordWrap(true);
    tab->addWidget(flagsWarning_);
    auto* buttons = new QHBoxLayout();
    auto* importButton = new QPushButton(tr("Import JSON..."), this);
    importButton->setIcon(mono_icon("document-import", QStyle::SP_DialogOpenButton));
    connect(importButton, &QPushButton::clicked, this, &SettingsWindow::onImportFlagsClicked);
    auto* clean = new QPushButton(tr("Clean list"), this);
    clean->setIcon(mono_icon("edit-clear", QStyle::SP_DialogDiscardButton));
    connect(clean, &QPushButton::clicked, this, [edit_flags] {
        edit_flags([](QJsonObject& f) {
            for (const QString& name : fflags::not_allowlisted(f)) f.remove(name);
        });
    });
    buttons->addWidget(importButton);
    buttons->addWidget(clean);
    buttons->addStretch();
    tab->addLayout(buttons);

    connect(flagsEdit_, &QPlainTextEdit::textChanged, this, [this] {
        QString error;
        const auto flags = parse_flags(flagsEdit_->toPlainText(), &error);
        if (!flags) {
            flagsWarning_->setText(tr("Not valid JSON: %1").arg(error).toHtmlEscaped());
            return;
        }
        for (const auto& refresh : flagRefresh_) refresh(*flags);
        const QStringList ignored = fflags::not_allowlisted(*flags);
        flagsWarning_->setText(ignored.isEmpty()
                                   ? QString()
                                   : tr("The following FFlags are not allowed by Roblox and will be ignored: %1")
                                         .arg(ignored.join(QStringLiteral(", ")))
                                         .toHtmlEscaped());
    });
}

// Roblox's in-game settings, edited in its file in the prefix. Graphics quality
// is deliberately left to Roblox.
void SettingsWindow::Sound::set(const QString& to) {
    file = to;
    choose->setText(to.isEmpty() ? tr("Choose a file") : QFileInfo(to).fileName());
}

void SettingsWindow::buildRobloxTab(QVBoxLayout* tab) {
    enum class Kind { Toggle, Fraction, Number };
    struct Row {
        const char* name;
        const char* label;
        Kind kind;
        const char* icon;
        QStyle::StandardPixmap fallback;
    };
    static const Row rows[] = {
        {"MasterVolume", "Volume", Kind::Fraction, "audio-volume-high", QStyle::SP_MediaVolume},
        {"VoiceChatVolume", "Voice chat volume", Kind::Fraction, "audio-input-microphone", QStyle::SP_MediaVolume},
        {"PartyVoiceVolume", "Party voice volume", Kind::Fraction, "system-users", QStyle::SP_MediaVolume},
        {"MouseSensitivity", "Mouse sensitivity", Kind::Number, "input-mouse", QStyle::SP_ComputerIcon},
        {"GamepadCameraSensitivity", "Gamepad camera sensitivity", Kind::Number, "input-gaming", QStyle::SP_ComputerIcon},
        {"HapticStrength", "Controller vibration", Kind::Fraction, "input-gaming", QStyle::SP_ComputerIcon},
        {"CameraYInverted", "Invert the camera", Kind::Toggle, "camera-photo", QStyle::SP_DesktopIcon},
        {"Fullscreen", "Fullscreen", Kind::Toggle, "view-fullscreen", QStyle::SP_TitleBarMaxButton},
        {"PerformanceStatsVisible", "Performance stats", Kind::Toggle, "utilities-system-monitor", QStyle::SP_FileDialogDetailedView},
        {"ReducedMotion", "Reduce motion", Kind::Toggle, "preferences-desktop-accessibility", QStyle::SP_DesktopIcon},
        {"PreferredTransparency", "Background transparency", Kind::Fraction, "preferences-desktop-theme", QStyle::SP_DesktopIcon},
    };

    robloxNotificationsCheck_ = new QCheckBox(tr("Notifications from Roblox"), this);
    robloxNotificationsCheck_->setToolTip(tr("Friends' invitations and the like, on the desktop."));
    tab->addWidget(robloxNotificationsCheck_);

    auto* keysBox = new QGroupBox(tr("Keymapping"), this);
    auto* keysRows = new QVBoxLayout(keysBox);
    keyMapEditor_ = new KeyMapEditor(keysBox);
    keyMapEditor_->setToolTip(tr("Keys and buttons that act as others in Roblox, except while typing."));
    keysRows->addWidget(keyMapEditor_);
    tab->addWidget(keysBox);

    tab->addWidget(section_title(tr("In-game settings"), this));
    auto* note = new QLabel(tr("Close Roblox before changing them."), this);
    note->setWordWrap(true);
    tab->addWidget(note);
    struct Control {
        const char* name;
        QWidget* widget;
        std::function<void(const QString&)> set;
        std::function<QString()> get;
    };
    auto controls = std::make_shared<std::vector<Control>>();
    for (const Row& row : rows) {
        Control c{row.name, nullptr, {}, {}};
        if (row.kind == Kind::Toggle) {
            auto* box = new QCheckBox(QString::fromLatin1(row.label), this);
            c.widget = box;
            c.set = [box](const QString& v) { box->setChecked(v == QLatin1String("true")); };
            c.get = [box] { return box->isChecked() ? QStringLiteral("true") : QStringLiteral("false"); };
            tab->addWidget(box);
        } else if (row.kind == Kind::Fraction) {
            // Stored as 0 to 1, shown as a percentage.
            auto* slider = new QSlider(Qt::Horizontal, this);
            slider->setRange(0, 100);
            auto* value = new QLabel(this);
            connect(slider, &QSlider::valueChanged, value,
                    [value](int v) { value->setText(tr("%1%").arg(v)); });
            c.widget = slider;
            c.set = [slider](const QString& v) { slider->setValue(qRound(v.toDouble() * 100)); };
            c.get = [slider] { return QString::number(slider->value() / 100.0); };
            // A row of its own in the page's card: the name, then the slider and its value.
            value->setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("100%")) + 8);
            value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            auto* line_row = new QHBoxLayout();
            line_row->addWidget(new QLabel(QString::fromLatin1(row.label), this));
            line_row->addWidget(slider);
            line_row->addWidget(value);
            tab->addLayout(line_row);
        } else {
            auto* spin = new QDoubleSpinBox(this);
            spin->setRange(0, std::numeric_limits<float>::max());
            spin->setDecimals(2);
            spin->setSingleStep(0.1);
            c.widget = spin;
            c.set = [spin](const QString& v) { spin->setValue(v.toDouble()); };
            c.get = [spin] { return QString::number(spin->value()); };
            tab->addWidget(new QLabel(QString::fromLatin1(row.label), this));
            tab->addWidget(spin);
        }
        c.widget->setProperty("gridIcon", mono_icon(row.icon, row.fallback));
        controls->push_back(std::move(c));
    }

    auto* status = new QLabel(this);
    status->setWordWrap(true);
    tab->addWidget(status);
    auto* buttons = new QHBoxLayout();
    auto* save = new QPushButton(tr("Save to Roblox"), this);
    save->setIcon(mono_icon("document-save", QStyle::SP_DialogSaveButton));
    auto* reload = new QPushButton(tr("Reload"), this);
    reload->setIcon(mono_icon("view-refresh", QStyle::SP_BrowserReload));
    buttons->addWidget(save);
    buttons->addWidget(reload);
    buttons->addStretch();
    tab->addLayout(buttons);
    tab->addStretch();

    // Keys missing from the file stay disabled: only what Roblox wrote is changed.
    const auto load = [controls, status, save] {
        const QString path = roblox_settings::player_file();
        QFile in(path);
        const bool found = !path.isEmpty() && in.open(QIODevice::ReadOnly);
        const QString xml = found ? QString::fromUtf8(in.readAll()) : QString();
        for (Control& c : *controls) {
            const auto value = roblox_settings::read(xml, QString::fromLatin1(c.name));
            c.widget->setEnabled(value.has_value());
            if (value) c.set(value->second);
        }
        save->setEnabled(found);
        status->setText(found ? QString() : tr("Roblox has not saved its settings yet: start it once."));
    };
    load();
    connect(reload, &QPushButton::clicked, this, load);
    connect(save, &QPushButton::clicked, this, [controls, status] {
        const QString path = roblox_settings::player_file();
        QFile in(path);
        if (path.isEmpty() || !in.open(QIODevice::ReadOnly)) {
            status->setText(tr("Roblox's settings file is gone."));
            return;
        }
        QString xml = QString::fromUtf8(in.readAll());
        in.close();
        for (const Control& c : *controls) {
            if (c.widget->isEnabled()) xml = roblox_settings::write(xml, QString::fromLatin1(c.name), c.get());
        }
        QSaveFile out(path);
        const bool saved = out.open(QIODevice::WriteOnly) && out.write(xml.toUtf8()) >= 0 && out.commit();
        status->setText(saved ? tr("Saved. Roblox uses them the next time it starts.")
                              : tr("%1 could not be written.").arg(path));
    });
}

void SettingsWindow::buildStudioTab(QVBoxLayout* tab) {
    tab->addWidget(new QLabel(tr("<b>FastFlags</b>"), this));
    auto* note = new QLabel(
        tr("Studio's FastFlags, separate from the Player's."), this);
    note->setWordWrap(true);
    tab->addWidget(note);
    auto* editor = new QPlainTextEdit(this);
    editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    editor->setPlaceholderText(tr("{\n    \"FFlagExample\": true\n}"));
    const QString path = QString::fromStdString(stud::config::default_studio_flags_path());
    {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) editor->setPlainText(QString::fromUtf8(file.readAll()));
    }
    tab->addWidget(editor, 1);
    auto* row = new QHBoxLayout();
    auto* save = new QPushButton(tr("Save Studio's flags"), this);
    save->setIcon(mono_icon("document-save", QStyle::SP_DialogSaveButton));
    auto* status = new QLabel(this);
    status->setWordWrap(true);
    row->addWidget(save);
    row->addWidget(status, 1);
    tab->addLayout(row);
    connect(save, &QPushButton::clicked, this, [editor, status, path] {
        const QByteArray text = editor->toPlainText().toUtf8();
        QString error;
        if (!parse_flags(QString::fromUtf8(text), &error)) {
            status->setText(tr("Not saved: %1.").arg(error));
            return;
        }
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly) || out.write(text) < 0 || !out.commit()) {
            status->setText(tr("Not saved: %1 could not be written.").arg(path));
            return;
        }
        status->setText(tr("Saved. Studio uses them the next time it starts."));
    });

    tab->addWidget(section_title(tr("Folders"), this));
    auto* plugins = action(tab, this, tr("Plugins folder"),
                           QString(),
                           tr("Open"), mono_icon("folder-open", QStyle::SP_DirOpenIcon));
    auto* documents = action(tab, this, tr("Documents"),
                             QString(), tr("Open"),
                             mono_icon("folder-documents", QStyle::SP_DirOpenIcon));
    const auto open = [this](const QString& relative) {
        const QString home = client::prefix_home();
        if (home.isEmpty()) {
            QMessageBox::information(this, QStringLiteral("Stud"),
                                     tr("Start Roblox or Studio once first: the folder is made then."));
            return;
        }
        const QString dir = home + QLatin1Char('/') + relative;
        QDir().mkpath(dir);
        open_location(QUrl::fromLocalFile(dir));
    };
    connect(plugins, &QPushButton::clicked, this, [open] { open(QStringLiteral("Documents/Roblox/Plugins")); });
    connect(documents, &QPushButton::clicked, this, [open] { open(QStringLiteral("Documents")); });
}

void SettingsWindow::buildDebugTab(QVBoxLayout* tab) {
    tab->addWidget(section_title(tr("Logs"), this));
    auto* exportAll = action(tab, this, tr("Export logs"),
                             QString(),
                             tr("Export"), mono_icon("document-export", QStyle::SP_DialogSaveButton));
    auto* exportLatest = action(tab, this, tr("Export the latest log"),
                                QString(), tr("Export"),
                                mono_icon("text-x-generic", QStyle::SP_FileIcon));
    auto* openLogs = action(tab, this, tr("Logs folder"), QString(), tr("Open"),
                            mono_icon("folder-open", QStyle::SP_DirOpenIcon));
    auto* copyInfo = action(tab, this, tr("System info"),
                            QString(),
                            tr("Copy"), mono_icon("edit-copy", QStyle::SP_FileDialogDetailedView));

    tab->addWidget(section_title(tr("Storage"), this));
    auto* storageNote = new QLabel(tr("Settings, FastFlags and logs will not be erased."), this);
    storageNote->setWordWrap(true);
    tab->addWidget(storageNote);
    QLabel* cacheTitle = nullptr;
    QLabel* dataTitle = nullptr;
    auto* clearCache = action(tab, this, tr("Stud's cache"),
                              QString(),
                              tr("Clear"), mono_icon("edit-clear", QStyle::SP_DialogResetButton), &cacheTitle);
    auto* clearData = action(tab, this, tr("Stud's data"),
                             QString(),
                             tr("Clear"), mono_icon("edit-delete", QStyle::SP_TrashIcon), &dataTitle);
    auto* repairRoblox = action(tab, this, tr("Repair Roblox"),
                                QString(),
                                tr("Repair"), mono_icon("tools-wizard", QStyle::SP_BrowserReload));
    auto* resetPrefix = action(tab, this, tr("macOS environment"),
                               QString(),
                               tr("Reset"), mono_icon("view-refresh", QStyle::SP_BrowserReload));
    auto* openData = action(tab, this, tr("Data folder"),
                            QString(), tr("Open"),
                            mono_icon("folder-open", QStyle::SP_DirOpenIcon));

    tab->addWidget(section_title(tr("Settings"), this));
    auto* exportSettings = action(tab, this, tr("Export settings"), QString(), tr("Export"),
                                  mono_icon("document-export", QStyle::SP_DialogSaveButton));
    auto* importSettings = action(tab, this, tr("Import settings"), QString(), tr("Import"),
                                  mono_icon("document-import", QStyle::SP_DialogOpenButton));
    auto* resetAll = action(tab, this, tr("Reset all settings"),
                            QString(),
                            tr("Reset"), mono_icon("edit-undo", QStyle::SP_DialogResetButton));

    auto* status = new QLabel(this);
    status->setWordWrap(true);
    tab->addWidget(status);
    tab->addStretch();

    const QString cache = QString::fromStdString(stud::paths::cache_dir());
    const QString data = QString::fromStdString(stud::paths::data_dir());
    const auto label_sizes = [cacheTitle, dataTitle, cache, data] {
        QPointer<QLabel> cache_label = cacheTitle;
        QPointer<QLabel> data_label = dataTitle;
        std::thread([cache_label, data_label, cache, data] {
            const qint64 cache_bytes = disk_size(cache);
            const qint64 data_bytes = disk_size(data);
            QMetaObject::invokeMethod(qApp, [cache_label, data_label, cache_bytes, data_bytes] {
                const QLocale here;
                if (cache_label) cache_label->setText(tr("Stud's cache (%1)").arg(here.formattedDataSize(cache_bytes)));
                if (data_label) data_label->setText(tr("Stud's data (%1)").arg(here.formattedDataSize(data_bytes)));
            });
        }).detach();
    };
    label_sizes();

    connect(exportAll, &QPushButton::clicked, this, [this, status] {
        const QString saved = export_all_logs(this);
        if (!saved.isEmpty()) status->setText(saved);
    });
    connect(exportLatest, &QPushButton::clicked, this, [this, status] {
        const QString saved = export_latest_log(this);
        if (!saved.isEmpty()) status->setText(saved);
    });
    connect(openLogs, &QPushButton::clicked, this, [] {
        const QString dir = QString::fromStdString(stud::paths::log_dir());
        QDir().mkpath(dir);
        open_location(QUrl::fromLocalFile(dir));
    });
    connect(openData, &QPushButton::clicked, this, [] {
        const QString dir = QString::fromStdString(stud::paths::data_dir());
        QDir().mkpath(dir);
        open_location(QUrl::fromLocalFile(dir));
    });
    connect(copyInfo, &QPushButton::clicked, this, [status] {
        QGuiApplication::clipboard()->setText(QString::fromStdString(diagnostics_text()));
        status->setText(tr("System info copied."));
    });
    // The saved settings and both FFlag lists, in one file.
    connect(exportSettings, &QPushButton::clicked, this, [this, status] {
        const QString path = QFileDialog::getSaveFileName(this, tr("Export settings"),
                                                          QDir::homePath() + QStringLiteral("/stud-settings.json"),
                                                          tr("JSON files (*.json)"));
        if (path.isEmpty()) return;
        try {
            const QByteArray text = QByteArray::fromStdString(stud::config::export_settings(
                stud::config::default_config_path(), stud::config::default_flag_overrides_path(),
                stud::config::default_studio_flags_path()));
            QSaveFile out(path);
            if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size() || !out.commit()) {
                status->setText(tr("Could not write %1.").arg(path).toHtmlEscaped());
                return;
            }
            status->setText(tr("Saved settings and FFlags exported to %1.").arg(path).toHtmlEscaped());
        } catch (const stud::config::SettingsError& e) {
            status->setText(tr("Nothing was exported: %1").arg(QString::fromUtf8(e.what())).toHtmlEscaped());
        }
    });
    // Checked whole before anything is replaced, then shown and applied as if just saved.
    connect(importSettings, &QPushButton::clicked, this, [this, status] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Import settings"), QDir::homePath(),
                                                          tr("JSON files (*.json);;All files (*)"));
        if (path.isEmpty()) return;
        QFile in(path);
        if (!in.open(QIODevice::ReadOnly)) {
            status->setText(tr("Could not read %1.").arg(path).toHtmlEscaped());
            return;
        }
        const std::string text = in.readAll().toStdString();
        if (QMessageBox::question(this, tr("Import settings"),
                                  tr("Replace the settings and FFlags with the ones in %1?").arg(QFileInfo(path).fileName())) !=
            QMessageBox::Yes) {
            return;
        }
        try {
            // What runs at launch is taken only once it has been shown: a shared export
            // could otherwise start any program with the next game.
            const auto launch = stud::config::launch_settings_in(text);
            stud::config::StudSettings current;
            try {
                current = stud::config::load_settings(stud::config::default_config_path());
            } catch (const stud::config::SettingsError&) {
            }
            QStringList changes;
            if (launch.wrapper != current.launch_wrapper && !launch.wrapper.empty()) {
                changes << tr("Launch wrapper: %1").arg(QString::fromStdString(launch.wrapper));
            }
            if (launch.environment != current.environment && !launch.environment.empty()) {
                changes << tr("Environment variables:\n%1").arg(QString::fromStdString(launch.environment));
            }
            bool take_launch = false;
            if (!changes.isEmpty()) {
                QMessageBox ask(QMessageBox::Warning, tr("Import settings"),
                                tr("This file also sets what runs when Roblox starts. Only take it if you "
                                   "trust where the file came from."),
                                QMessageBox::Yes | QMessageBox::No, this);
                ask.setInformativeText(changes.join(QStringLiteral("\n\n")) + QStringLiteral("\n\n") +
                                       tr("Take these too?"));
                ask.setTextInteractionFlags(Qt::TextSelectableByMouse);
                ask.setDefaultButton(QMessageBox::No);
                take_launch = ask.exec() == QMessageBox::Yes;
            }
            stud::config::import_settings(text, stud::config::default_config_path(),
                                          stud::config::default_flag_overrides_path(),
                                          stud::config::default_studio_flags_path(), take_launch);
            loadFromDisk();
            const auto settings = stud::config::load_settings(stud::config::default_config_path());
            theme::apply(theme::look_of(settings));
            set_cube_look(cube_look(settings));
            set_logo_look(logo_look(settings));
            announceSaved();
            status->setText(tr("Settings imported. A new language applies after a restart."));
        } catch (const stud::config::SettingsError& e) {
            status->setText(tr("Nothing was imported: %1").arg(QString::fromUtf8(e.what())).toHtmlEscaped());
        }
    });
    connect(resetAll, &QPushButton::clicked, this, [this, status] {
        for (const auto& reset : resets_) reset();
        status->setText(tr("Every setting is back to its default. Save to keep them."));
    });
    // Refused while Roblox runs: its client, prefix and web views are in use.
    const auto refuse_while_running = [this] {
        if (!stud_session_is_running()) return false;
        QMessageBox::information(this, QStringLiteral("Stud"),
                                 tr("Close Roblox first: Stud is using these files while it runs."));
        return true;
    };
    connect(clearCache, &QPushButton::clicked, this, [status, cache, label_sizes, refuse_while_running] {
        if (refuse_while_running()) return;
        const bool cleared = QDir(cache).removeRecursively();
        label_sizes();
        status->setText(cleared ? tr("Stud's cache is cleared.")
                                : tr("Some of Stud's cache could not be removed."));
    });
    connect(clearData, &QPushButton::clicked, this, [this, status, data, label_sizes, refuse_while_running] {
        if (refuse_while_running()) return;
        if (QMessageBox::question(
                this, tr("Clear Stud's data"),
                tr("Remove the Roblox client and Studio, the macOS environment, the Roblox login "
                   "and the game history?\n\nThe next launch downloads and sets up everything "
                   "again, and you sign in to Roblox again. Settings, FastFlags and logs are kept.")) != QMessageBox::Yes) {
            return;
        }
        const bool cleared = QDir(data).removeRecursively();
        label_sizes();
        status->setText(cleared ? tr("Stud's data is cleared.")
                                : tr("Some of Stud's data could not be removed."));
    });
    connect(repairRoblox, &QPushButton::clicked, this, [this, status, label_sizes, refuse_while_running] {
        if (refuse_while_running()) return;
        if (QMessageBox::question(this, tr("Repair Roblox"),
                                  tr("Remove the installed Roblox and Studio? The next launch "
                                     "downloads them again. The Roblox login stays.")) !=
            QMessageBox::Yes) {
            return;
        }
        bool cleared = true;
        for (const auto product : {client::Product::Player, client::Product::Studio}) {
            cleared = QDir(client::clients_dir(product)).removeRecursively() && cleared;
        }
        label_sizes();
        status->setText(cleared ? tr("Roblox will be downloaded again at the next launch.")
                                : tr("Some of Roblox could not be removed."));
    });
    connect(resetPrefix, &QPushButton::clicked, this, [this, status, label_sizes, refuse_while_running] {
        if (refuse_while_running()) return;
        if (QMessageBox::question(
                this, tr("Reset the macOS environment"),
                tr("Remove the macOS environment Roblox runs in? The next launch sets it up "
                   "again. You sign in to Roblox again, and Roblox's settings (volume, "
                   "sensitivity and the like) go back to its defaults.")) != QMessageBox::Yes) {
            return;
        }
        const bool cleared = QDir(client::prefix_dir()).removeRecursively();
        label_sizes();
        status->setText(cleared ? tr("The macOS environment will be set up again at the next launch.")
                                : tr("Some of the macOS environment could not be removed."));
    });
}

void SettingsWindow::buildHistoryTab(QVBoxLayout* tab) {
    historyGamesCheck_ = new QCheckBox(tr("Track games"), this);
    historyGamesCheck_->setToolTip(tr("Keeps each game you play, with the time played."));
    historyServersCheck_ = new QCheckBox(tr("Track servers"), this);
    historyServersCheck_->setToolTip(
        tr("Keeps each server you join and where it is (from ipwho.is), so you can rejoin it."));
    connect(historyGamesCheck_, &QCheckBox::toggled, historyServersCheck_, &QWidget::setEnabled);
    tab->addWidget(historyGamesCheck_);
    tab->addWidget(historyServersCheck_);

    auto* total = new QLabel(this);
    tab->addWidget(total);
    auto* list = new HistoryTree(this);
    list->setColumnCount(3);
    list->setHeaderLabels({"Game", "Played", "Last played"});
    list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tab->addWidget(list, 1);
    const QString when = QStringLiteral("yyyy-MM-dd hh:mm");
    const auto refresh = [list, total, when] {
        list->clear();
        qint64 played = 0;
        for (const history::Entry& e : history::load()) {
            played += e.seconds_played;
            auto* item = new QTreeWidgetItem(list);
            const QString game = e.name.isEmpty() ? tr("Place %1").arg(e.place) : e.name;
            item->setText(0, e.subplace.isEmpty() ? game : QStringLiteral("%1 (%2)").arg(game, e.subplace));
            item->setText(1, history::duration(e.seconds_played));
            item->setText(2, QDateTime::fromSecsSinceEpoch(e.last_played).toString(when));
            item->setData(0, Qt::UserRole, e.place);
            item->setData(0, Qt::UserRole + 1, e.icon);
            for (const history::Server& s : e.servers) {
                auto* server = new QTreeWidgetItem(item);
                const QString flag = history::flag_of_location(s.location);
                server->setText(0, s.location.isEmpty() ? tr("Server %1").arg(s.job.left(8))
                                   : flag.isEmpty()     ? s.location
                                                        : flag + QLatin1Char(' ') + s.location);
                server->setToolTip(0, s.job);
                server->setText(1, history::duration(s.seconds));
                server->setText(2, QDateTime::fromSecsSinceEpoch(s.joined).toString(when));
                server->setData(0, Qt::UserRole, e.place);
                server->setData(0, Qt::UserRole + 2, s.job);
            }
        }
        total->setText(tr("Time played in all: %1").arg(history::duration(played)));
    };
    refresh();

    auto* buttons = new QHBoxLayout();
    auto* join = new QPushButton(tr("Join"), this);
    auto* shortcut = new QPushButton(tr("Create shortcut"), this);
    join->setIcon(mono_icon("media-playback-start", QStyle::SP_MediaPlay));
    shortcut->setIcon(mono_icon("list-add", QStyle::SP_FileDialogNewFolder));
    shortcut->setToolTip(tr("Adds the game to the application menu; it opens straight into the game."));
    auto* reload = new QPushButton(tr("Refresh"), this);
    reload->setIcon(mono_icon("view-refresh", QStyle::SP_BrowserReload));
    auto* forget = new QPushButton(tr("Clear history"), this);
    forget->setIcon(mono_icon("edit-clear-history", QStyle::SP_DialogDiscardButton));
    forget->setToolTip(tr("Forgets every game and server here, and the time played."));
    buttons->addWidget(join);
    buttons->addWidget(shortcut);
    buttons->addStretch();
    buttons->addWidget(forget);
    buttons->addWidget(reload);
    tab->addLayout(buttons);

    auto* paste_row = new QHBoxLayout();
    auto* pasted = new QLineEdit(this);
    pasted->setPlaceholderText(tr("Game link, share link or place ID"));
    pasted->setClearButtonEnabled(true);
    auto* join_pasted = new QPushButton(tr("Join"), this);
    join_pasted->setIcon(mono_icon("media-playback-start", QStyle::SP_MediaPlay));
    join_pasted->setEnabled(false);
    paste_row->addWidget(pasted, 1);
    paste_row->addWidget(join_pasted);
    tab->addLayout(paste_row);
    const auto pasted_link = [pasted] {
        return QString::fromStdString(stud::ui::join_link(pasted->text().toStdString()));
    };
    connect(pasted, &QLineEdit::textChanged, this,
            [join_pasted, pasted_link] { join_pasted->setEnabled(!pasted_link().isEmpty()); });
    const auto join_link = [pasted_link] {
        const QString link = pasted_link();
        if (!link.isEmpty()) QProcess::startDetached(launcher_command(), {link});
    };
    connect(join_pasted, &QPushButton::clicked, this, join_link);
    connect(pasted, &QLineEdit::returnPressed, this, join_link);
    connect(reload, &QPushButton::clicked, this, refresh);
    connect(forget, &QPushButton::clicked, this, [this, refresh] {
        if (QMessageBox::question(this, tr("Clear history"),
                                  tr("Forget every game and server, and the time played?")) !=
            QMessageBox::Yes) {
            return;
        }
        history::clear();
        refresh();
    });
    const auto update_join = [list, join] {
        const QTreeWidgetItem* item = list->currentItem();
        const bool server = item != nullptr && item->parent() != nullptr;
        join->setText(server ? tr("Rejoin server") : tr("Join"));
    };
    connect(list, &QTreeWidget::currentItemChanged, this, update_join);
    connect(join, &QPushButton::clicked, this, [list] {
        if (list->currentItem() == nullptr) return;
        const QString place = list->currentItem()->data(0, Qt::UserRole).toString();
        const QString job = list->currentItem()->data(0, Qt::UserRole + 2).toString();
        QString link = QStringLiteral("roblox://experiences/start?placeId=%1").arg(place);
        if (!job.isEmpty()) link += QStringLiteral("&gameInstanceId=%1").arg(job);
        QProcess::startDetached(launcher_command(), {link});
    });
    connect(shortcut, &QPushButton::clicked, this, [this, list] {
        if (list->currentItem() == nullptr) return;
        if (list->currentItem()->parent() != nullptr) list->setCurrentItem(list->currentItem()->parent());
        const QString place = list->currentItem()->data(0, Qt::UserRole).toString();
        const QString name = list->currentItem()->text(0);
        const QString icon_url = list->currentItem()->data(0, Qt::UserRole + 1).toString();
        // Flatpak can't write the desktop's menu, so the portal adds the launcher
        // after the user confirms.
        if (stud::config::in_flatpak()) {
            QPointer<QLabel> status = statusLabel_;
            const auto ask = [status, place, name](const QByteArray& image_file) {
                QByteArray png = launcher_portal::icon_png(image_file);
                if (png.isEmpty()) {
                    QFile logo(QStringLiteral(":/stud-logo-color.png"));
                    if (logo.open(QIODevice::ReadOnly)) png = launcher_portal::icon_png(logo.readAll());
                }
                launcher_portal::install(
                    QStringLiteral("game%1").arg(place), name,
                    QStringLiteral("stud \"roblox://experiences/start?placeId=%1\"").arg(place), png,
                    [status](bool added, const QString& what) {
                        if (status.isNull() || (!added && what.isEmpty())) return;
                        status->setText((added ? tr("Added %1 to the application menu.").arg(what)
                                               : tr("Could not add the shortcut: %1").arg(what))
                                            .toHtmlEscaped());
                    });
            };
            if (icon_url.isEmpty()) {
                ask({});
                return;
            }
            // The portal shows the game's icon while asking.
            auto* net = new QNetworkAccessManager(this);
            QNetworkRequest request{QUrl(icon_url)};
            request.setTransferTimeout(10000);
            QNetworkReply* reply = net->get(request);
            connect(reply, &QNetworkReply::finished, this, [reply, net, ask] {
                ask(reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray());
                reply->deleteLater();
                net->deleteLater();
            });
            return;
        }
        const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        const QString icon = QString::fromStdString(stud::paths::data_dir()) +
                             QStringLiteral("/icons/%1.png").arg(place);
        const QString entry = data + QStringLiteral("/applications/stud-game-%1.desktop").arg(place);
        QDir().mkpath(QFileInfo(icon).absolutePath());
        QDir().mkpath(QFileInfo(entry).absolutePath());
        QString clean_name = name;
        clean_name.replace(QLatin1Char('\n'), QLatin1Char(' '));
        QFile file(entry);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            statusLabel_->setText(tr("Could not write %1.").arg(entry).toHtmlEscaped());
            return;
        }
        file.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nComment=Play %1 with Stud\n"
                                  "Exec=%2 \"roblox://experiences/start?placeId=%3\"\nIcon=%4\n"
                                  "Categories=Game;\nTerminal=false\n")
                       .arg(clean_name, desktop_exec_quote(launcher_command()), place, icon)
                       .toUtf8());
        file.close();
        statusLabel_->setText(tr("Added %1 to the application menu.").arg(clean_name).toHtmlEscaped());
        if (!icon_url.isEmpty() && !QFileInfo::exists(icon)) {
            auto* net = new QNetworkAccessManager(this);
            QNetworkReply* reply = net->get(QNetworkRequest(QUrl(icon_url)));
            connect(reply, &QNetworkReply::finished, this, [reply, net, icon] {
                if (reply->error() == QNetworkReply::NoError) {
                    QFile out(icon);
                    if (out.open(QIODevice::WriteOnly)) out.write(reply->readAll());
                }
                reply->deleteLater();
                net->deleteLater();
            });
        }
    });
}

// Imports another bootstrapper's Modifications and FastFlags.
void SettingsWindow::onImportFlagsClicked() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Import FFlags"), QString(),
                                                      tr("JSON files (*.json);;All files (*)"));
    if (path.isEmpty()) return;
    QFile file(path);
    QString error;
    if (!file.open(QIODevice::ReadOnly)) {
        statusLabel_->setText(tr("Could not read %1.").arg(path).toHtmlEscaped());
        return;
    }
    const auto imported = parse_flags(QString::fromUtf8(file.readAll()), &error);
    if (!imported) {
        statusLabel_->setText(tr("%1 is not usable: %2").arg(path, error).toHtmlEscaped());
        return;
    }
    const auto current = parse_flags(flagsEdit_->toPlainText(), &error);
    if (!current) {
        statusLabel_->setText(
            tr("Fix the flags above before importing: %1").arg(error).toHtmlEscaped());
        return;
    }
    flagsEdit_->setPlainText(format_flags(merged_flags(*current, *imported)));
    statusLabel_->setText(tr("Imported %1 flag(s). Save to keep them.").arg(imported->size()));
}

void SettingsWindow::loadFromDisk() {
    {
        QFile file(flags_path());
        flagsEdit_->setPlainText(file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll())
                                                                 : QString());
    }
    stud::config::StudSettings settings;
    try {
        settings = stud::config::load_settings(stud::config::default_config_path());
    } catch (const stud::config::SettingsError& e) {
        statusLabel_->setText(tr("Failed to load settings: %1").arg(e.what()));
        return;
    }

    int index = gpuCombo_->findData(chosen_gpu_index(settings.gpu));
    if (index >= 0) {
        gpuCombo_->setCurrentIndex(index);
    }
    presentationChoice_.clear();
    select_data(presentationCombo_, settings.presentation);
    // After the spin box: its change locks the upscaler for the renderer still shown, keeping the old choice.
    renderScaleSpin_->setValue(settings.render_scale);
    upscalerChoice_.clear();
    select_data(upscalerCombo_, settings.upscaler);
    frameGenToolChoice_ = QString::fromStdString(settings.frame_generation_tool);
    frameGenStats_->setChecked(settings.frame_generation_stats);
    {
        const QSignalBlocker quiet(frameGenSwitch_);
        frameGenSwitch_->setChecked(settings.frame_generation != "off");
    }
    select_data(studTextureCombo_, settings.stud_texture);
    select_data(studBlendCombo_, settings.stud_blend);
    select_data(themeModeCombo_, settings.theme_mode);
    themeTone_ = QColor(QString::fromStdString(settings.theme_tone));
    themeAccent_ = QColor(QString::fromStdString(settings.theme_accent));
    for (const auto& [system, rainbow, from] :
         {std::tuple{themeToneSystem_, themeToneRainbow_, settings.theme_tone_source},
          std::tuple{themeAccentSystem_, themeAccentRainbow_, settings.theme_accent_source}}) {
        const QSignalBlocker quiet_system(system), quiet_rainbow(rainbow);
        system->setChecked(from == "system");
        rainbow->setChecked(from == "rainbow");
    }
    themeBackground_ = QString::fromStdString(settings.theme_background);
    themeGrid_ = settings.theme_grid;
    themeColours_ = settings.theme_colours;
    themeGradients_ = settings.theme_gradients;
    themeGradientCombo_->setCurrentIndex(std::max(0, themeGradientCombo_->findData(settings.theme_gradient_direction)));
    {
        const QSignalBlocker quiet_stud(studGradientCheck_), quiet_logo(logoGradientCheck_);
        studGradientCheck_->setChecked(isGradient(QStringLiteral("stud")));
        logoGradientCheck_->setChecked(isGradient(QStringLiteral("title")));
    }
    themeButtonTexture_ = QString::fromStdString(settings.theme_button_texture);
    installedTheme_ = QString::fromStdString(settings.installed_theme);
    updateThemesCheck_->setChecked(settings.update_themes);
    refreshSharedThemes();
    themeIcons_ = QString::fromStdString(settings.theme_icons);
    for (const auto& [key, value] : themeColours_) {
        const theme::Paint paint = theme::parse_paint(QString::fromStdString(value));
        if (paint.stops.size() > 1) themeGradientCombo_->setCurrentIndex(std::max(0, themeGradientCombo_->findData(paint.degrees)));
    }
    themePattern_ = settings.theme_pattern;
    select_data(themeBackgroundCombo_, !themeBackground_.isEmpty() ? "picture" : themeGrid_ ? themePattern_ : "none");
    select_data(themeBackgroundFitCombo_, settings.theme_background_fit);
    select_data(themeTitleBarCombo_, settings.theme_title_bar);
    select_data(themeFontCombo_, settings.theme_font);
    select_data(themeMonoFontCombo_, settings.theme_mono_font);
    themeTitleColours_[0] = QColor(QString::fromStdString(settings.theme_title_bar_close));
    themeTitleColours_[1] = QColor(QString::fromStdString(settings.theme_title_bar_minimise));
    themeTitleColours_[2] = QColor(QString::fromStdString(settings.theme_title_bar_maximise));
    {
        const QSignalBlocker quiet(themeRadiusSpin_);
        themeRadiusSpin_->setValue(settings.theme_radius);
        const QSignalBlocker quiet_transparency(themeTransparencySpin_), quiet_blur(themeBlurCheck_),
            quiet_opacity(themeElementOpacitySpin_);
        themeTransparencySpin_->setValue(settings.theme_transparency);
        themeBlurCheck_->setChecked(settings.theme_blur);
        themeElementOpacitySpin_->setValue(settings.theme_element_opacity);
        const QSignalBlocker quiet_legacy(legacyUiCheck_), quiet_overlay(themeOverlaySpin_), quiet_corner(themeWindowRadiusSpin_),
            quiet_title(themeTitleOpacitySpin_), quiet_blur_radius(themeShadowBlurSpin_), quiet_shadow(themeShadowOpacitySpin_),
            quiet_outlines(themeOutlinesCheck_);
        legacyUiCheck_->setChecked(settings.legacy_ui);
        themeOverlaySpin_->setValue(settings.theme_overlay);
        const QSignalBlocker quiet_background(themeBackgroundBlurSpin_), quiet_texture(themeOverlayTextureSpin_);
        themeBackgroundBlurSpin_->setValue(settings.theme_background_blur);
        themeParallax_->set(settings.theme_parallax);
        const QSignalBlocker quiet_parallax(themeParallaxSpeedSpin_);
        themeParallaxSpeedSpin_->setValue(settings.theme_parallax_speed);
        themeOverlayTextureSpin_->setValue(settings.theme_overlay_texture_opacity);
        themeOverlayTexture_ = QString::fromStdString(settings.theme_overlay_texture);
        themeSnow_ = settings.theme_snow;
        const QSignalBlocker quiet_snow(themeSnowCheck_);
        themeSnowCheck_->setChecked(theme::look_of(settings).snow);
        themeWindowRadiusSpin_->setValue(settings.theme_window_radius);
        themeTitleOpacitySpin_->setValue(settings.theme_title_bar_opacity);
        themeShadowBlurSpin_->setValue(settings.theme_shadow_blur);
        themeShadowOpacitySpin_->setValue(settings.theme_shadow_opacity);
        themeOutlinesCheck_->setChecked(settings.theme_outlines);
    }
    select_data(loadingLayoutCombo_, settings.loading_layout);
    select_data(loadingPositionCombo_, settings.loading_position);
    select_data(welcomeLayoutCombo_, settings.welcome_layout);
    welcomeQuotesEdit_->setPlainText(QString::fromStdString(settings.welcome_quotes));
    loadingQuotesEdit_->setPlainText(QString::fromStdString(settings.loading_quotes));
    onlyOwnQuotesCheck_->setChecked(settings.only_own_quotes);
    select_data(themeHoverCombo_, settings.theme_hover);
    select_data(themeBorderCombo_, settings.theme_border);
    select_data(themeMotionCombo_, settings.theme_motion);
    select_data(themeProgressCombo_, settings.theme_progress);
    select_data(themeScrollbarCombo_, settings.theme_scrollbar);
    select_data(settingsLayoutCombo_, settings.settings_layout);
    select_data(slideshowGradientCombo_, settings.theme_slideshow_gradient);
    {
        const QSignalBlocker quiet_blur(slideshowBlurSpin_), quiet_gradient(slideshowGradientSpin_);
        slideshowBlurSpin_->setValue(settings.theme_slideshow_blur);
        slideshowGradientSpin_->setValue(settings.theme_slideshow_gradient_opacity);
    }
    select_data(themeTransitionCombo_, settings.theme_transition);
    previewTheme();
    studTextureFile_ = QString::fromStdString(settings.stud_texture_file);
    {
        const CubeLook look = cube_look(settings);
        studCorners_ = look.corners;
        const LogoLook logo = logo_look(settings);
        logoText_ = logo.text;
        {
            const QSignalBlocker quiet(logoWaveCheck_);
            logoWaveCheck_->setChecked(logo.wave);
        }
        for (size_t i = 0; i < logoStops_.size(); ++i) {
            logoStops_[i] = logo.outline.size() == logoStops_.size() ? logo.outline[i] : QColor();
        }
    }
    previewLogo();
    select_data(studAnimationCombo_, settings.stud_animation);
    studSpeedEdit_->setValue(settings.stud_speed);
    studDepthCheck_->setChecked(settings.stud_depth);
    studRadiusSpin_->setValue(settings.stud_radius);
    glowSpin_->setValue(settings.glow);
    fastMixCheck_->setChecked(settings.fast_mix);
    previewStud();
    refreshFrameGeneration();
    select_data(rendererCombo_, settings.renderer);
    lockUpscaler();
    select_data(titleBarCombo_, settings.title_bar);
    select_data(notificationsCombo_, settings.notifications);
    robloxNotificationsCheck_->setChecked(settings.roblox_notifications);
    select_data(displayBackendCombo_, settings.display_backend);
    select_data(languageCombo_, settings.language);
    mangohudCheck_->setChecked(settings.mangohud);
    wrapperEdit_->setText(QString::fromStdString(settings.launch_wrapper));
    setScreenshotsFolder(QString::fromStdString(settings.screenshots_folder));
    environmentEdit_->setPlainText(QString::fromStdString(settings.environment));
    keyMapEditor_->set(settings.key_map);
    launchSound_.set(QString::fromStdString(settings.launch_sound));
    music_.set(QString::fromStdString(settings.music));
    soundVolumeSpin_->setValue(settings.sound_volume);
    setBackgroundFps(settings.background_fps);
    discordCheck_->setChecked(settings.discord_rich_presence);
    discordJoinCheck_->setChecked(settings.discord_join_button);
    discordJoinCheck_->setEnabled(settings.discord_rich_presence);
    controllersCheck_->setChecked(settings.game_controllers);
    closeOnLeaveCheck_->setChecked(settings.close_on_leave);
    jsdelivrCheck_->setChecked(settings.use_jsdelivr);
    serverRegionCheck_->setChecked(settings.server_region_notification);
    historyGamesCheck_->setChecked(settings.record_game_history);
    historyServersCheck_->setChecked(settings.record_server_history);
    historyServersCheck_->setEnabled(settings.record_game_history);
    gamemodeCheck_->setChecked(settings.gamemode);
    trayCheck_->setChecked(settings.system_tray);
    playerDirectlyCheck_->setChecked(settings.open_player_directly);
    cleanerSpin_->setValue(settings.cleaner_days);
}

namespace {

QString settings_socket_name() {
    const QString dir = QString::fromStdString(stud::paths::runtime_dir());
    QDir().mkpath(dir);
    return dir + QStringLiteral("/settings.sock");
}

QPointer<SettingsWindow> g_open_window;
QLocalServer* g_open_server = nullptr;

// Size, place and maximized state, in Qt's own format, beside the Roblox windows' state.
QString window_geometry_path() {
    return QString::fromStdString(stud::paths::state_dir()) + QStringLiteral("/settings-window");
}

}  // namespace

void SettingsWindow::saveWindowGeometry() const {
    QDir().mkpath(QString::fromStdString(stud::paths::state_dir()));
    QSaveFile file(window_geometry_path());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(saveGeometry());
        file.commit();
    }
}

// The compact title bar's buttons as they are drawn now: their defaults are Stud's own colours,
// which a rainbow keeps moving.
void SettingsWindow::refreshTitleSwatches() {
    const int side = theme::layout_unit();
    const theme::TitleButton buttons[3] = {theme::TitleButton::Close, theme::TitleButton::Minimise, theme::TitleButton::Maximise};
    for (int i = 0; i < 3; ++i) {
        QPixmap swatch(side, side);
        swatch.fill(Qt::transparent);
        QPainter round(&swatch);
        round.setRenderHint(QPainter::Antialiasing);
        round.setPen(Qt::NoPen);
        round.setBrush(theme::title_button(buttons[i]));
        round.drawEllipse(QRectF(swatch.rect()));
        round.end();
        themeTitleButtons_[i]->setIcon(QIcon(swatch));
    }
}

void SettingsWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::PaletteChange && themeTitleButtons_[0] != nullptr) refreshTitleSwatches();
    QWidget::changeEvent(event);
}

void SettingsWindow::closeEvent(QCloseEvent* event) {
    stop_loading_preview();
    saveWindowGeometry();
    // An Appearance change that was never saved goes back to the saved look.
    welcomeTimer_->stop();
    try {
        const auto settings = stud::config::load_settings(stud::config::default_config_path());
        theme::apply(theme::look_of(settings));
        emit SettingsEvents::instance()->shown(settings);
    } catch (const stud::config::SettingsError&) {
    }
    QWidget::closeEvent(event);
}

SettingsWindow* SettingsWindow::showSingleton(const QString& status) {
    if (g_open_window.isNull()) {
        g_open_window = new SettingsWindow();
        g_open_window->setAttribute(Qt::WA_DeleteOnClose);
        g_open_window->resize(866, 599);  // until the player has a size of their own
        if (QFile file(window_geometry_path()); file.open(QIODevice::ReadOnly)) {
            g_open_window->restoreGeometry(file.readAll());
        }
        // Quitting Stud doesn't close its windows, so the one still open saves too.
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, g_open_window, [window = g_open_window] {
            if (window != nullptr && window->isVisible()) window->saveWindowGeometry();
        });
    }
    if (!status.isEmpty()) g_open_window->setStatusMessage(status);
    g_open_window->show();
    g_open_window->raise();
    g_open_window->activateWindow();
    return g_open_window;
}

bool SettingsWindow::handOffToRunningInstance(const QString& link) {
    // One request a line: a line break in the link would make the rest a request of its own.
    if (link.contains(QLatin1Char('\n')) || link.contains(QLatin1Char('\r'))) return false;
    QLocalSocket socket;
    socket.connectToServer(settings_socket_name());
    if (!socket.waitForConnected(500)) return false;
    socket.write(link.isEmpty() ? QByteArray("show\n") : "link " + link.toUtf8() + '\n');
    if (!socket.waitForBytesWritten(500)) return false;
    socket.disconnectFromServer();
    return true;
}

bool SettingsWindow::askRunningInstanceToExit() {
    QLocalSocket socket;
    socket.connectToServer(settings_socket_name());
    if (!socket.waitForConnected(500)) return false;
    socket.write("exit\n");
    if (!socket.waitForBytesWritten(500)) return false;
    socket.disconnectFromServer();
    return true;
}

void SettingsWindow::listenForOpenRequests() {
    if (g_open_server != nullptr) return;
    g_open_server = new QLocalServer(qApp);
    // A killed process leaves its socket behind and QLocalServer won't bind over it.
    // Anything still listening would have answered the hand-off attempt above.
    g_open_server->setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(settings_socket_name());
    if (!g_open_server->listen(settings_socket_name())) {
        std::fprintf(stderr, "stud: could not listen for settings requests: %s\n",
                     g_open_server->errorString().toUtf8().constData());
        return;
    }
    QObject::connect(g_open_server, &QLocalServer::newConnection, g_open_server, []() {
        while (QLocalSocket* client = g_open_server->nextPendingConnection()) {
            QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            const auto read = [client] {
                while (client->canReadLine()) {
                    const QByteArray line = client->readLine().trimmed();
                    if (line.startsWith("link ")) {
                        deliver_link(QString::fromUtf8(line.mid(5)));
                    } else if (line == "exit") {
                        kill_stud_session();
                        QApplication::quit();
                    } else {
                        showSingleton();
                    }
                }
            };
            QObject::connect(client, &QLocalSocket::readyRead, client, read);
            read();
        }
    });
}

void SettingsWindow::setStatusMessage(const QString& text) {
    if (text.isEmpty()) {
        showIdleStatus();
        return;
    }
    statusLabel_->setText(text.toHtmlEscaped());
}

// The status line when idle: empty, or an update notice.
void SettingsWindow::showIdleStatus() {
    // Explicit colour: the palette's link colour isn't readable in every theme.
    const QString link = QStringLiteral(
        "<a href=\"%1\" style=\"color:#2f7fd6; text-decoration:underline;\">%2</a>");
    QStringList lines;
    if (UpdateCheck::updateAvailable()) {
        lines << link.arg(UpdateCheck::releasesUrl(), tr("This Stud version is outdated!"));
    }
    statusLabel_->setText(lines.join(QStringLiteral("<br>")));
}

void SettingsWindow::paintRestartIcon() {
    restartButton_->setIcon(mono_icon("view-refresh", QStyle::SP_BrowserReload));
    if (restartButton_->icon().isNull()) restartButton_->setText(tr("Restart"));
}

// Save, stop the session and start it again. Settings are read at session start.
void SettingsWindow::onRestartClicked() {
    // Save first; a failed save doesn't restart with the old settings.
    if (!onSaveClicked()) return;
    if (!stud_session_is_running()) {
        statusLabel_->setText(tr("Settings saved."));
        return;
    }
    statusLabel_->setText(tr("Restarting Stud..."));
    // Let the label paint before stopping the session blocks this thread.
    QApplication::processEvents();
    terminate_stud_session();
    relaunch_stud();
}

bool SettingsWindow::onSaveClicked() {
    // A flags.json the client can't read is refused before anything is written.
    QString flags_error;
    const auto flags = parse_flags(flagsEdit_->toPlainText(), &flags_error);
    if (!flags) {
        statusLabel_->setText(tr("Nothing was saved. The FFlags are not valid JSON: %1")
                                  .arg(flags_error)
                                  .toHtmlEscaped());
        return false;
    }
    // Start from the file on disk: it may hold keys this window doesn't show.
    stud::config::StudSettings settings;
    try {
        settings = stud::config::load_settings(stud::config::default_config_path());
    } catch (const stud::config::SettingsError& e) {
        statusLabel_->setText(
            tr("Nothing was saved. Fix or delete the settings file first: %1")
                .arg(QString::fromUtf8(e.what()).toHtmlEscaped()));
        return false;
    }
    const std::string language_before = settings.language;
    const stud::config::StudSettings before = settings;
    // The "No GPUs found" placeholder carries no data and is never saved as a GPU.
    if (gpuCombo_->currentData().isValid()) {
        settings.gpu.device_index = static_cast<uint32_t>(gpuCombo_->currentData().toUInt());
        settings.gpu.device_name = gpuCombo_->currentText().toStdString();
        settings.gpu.device_uuid = gpuCombo_->currentData(Qt::UserRole + 2).toString().toStdString();
    }
    settings.presentation =
        presentationChoice_.isEmpty() ? selected_data(presentationCombo_) : presentationChoice_.toStdString();
    settings.render_scale = renderScaleSpin_->value();
    settings.upscaler = upscalerChoice_.isEmpty() ? selected_data(upscalerCombo_) : upscalerChoice_.toStdString();
    settings.frame_generation = frameGenChoice_.toStdString();
    settings.frame_generation_tool = frameGenToolChoice_.toStdString();
    settings.frame_generation_stats = frameGenStats_->isChecked();
    settings.stud_texture = selected_data(studTextureCombo_);
    settings.stud_texture_file = studTextureFile_.toStdString();
    settings.stud_gradient.clear();
    if (std::any_of(studCorners_.begin(), studCorners_.end(), [](const QColor& c) { return c.isValid(); })) {
        const auto own = default_cube_colours();
        for (size_t i = 0; i < studCorners_.size(); ++i) {
            settings.stud_gradient.push_back(
                (studCorners_[i].isValid() ? studCorners_[i] : own[i]).name(QColor::HexRgb).toStdString());
        }
    }
    settings.logo_text = logoText_.isValid() ? logoText_.name(QColor::HexRgb).toStdString() : std::string();
    settings.logo_gradient.clear();
    if (std::any_of(logoStops_.begin(), logoStops_.end(), [](const QColor& c) { return c.isValid(); })) {
        const LogoLook own = default_logo_look();
        for (size_t i = 0; i < logoStops_.size(); ++i) {
            settings.logo_gradient.push_back(
                (logoStops_[i].isValid() ? logoStops_[i] : own.outline[i]).name(QColor::HexRgb).toStdString());
        }
    }
    settings.stud_animation = selected_data(studAnimationCombo_);
    settings.stud_speed = studSpeedEdit_->value();
    settings.stud_blend = studBlendCombo_->currentData().toString().toStdString();
    settings.theme_mode = themeModeCombo_->currentData().toString().toStdString();
    settings.theme_tone = themeTone_.isValid() ? themeTone_.name(QColor::HexRgb).toStdString() : std::string();
    settings.theme_accent = themeAccent_.isValid() ? themeAccent_.name(QColor::HexRgb).toStdString() : std::string();
    const auto source_of = [](const QCheckBox* system, const QCheckBox* rainbow) {
        return std::string(system->isChecked() ? "system" : rainbow->isChecked() ? "rainbow" : "chosen");
    };
    settings.theme_tone_source = source_of(themeToneSystem_, themeToneRainbow_);
    settings.theme_accent_source = source_of(themeAccentSystem_, themeAccentRainbow_);
    settings.theme_background = themeBackground_.toStdString();
    settings.theme_grid = themeGrid_;
    settings.theme_colours = themeColours_;
    settings.theme_gradients = themeGradients_;
    settings.theme_gradient_direction = themeGradientCombo_->currentData().toInt();
    settings.theme_button_texture = themeButtonTexture_.toStdString();
    settings.installed_theme = installedTheme_.toStdString();
    settings.update_themes = updateThemesCheck_->isChecked();
    settings.theme_icons = themeIcons_.toStdString();
    settings.theme_pattern = themePattern_;
    settings.theme_motion = selected_data(themeMotionCombo_);
    settings.glow = glowSpin_->value();
    settings.fast_mix = fastMixCheck_->isChecked();
    settings.theme_background_fit = selected_data(themeBackgroundFitCombo_);
    settings.theme_radius = themeRadiusSpin_->value();
    settings.theme_transparency = themeTransparencySpin_->value();
    settings.theme_blur = themeBlurCheck_->isChecked();
    settings.theme_element_opacity = themeElementOpacitySpin_->value();
    settings.legacy_ui = legacyUiCheck_->isChecked();
    settings.theme_overlay = themeOverlaySpin_->value();
    settings.theme_background_blur = themeBackgroundBlurSpin_->value();
    settings.theme_parallax = themeParallax_->layers();
    settings.theme_parallax_speed = themeParallaxSpeedSpin_->value();
    settings.theme_overlay_texture = themeOverlayTexture_.toStdString();
    settings.theme_overlay_texture_opacity = themeOverlayTextureSpin_->value();
    settings.theme_border = selected_data(themeBorderCombo_);
    settings.theme_snow = themeSnow_;
    settings.theme_window_radius = themeWindowRadiusSpin_->value();
    settings.theme_title_bar = selected_data(themeTitleBarCombo_);
    settings.theme_font = selected_data(themeFontCombo_);
    settings.theme_mono_font = selected_data(themeMonoFontCombo_);
    settings.theme_title_bar_opacity = themeTitleOpacitySpin_->value();
    settings.theme_shadow_blur = themeShadowBlurSpin_->value();
    settings.theme_shadow_opacity = themeShadowOpacitySpin_->value();
    settings.theme_outlines = themeOutlinesCheck_->isChecked();
    for (const auto& [field, colour] : {std::pair{&settings.theme_title_bar_close, themeTitleColours_[0]},
                                        std::pair{&settings.theme_title_bar_minimise, themeTitleColours_[1]},
                                        std::pair{&settings.theme_title_bar_maximise, themeTitleColours_[2]}}) {
        *field = colour.isValid() ? colour.name(QColor::HexRgb).toStdString() : std::string();
    }
    settings.loading_layout = selected_data(loadingLayoutCombo_);
    settings.loading_position = selected_data(loadingPositionCombo_);
    settings.welcome_layout = selected_data(welcomeLayoutCombo_);
    settings.welcome_quotes = welcomeQuotesEdit_->toPlainText().toStdString();
    settings.loading_quotes = loadingQuotesEdit_->toPlainText().toStdString();
    settings.only_own_quotes = onlyOwnQuotesCheck_->isChecked();
    settings.theme_hover = selected_data(themeHoverCombo_);
    settings.theme_progress = selected_data(themeProgressCombo_);
    settings.theme_scrollbar = selected_data(themeScrollbarCombo_);
    settings.settings_layout = selected_data(settingsLayoutCombo_);
    settings.theme_slideshow_blur = slideshowBlurSpin_->value();
    settings.theme_slideshow_gradient = selected_data(slideshowGradientCombo_);
    settings.theme_slideshow_gradient_opacity = slideshowGradientSpin_->value();
    settings.theme_transition = selected_data(themeTransitionCombo_);
    settings.stud_depth = studDepthCheck_->isChecked();
    settings.stud_radius = studRadiusSpin_->value();
    settings.logo_gradient_wave = logoWaveCheck_->isChecked();
    settings.renderer = selected_data(rendererCombo_);
    settings.title_bar = selected_data(titleBarCombo_);
    settings.notifications = selected_data(notificationsCombo_);
    settings.roblox_notifications = robloxNotificationsCheck_->isChecked();
    settings.display_backend = selected_data(displayBackendCombo_);
    settings.language = selected_data(languageCombo_);
    settings.mangohud = mangohudCheck_->isChecked();
    settings.screenshots_folder = screenshotsFolder_.toStdString();
    settings.launch_wrapper = wrapperEdit_->text().trimmed().toStdString();
    settings.environment = environmentEdit_->toPlainText().toStdString();
    settings.key_map = keyMapEditor_->map();
    settings.launch_sound = launchSound_.file.toStdString();
    settings.music = music_.file.toStdString();
    settings.sound_volume = soundVolumeSpin_->value();
    settings.background_fps = backgroundFpsSlider_->value() > stud::config::kBackgroundFpsUnlimited
                                  ? stud::config::kBackgroundFpsNoLimit
                                  : backgroundFpsSlider_->value();
    settings.discord_rich_presence = discordCheck_->isChecked();
    settings.discord_join_button = discordJoinCheck_->isChecked();
    settings.game_controllers = controllersCheck_->isChecked();
    settings.close_on_leave = closeOnLeaveCheck_->isChecked();
    settings.use_jsdelivr = jsdelivrCheck_->isChecked();
    settings.server_region_notification = serverRegionCheck_->isChecked();
    settings.record_game_history = historyGamesCheck_->isChecked();
    settings.record_server_history = historyServersCheck_->isChecked();
    settings.gamemode = gamemodeCheck_->isChecked();
    settings.system_tray = trayCheck_->isChecked();
    settings.open_player_directly = playerDirectlyCheck_->isChecked();
    settings.cleaner_days = cleanerSpin_->value();
    QDir().mkpath(QFileInfo(flags_path()).absolutePath());
    QSaveFile flags_file(flags_path());
    const QByteArray flags_text = format_flags(*flags).toUtf8();
    if (!flags_file.open(QIODevice::WriteOnly) || flags_file.write(flags_text) != flags_text.size() ||
        !flags_file.commit()) {
        statusLabel_->setText(tr("Could not write %1.").arg(flags_path()).toHtmlEscaped());
        return false;
    }
    flagsEdit_->setPlainText(QString::fromUtf8(flags_text));
    try {
        stud::config::save_settings(stud::config::default_config_path(), settings);
        const auto uncapped = [](const stud::config::StudSettings& s) {
            return (s.frame_generation != "off" && s.renderer != "opengl") ||
                   !stud::config::waits_for_refresh(s);
        };
        const bool pacing_changed = settings.frame_generation != before.frame_generation ||
                                    settings.renderer != before.renderer ||
                                    settings.presentation != before.presentation;
        QList<int> screen_rates;
        for (const QScreen* each : QGuiApplication::screens()) screen_rates << qRound(each->refreshRate());
        const QScreen* screen = QGuiApplication::primaryScreen();
        if (pacing_changed && uncapped(settings)) {
            roblox_settings::set_frame_cap(roblox_settings::kUncapped, screen_rates);
        } else if (pacing_changed && screen != nullptr && qRound(screen->refreshRate()) > 0) {
            roblox_settings::set_frame_cap(qRound(screen->refreshRate()), screen_rates);
        }
        set_cube_look(cube_look(settings));
        set_logo_look(logo_look(settings));
        screenshots::prepare(client::prefix_home(), screenshots::folder(settings.screenshots_folder));
        announceSaved();
        if (settings.language != language_before) {
            statusLabel_->setText(tr("Language saved. Restart Stud to apply it."));
        } else {
            statusLabel_->setText(stud_session_is_running()
                                      ? tr("Settings saved. Roblox settings apply the next time it starts.")
                                      : tr("Settings saved."));
        }
        return true;
    } catch (const stud::config::SettingsError& e) {
        statusLabel_->setText(tr("Failed to save settings: %1").arg(e.what()));
        return false;
    }
}

// MAKO presents every mode as VSync, so that is the only one offered while it is on. The player's
// own choice is kept for when it goes off.
void SettingsWindow::lockPresentation() {
    const bool lock = frameGenChoice_ != QLatin1String("off") && selected_data(rendererCombo_) != "opengl";
    if (lock && presentationChoice_.isEmpty()) {
        presentationChoice_ = QString::fromStdString(selected_data(presentationCombo_));
        select_data(presentationCombo_, "vsync");
    } else if (!lock && !presentationChoice_.isEmpty()) {
        select_data(presentationCombo_, presentationChoice_.toStdString());
        presentationChoice_.clear();
    }
    presentationCombo_->setEnabled(!lock);
    presentationCombo_->setToolTip(
        lock ? tr("Frame generation always uses VSync.")
             : tr("How frames reach the screen. VSync is the smoothest; No VSync has the lowest latency and may tear."));
}

// OpenGL has SGSR1 ED only: RAVU-Zoom runs in Rosemary's Vulkan presentation.
void SettingsWindow::lockUpscaler() {
    const bool gl = selected_data(rendererCombo_) == "opengl";
    if (gl && upscalerChoice_.isEmpty()) {
        upscalerChoice_ = QString::fromStdString(selected_data(upscalerCombo_));
        select_data(upscalerCombo_, "sgsr-ed");
    } else if (!gl && !upscalerChoice_.isEmpty()) {
        select_data(upscalerCombo_, upscalerChoice_.toStdString());
        upscalerChoice_.clear();
    }
    upscalerCombo_->setEnabled(!gl && renderScaleSpin_->value() < 100);
    upscalerCombo_->setToolTip(gl ? tr("OpenGL upscales with SGSR1 ED.") : tr("RAVU-Zoom AR: sharper. SGSR1 ED: lighter."));
}

void SettingsWindow::refreshFrameGeneration() {
    const bool on = frameGenSwitch_->isChecked();
    const QString choice = frameGenToolChoice_ == QLatin1String("openfg") ? QStringLiteral("openfg")
                                                                           : QStringLiteral("mako");
    frameGenChoice_ = on ? choice : QStringLiteral("off");
    lockPresentation();
    // Off: everything but the switch fades, and keeps the tool chosen for when it is on again.
    for (QWidget* part : {frameGenBody_, static_cast<QWidget*>(frameGenAbout_), static_cast<QWidget*>(frameGenStats_), static_cast<QWidget*>(frameGenError_)}) {
        part->setEnabled(on);
        auto* fade = qobject_cast<QGraphicsOpacityEffect*>(part->graphicsEffect());
        if (fade == nullptr) part->setGraphicsEffect(fade = new QGraphicsOpacityEffect(part));
        fade->setOpacity(on ? 1.0 : 0.4);
        fade->setEnabled(!on);
    }
    frameGenUpdate_->disconnect();
    frameGenUpdate_->setEnabled(false);
    frameGenUpdate_->setText(tr("Update"));
    frameGenError_->hide();

    const bool mako = choice == QLatin1String("mako");
    const QString name = mako ? QStringLiteral("MAKO FG") : QStringLiteral("OpenFG");
    frameGenName_->setText(name);
    frameGenTool_->setText(name);
    frameGenAbout_->setText(mako
                                ? tr("Draws extra frames between the real ones. MAKO FG by Eugenio Segala, GPL-3.0-or-later.")
                                : tr("Draws extra frames between the real ones. OpenFG by sky-is-green, MIT."));
    const int side = frameGenPreview_->width();
    const QPixmap icon(stud::ui::framegen::mako_icon());
    frameGenPreview_->setPixmap(mako && !icon.isNull()
                                    ? icon.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                    : mono_icon("media-playback-start", QStyle::SP_MediaPlay).pixmap(side, side));
    frameGenUpdate_->setVisible(mako);
    if (!mako) {
        frameGenVersion_->setText(stud::ui::framegen::openfg_layer().isEmpty() ? tr("Not installed")
                                                                             : tr("Included with Stud"));
        return;
    }
    const QString installed = stud::ui::framegen::mako_version();
    const QString state = installed.isEmpty() ? tr("Not downloaded") : tr("Version %1, installed").arg(installed);
    frameGenVersion_->setText(state);
    if (installed.isEmpty()) frameGenUpdate_->setText(tr("Download"));

    QPointer<SettingsWindow> self = this;
    stud::ui::framegen::fetch_newest([self, choice, installed, state](
                                               const std::optional<stud::ui::framegen::Release>& release,
                                               const QString& error) {
        // Gone, or the choice moved on while GitHub answered.
        if (!self || self->frameGenToolChoice_ != choice) return;
        if (!error.isEmpty() || !release) {
            self->frameGenError_->setText(tr("Could not look for a newer one: %1")
                                              .arg(error.isEmpty() ? tr("no release found") : error));
            self->frameGenError_->show();
            return;
        }
        // OpenFG has nothing to download yet, so its button stays dimmed.
        if (!stud::ui::framegen::newer(release->version, installed)) {
            self->frameGenVersion_->setText(tr("Version %1, up to date").arg(installed));
            return;
        }
        self->frameGenVersion_->setText(installed.isEmpty() ? tr("%1, version %2 available").arg(state, release->version)
                                                            : tr("Version %1, %2 available").arg(installed, release->version));
        self->frameGenUpdate_->setEnabled(true);
        connect(self->frameGenUpdate_, &QPushButton::clicked, self, [self, release = *release] {
            self->frameGenUpdate_->setEnabled(false);
            self->frameGenVersion_->setText(tr("Downloading %1...").arg(release.version));
            stud::ui::framegen::install_mako(release, [self](const QString& failed) {
                if (!self) return;
                if (!failed.isEmpty()) {
                    self->frameGenUpdate_->setEnabled(true);
                    self->frameGenError_->setText(failed);
                    self->frameGenError_->show();
                    return;
                }
                self->refreshFrameGeneration();
            });
        });
    });
}

// Asks for the background picture; without one the background stays what it was.
// A card's dropdowns and number boxes, all as wide as the widest of them.
static void same_width(const QList<QWidget*>& fields) {
    int widest = 0;
    for (const QWidget* field : fields) widest = std::max(widest, std::min(field->sizeHint().width(), field->maximumWidth()));
    for (QWidget* field : fields) {
        field->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        field->setFixedWidth(widest);
    }
}

QString SettingsWindow::choosePicture(const QString& title) {
    // The formats the Qt it runs on can read: SVG and WebP come as plugins.
    QStringList types;
    for (const char* type : {"png", "jpg", "jpeg", "webp", "gif", "svg"}) {
        if (QImageReader::supportedImageFormats().contains(type)) types.append(QStringLiteral("*.") + QLatin1String(type));
    }
    return QFileDialog::getOpenFileName(this, title, QString(), tr("Images (%1)").arg(types.join(QLatin1Char(' '))));
}

void SettingsWindow::chooseBackground() {
    const QString file = choosePicture(tr("Background"));
    if (!file.isEmpty()) {
        themeBackground_ = file;
        themeGrid_ = true;
    }
    select_data(themeBackgroundCombo_, !themeBackground_.isEmpty() ? "picture" : themeGrid_ ? themePattern_ : "none");
    previewTheme();
}

// Stud's look follows the Appearance card as it changes; Save keeps it.
SettingsEvents* SettingsEvents::instance() {
    static auto* events = [] {
        auto* made = new SettingsEvents();
        made->setParent(qApp);
        return made;
    }();
    return events;
}

void SettingsWindow::announceSaved() {
    try {
        const auto settings = stud::config::load_settings(stud::config::default_config_path());
        emit SettingsEvents::instance()->saved(settings);
        emit SettingsEvents::instance()->shown(settings);
    } catch (const stud::config::SettingsError&) {
    }
}

void SettingsWindow::setScreenshotsFolder(const QString& folder) {
    screenshotsFolder_ = folder;
    screenshotsButton_->setText(folder.isEmpty() ? tr("Choose folder") : QFileInfo(folder).fileName());
    screenshotsButton_->setToolTip(tr("Where Roblox saves screenshots: %1").arg(screenshots::folder(folder.toStdString())));
    previewWelcome();
}

void SettingsWindow::previewWelcome() {
    // Not while the window is being built or filled in.
    if (welcomeTimer_ != nullptr) welcomeTimer_->start();
}

void SettingsWindow::previewTheme() {
    theme::Look look;
    look.light = themeModeCombo_->currentData().toString() == QLatin1String("light");
    look.tone = themeTone_;
    look.accent = themeAccent_;
    const auto source_of = [](const QCheckBox* system, const QCheckBox* rainbow) {
        return system->isChecked() ? theme::Source::System
               : rainbow->isChecked() ? theme::Source::Rainbow
                                      : theme::Source::Chosen;
    };
    look.tone_source = source_of(themeToneSystem_, themeToneRainbow_);
    look.accent_source = source_of(themeAccentSystem_, themeAccentRainbow_);
    look.background = themeBackground_;
    if (const std::string shown = selected_data(themeBackgroundCombo_); themeBackground_.isEmpty()) {
        themeGrid_ = shown != "none";
        if (themeGrid_ && shown != "picture") themePattern_ = shown;
    }
    look.grid = themeGrid_;
    look.colours = themeColours_;
    look.gradients = themeGradients_;
    look.gradient_direction = themeGradientCombo_->currentData().toInt();
    look.button_texture = themeButtonTexture_;
    look.icons = themeIcons_;
    look.studs = themePattern_ == "studs";
    look.motion = themeMotionCombo_->currentData().toString();
    look.stretch = themeBackgroundFitCombo_->currentData().toString() == QLatin1String("stretch");
    look.radius = themeRadiusSpin_->value();
    look.transparency = themeTransparencySpin_->value();
    look.blur = themeBlurCheck_->isChecked();
    look.element_opacity = themeElementOpacitySpin_->value();
    look.overlay = themeOverlaySpin_->value();
    look.cubemap = themeBackgroundFitCombo_->currentData().toString() == QLatin1String("cubemap");
    look.background_blur = themeBackgroundBlurSpin_->value();
    look.parallax = themeParallax_->layers();
    look.parallax_speed = themeParallaxSpeedSpin_->value();
    look.overlay_texture = themeOverlayTexture_;
    look.overlay_texture_opacity = themeOverlayTextureSpin_->value();
    look.border = themeBorderCombo_->currentData().toString();
    look.snow = themeSnowCheck_->isChecked();
    look.hover = themeHoverCombo_->currentData().toString();
    look.progress = themeProgressCombo_->currentData().toString();
    look.scrollbar = themeScrollbarCombo_->currentData().toString();
    look.slideshow_blur = slideshowBlurSpin_->value();
    look.slideshow_gradient = slideshowGradientCombo_->currentData().toString();
    look.slideshow_gradient_opacity = slideshowGradientSpin_->value();
    slideshowGradientSpin_->setEnabled(look.slideshow_gradient != QLatin1String("none"));
    look.window_radius = themeWindowRadiusSpin_->value();
    look.compact_title = selected_data(themeTitleBarCombo_) == "compact";
    look.font = themeFontCombo_->currentData().toString();
    look.mono_font = themeMonoFontCombo_->currentData().toString();
    look.title_close = themeTitleColours_[0];
    look.title_minimise = themeTitleColours_[1];
    look.title_maximise = themeTitleColours_[2];
    look.title_opacity = themeTitleOpacitySpin_->value();
    look.shadow_blur = themeShadowBlurSpin_->value();
    look.shadow_opacity = themeShadowOpacitySpin_->value();
    look.outlines = themeOutlinesCheck_->isChecked();
    theme::apply(look);
    previewWelcome();
    // Without their gradients these two follow the accent.
    if (studGradientCheck_ != nullptr && !studGradientCheck_->isChecked()) previewStud();
    if (logoGradientCheck_ != nullptr && !logoGradientCheck_->isChecked()) previewLogo();
    // Legacy keeps these as they are but does not apply them.
    const bool legacy = legacyUiCheck_->isChecked();
    for (QWidget* control : themeControls_) control->setEnabled(!legacy);
    themeBackgroundBlurSpin_->setEnabled(!themeBackground_.isEmpty() && !legacy);
    themeBlurCheck_->setEnabled(look.transparency > 0 && !legacy);
    themeMotionCombo_->setEnabled(look.background.isEmpty() && look.grid && !legacy);
    themeBackgroundFitCombo_->setEnabled(!themeBackground_.isEmpty() && !legacy);
    themeToneButton_->setEnabled(look.tone_source == theme::Source::Chosen && !legacy);
    themeAccentButton_->setEnabled(look.accent_source == theme::Source::Chosen && !legacy);
    const int side = theme::layout_unit();
    for (const auto& [button, colour] : {std::pair{themeToneButton_, themeTone_.isValid() && look.tone_source == theme::Source::Chosen ? themeTone_ : theme::kOutline}, std::pair{themeAccentButton_, theme::kAccent}}) {
        QPixmap swatch(side, side);
        swatch.fill(colour);
        button->setIcon(QIcon(swatch));
    }
    // Framed, so that a button's own colour shows on that button.
    const auto framed = [side](const QColor& colour) {
        QPixmap square(side, side);
        square.fill(colour);
        QPainter p(&square);
        p.setPen(theme::kMuted);
        p.drawRect(0, 0, side - 1, side - 1);
        p.end();
        return QIcon(square);
    };
    for (const auto& swatch : elementSwatches_) {
        const auto it = themeColours_.find(swatch.key.toStdString());
        const bool chosen = it != themeColours_.end();
        swatch.from->setIcon(framed(*swatch.colour));
        swatch.reset->setEnabled(chosen && !legacy);
    }
    for (const auto& swatch : gradientSwatches_) {
        const bool on = isGradient(swatch.key);
        const QSignalBlocker quiet(swatch.on);
        swatch.on->setChecked(on);
        const auto it = themeColours_.find(swatch.key.toStdString());
        const auto stops = it != themeColours_.end() ? theme::parse_paint(QString::fromStdString(it->second)).stops : QList<QColor>();
        swatch.from->setIcon(framed(*swatch.colour));
        swatch.to->setIcon(framed(stops.size() > 1 ? stops.last() : theme::gradient_end(*swatch.colour)));
        swatch.from->setEnabled(on && !legacy);
        swatch.to->setEnabled(on && !legacy);
        swatch.reset->setEnabled(stops.size() > 1 && on && !legacy);
    }
    themeBackgroundState_->setText(themeBackground_.isEmpty() ? QString() : QFileInfo(themeBackground_).fileName());
    themeBackgroundState_->setToolTip(themeBackground_);
    themeBackgroundState_->setVisible(!themeBackground_.isEmpty());
    refreshTitleSwatches();
    for (QToolButton* button : themeTitleButtons_) button->setEnabled(look.compact_title);
    themeTitleReset_->setEnabled(look.compact_title);
}


void SettingsWindow::refreshSharedThemes() {
    const QSignalBlocker quiet(sharedThemeCombo_);
    sharedThemeCombo_->clear();
    sharedThemeCombo_->addItem(tr("Custom"), QString());
    for (const themes::Theme& theme : themes::installed()) {
        sharedThemeCombo_->addItem(theme.author.isEmpty() ? theme.name : tr("%1 by %2").arg(theme.name, theme.author), theme.id);
    }
    sharedThemeCombo_->setCurrentIndex(std::max(0, sharedThemeCombo_->findData(installedTheme_)));
    sharedThemeRemove_->setEnabled(sharedThemeCombo_->currentIndex() > 0);
}

// On at once, and saved: a theme is a whole look, not one more change to the form.
void SettingsWindow::wearTheme(const QString& id) {
    try {
        themes::wear(id);
        const auto settings = stud::config::load_settings(stud::config::default_config_path());
        loadFromDisk();
        theme::apply(theme::look_of(settings));
        set_cube_look(cube_look(settings));
        set_logo_look(logo_look(settings));
        announceSaved();
        sharedThemeStatus_->clear();
    } catch (const stud::config::SettingsError& error) {
        sharedThemeStatus_->setText(QString::fromStdString(error.what()));
        refreshSharedThemes();
    }
}

void SettingsWindow::buildSharedThemesCard(QVBoxLayout* tab) {
    auto* card = new QGroupBox(tr("Themes"), this);
    auto* column = new QVBoxLayout(card);
    auto* form = new QFormLayout();
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    column->addLayout(form);
    sharedThemeCombo_ = new QComboBox(card);
    sharedThemeCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    sharedThemeCombo_->setMinimumContentsLength(24);
    connect(sharedThemeCombo_, &QComboBox::activated, this, [this] { wearTheme(sharedThemeCombo_->currentData().toString()); });
    form->addRow(tr("Theme"), sharedThemeCombo_);
    updateThemesCheck_ = new QCheckBox(card);
    updateThemesCheck_->setToolTip(tr("Get new versions of installed themes when Stud starts"));
    form->addRow(tr("Keep up to date"), updateThemesCheck_);

    auto* buttons = new QHBoxLayout();
    const auto button = [card, buttons](const char* icon, QStyle::StandardPixmap fallback, const QString& name) {
        auto* made = new QPushButton(mono_icon(icon, fallback), name, card);
        buttons->addWidget(made);
        return made;
    };
    auto* link = button("list-add", QStyle::SP_FileDialogNewFolder, tr("Add link"));
    auto* file = button("document-import", QStyle::SP_DialogOpenButton, tr("Add file"));
    auto* share = button("document-export", QStyle::SP_DialogSaveButton, tr("Export"));
    auto* update = button("view-refresh", QStyle::SP_BrowserReload, tr("Update"));
    sharedThemeRemove_ = button("edit-delete", QStyle::SP_TrashIcon, tr("Remove"));
    buttons->addStretch();
    column->addLayout(buttons);
    sharedThemeStatus_ = new QLabel(card);
    sharedThemeStatus_->setObjectName(QStringLiteral("gridRowSubtitle"));
    sharedThemeStatus_->setTextFormat(Qt::PlainText);
    sharedThemeStatus_->setWordWrap(true);
    column->addWidget(sharedThemeStatus_);

    // The window can be closed before a download answers.
    const auto added = [window = QPointer<SettingsWindow>(this)](const QString& id, const QString& error) {
        if (window == nullptr) return;
        if (!error.isEmpty()) return window->sharedThemeStatus_->setText(error);
        window->wearTheme(id);
    };
    connect(link, &QPushButton::clicked, this, [this, added] {
        const QString address = QInputDialog::getText(this, tr("Add theme"), tr("A link to a theme's JSON file on GitHub or jsDelivr:")).trimmed();
        if (address.isEmpty()) return;
        sharedThemeStatus_->setText(tr("Downloading..."));
        themes::install_from(QUrl(address), added);
    });
    connect(file, &QPushButton::clicked, this, [this, added] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Add theme"), QString(), tr("JSON files (*.json);;All files (*)"));
        if (path.isEmpty()) return;
        QFile in(path);
        if (!in.open(QIODevice::ReadOnly)) return sharedThemeStatus_->setText(tr("Could not read %1.").arg(path));
        sharedThemeStatus_->setText(tr("Downloading..."));
        themes::install(in.readAll(), added);
    });
    connect(share, &QPushButton::clicked, this, [this] {
        const QString name = QInputDialog::getText(this, tr("Export theme"), tr("The theme's name:")).trimmed();
        if (name.isEmpty()) return;
        const QString author = QInputDialog::getText(this, tr("Export theme"), tr("Who made it (optional):")).trimmed();
        const QString path = QFileDialog::getSaveFileName(this, tr("Export theme"), QDir::homePath() + QStringLiteral("/theme.json"),
                                                          tr("JSON files (*.json)"));
        if (path.isEmpty()) return;
        QStringList missing;
        const QByteArray text = themes::exported(name, author, missing);
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size() || !out.commit()) {
            return sharedThemeStatus_->setText(tr("Could not write %1.").arg(path));
        }
        sharedThemeStatus_->setText(missing.isEmpty() ? tr("The saved look was exported to %1.").arg(path)
                                                      : tr("The saved look was exported to %1. Upload these pictures and put their links in it: %2")
                                                            .arg(path, missing.join(QStringLiteral(", "))));
    });
    connect(update, &QPushButton::clicked, this, [this] {
        sharedThemeStatus_->setText(tr("Checking..."));
        themes::update_installed([window = QPointer<SettingsWindow>(this)](const QStringList& updated) {
            if (window == nullptr) return;
            if (updated.isEmpty()) return window->sharedThemeStatus_->setText(tr("Every theme is up to date."));
            window->loadFromDisk();
            announceSaved();
            window->sharedThemeStatus_->setText(tr("Updated: %1").arg(updated.join(QStringLiteral(", "))));
        });
    });
    connect(sharedThemeRemove_, &QPushButton::clicked, this, [this] {
        const QString id = sharedThemeCombo_->currentData().toString();
        if (QMessageBox::question(this, tr("Remove theme"), tr("Remove %1 and go back to the custom look?").arg(sharedThemeCombo_->currentText())) !=
            QMessageBox::Yes) {
            return;
        }
        wearTheme({});
        themes::remove(id);
        refreshSharedThemes();
    });
    tab->addWidget(card);
}

bool SettingsWindow::isGradient(const QString& key) const { return theme::is_gradient(key.toStdString(), themeColours_, themeGradients_); }

void SettingsWindow::setGradient(const QString& key, bool on) {
    themeGradients_[key.toStdString()] = on;
    previewTheme();
}

// A switch for each surface, and the two colours it fades between.
void SettingsWindow::buildGradientsCard(QVBoxLayout* tab) {
    auto* card = new QGroupBox(tr("Gradients"), this);
    auto* column = new QVBoxLayout(card);
    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(4);
    column->addLayout(grid);
    std::vector<theme::Element> surfaces = theme::elements();
    std::erase_if(surfaces, [](const theme::Element& element) { return !element.surface; });
    const int rows = (int(surfaces.size()) + 1) / 2;
    for (int i = 0; i < int(surfaces.size()); ++i) {
        const theme::Element& element = surfaces[size_t(i)];
        const int row = i % rows, left = i / rows * 5;
        auto* on = new QCheckBox(element.name, card);
        connect(on, &QCheckBox::toggled, this, [this, key = element.key](bool checked) { setGradient(key, checked); });
        grid->addWidget(on, row, left);
        const auto swatch = [&](const QString& tip, bool second, int at) {
            auto* button = new QToolButton(card);
            button->setToolTip(tip);
            connect(button, &QToolButton::clicked, this, [this, key = element.key, name = element.name, own = element.colour, second] {
                pickElement(key, name, *own, second);
            });
            grid->addWidget(button, row, left + at);
            return button;
        };
        auto* from = swatch(tr("Pick the first colour"), false, 1);
        auto* to = swatch(tr("Pick the last colour"), true, 2);
        auto* reset = new QToolButton(card);
        reset->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
        reset->setToolTip(tr("Back to the default colours"));
        connect(reset, &QToolButton::clicked, this, [this, key = element.key] {
            themeColours_.erase(key.toStdString());
            setGradient(key, true);
        });
        grid->addWidget(reset, row, left + 3);
        gradientSwatches_.push_back({element.key, element.colour, on, from, to, reset});
    }
    grid->setColumnMinimumWidth(4, theme::layout_unit());
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(5, 1);
    auto* form = new QFormLayout();
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    column->addLayout(form);
    themeGradientCombo_ = new QComboBox(card);
    for (const auto& [name, degrees] : {std::pair{tr("Down"), 90}, {tr("Right"), 0}, {tr("Diagonal"), 45}}) {
        themeGradientCombo_->addItem(name, degrees);
    }
    connect(themeGradientCombo_, &QComboBox::activated, this, [this] {
        const int degrees = themeGradientCombo_->currentData().toInt();
        for (auto& [key, value] : themeColours_) {
            theme::Paint paint = theme::parse_paint(QString::fromStdString(value));
            paint.degrees = degrees;
            value = theme::paint_text(paint).toStdString();
        }
        previewTheme();
    });
    form->addRow(tr("Direction"), themeGradientCombo_);
    themeControls_.append(card);
    tab->addWidget(card);
}

void SettingsWindow::buildColoursCard(QVBoxLayout* tab) {
    auto* card = new QGroupBox(tr("Colours"), this);
    auto* column = new QVBoxLayout(card);
    auto* grid = new QGridLayout();
    column->addLayout(grid);
    const auto elements = theme::elements();
    const int rows = (int(elements.size()) + 1) / 2;
    for (int i = 0; i < int(elements.size()); ++i) {
        const theme::Element& element = elements[size_t(i)];
        const int row = i % rows, left = i / rows * 5;
        grid->addWidget(new QLabel(element.name, card), row, left);
        auto* from = new QToolButton(card);
        from->setToolTip(tr("Pick a colour"));
        connect(from, &QToolButton::clicked, this, [this, key = element.key, name = element.name, own = element.colour] {
            pickElement(key, name, *own, false);
        });
        grid->addWidget(from, row, left + 1);
        auto* reset = new QToolButton(card);
        reset->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
        reset->setToolTip(tr("Back to the default"));
        connect(reset, &QToolButton::clicked, this, [this, key = element.key] {
            themeColours_.erase(key.toStdString());
            previewTheme();
        });
        grid->addWidget(reset, row, left + 2);
        elementSwatches_.push_back({element.key, element.colour, from, reset});
    }
    grid->setColumnMinimumWidth(4, theme::layout_unit());
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(5, 1);

    auto* form = new QFormLayout();
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    column->addLayout(form);
    auto* textureRow = new QHBoxLayout();
    auto* texture = new QPushButton(mono_icon("document-open", QStyle::SP_DialogOpenButton), tr("Choose picture"), card);
    connect(texture, &QPushButton::clicked, this, [this] {
        if (const QString file = choosePicture(tr("Button texture")); !file.isEmpty()) themeButtonTexture_ = file;
        previewTheme();
    });
    textureRow->addWidget(texture);
    auto* textureReset = new QToolButton(card);
    textureReset->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
    textureReset->setToolTip(tr("No texture"));
    connect(textureReset, &QToolButton::clicked, this, [this] {
        themeButtonTexture_.clear();
        previewTheme();
    });
    textureRow->addWidget(textureReset);
    form->addRow(tr("Button texture"), textureRow);
    auto* iconsRow = new QHBoxLayout();
    auto* icons = new QPushButton(mono_icon("folder-open", QStyle::SP_DirOpenIcon), tr("Choose folder"), card);
    icons->setToolTip(tr("PNG or SVG files named after the icons they replace, such as general.png"));
    connect(icons, &QPushButton::clicked, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Icon pack"), themeIcons_);
        if (!folder.isEmpty()) themeIcons_ = folder;
        previewTheme();
    });
    iconsRow->addWidget(icons);
    auto* iconsReset = new QToolButton(card);
    iconsReset->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
    iconsReset->setToolTip(tr("Default icons"));
    connect(iconsReset, &QToolButton::clicked, this, [this] {
        themeIcons_.clear();
        previewTheme();
    });
    iconsRow->addWidget(iconsReset);
    form->addRow(tr("Icon pack"), iconsRow);
    same_width({texture, icons});
    tab->addWidget(card);
    themeControls_.append(card);
}

void SettingsWindow::pickElement(const QString& key, const QString& name, const QColor& own, bool second) {
    theme::Paint paint;
    if (const auto it = themeColours_.find(key.toStdString()); it != themeColours_.end()) {
        paint = theme::parse_paint(QString::fromStdString(it->second));
    }
    if (paint.stops.isEmpty()) paint.stops = {own};
    paint.degrees = themeGradientCombo_->currentData().toInt();
    const QColor now = !second ? paint.stops.first() : paint.stops.size() > 1 ? paint.stops.last() : theme::gradient_end(paint.stops.first());
    const QColor picked = QColorDialog::getColor(now, this, name, QColorDialog::ShowAlphaChannel);
    if (!picked.isValid()) return;
    if (!second) {
        paint.stops.first() = picked;
    } else if (paint.stops.size() == 1) {
        paint.stops.append(picked);
    } else {
        paint.stops.last() = picked;
    }
    if (second) themeGradients_[key.toStdString()] = true;
    themeColours_[key.toStdString()] = theme::paint_text(paint).toStdString();
    previewTheme();
}

void SettingsWindow::buildSoundsCard(QVBoxLayout* tab) {
    auto* soundsBox = new QGroupBox(tr("Sounds"), this);
    auto* soundRows = new QFormLayout(soundsBox);
    const auto sound_row = [this, soundsBox, soundRows](const QString& label, const QString& tip, Sound& sound) {
        auto* row = new QHBoxLayout();
        sound.choose = new QPushButton(soundsBox);
        sound.choose->setToolTip(tip);
        connect(sound.choose, &QPushButton::clicked, this, [this, label, &sound] {
            const QString file = QFileDialog::getOpenFileName(this, label, QString(), tr("Sounds (*.ogg *.opus *.mp3 *.flac *.wav *.m4a)"));
            if (file.isEmpty()) return;
            // Copied, so it stays if the original moves.
            const QString kept = sounds::folder() + QLatin1Char('/') + QFileInfo(file).fileName();
            if (QFileInfo(file) != QFileInfo(kept)) {
                QDir().mkpath(sounds::folder());
                QFile::remove(kept);
                if (!QFile::copy(file, kept)) {
                    QMessageBox::warning(this, label, tr("Could not copy %1 into %2.").arg(file, sounds::folder()));
                    return;
                }
            }
            sound.set(kept);
            previewWelcome();
        });
        row->addWidget(sound.choose);
        auto* none = new QToolButton(soundsBox);
        none->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
        none->setToolTip(tr("None"));
        connect(none, &QToolButton::clicked, this, [this, &sound] {
            sound.set(QString());
            previewWelcome();
        });
        row->addWidget(none);
        row->addStretch();
        soundRows->addRow(label, row);
        sound.set(QString());
    };
    sound_row(tr("Launch sound"), tr("Plays as Roblox starts."), launchSound_);
    sound_row(tr("Music"), tr("Plays on the welcome and loading screens."), music_);
    soundVolumeSpin_ = new QSpinBox(soundsBox);
    soundVolumeSpin_->setRange(0, 100);
    soundVolumeSpin_->setSuffix(tr(" %"));
    soundRows->addRow(tr("Volume"), soundVolumeSpin_);
    tab->addWidget(soundsBox);
}

void SettingsWindow::buildThemesTab(const std::vector<QVBoxLayout*>& parts) {
    // ---- Stud's own look (theme.h) --------------------------------------
    auto* appearance = new QGroupBox(tr("Appearance"), this);
    auto* appearanceRows = new QFormLayout(appearance);
    appearanceRows->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    themeModeCombo_ = new QComboBox(appearance);
    themeModeCombo_->addItem(tr("Dark"), QStringLiteral("dark"));
    themeModeCombo_->addItem(tr("Light"), QStringLiteral("light"));
    connect(themeModeCombo_, &QComboBox::activated, this, &SettingsWindow::previewTheme);
    legacyUiCheck_ = new QCheckBox(appearance);
    legacyUiCheck_->setToolTip(tr("Stud's look before the grid theme. Takes effect when Stud starts again."));
    connect(legacyUiCheck_, &QCheckBox::toggled, this, &SettingsWindow::previewTheme);
    appearanceRows->addRow(tr("Legacy look"), legacyUiCheck_);
    appearanceRows->addRow(tr("Mode"), themeModeCombo_);
    const auto colour_row = [this, appearance](QToolButton*& button, QColor& value, const QString& title,
                                               QCheckBox*& system, QCheckBox*& rainbow) {
        auto* row = new QHBoxLayout();
        button = new QToolButton(appearance);
        button->setToolTip(tr("Pick a colour"));
        connect(button, &QToolButton::clicked, this, [this, &value, title] {
            const QColor picked = QColorDialog::getColor(value.isValid() ? value : theme::kAccent, this, title);
            if (!picked.isValid()) return;
            value = picked;
            previewTheme();
        });
        row->addWidget(button);
        auto* reset = new QToolButton(appearance);
        reset->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
        reset->setToolTip(tr("Back to the default"));
        themeControls_.append(reset);
        connect(reset, &QToolButton::clicked, this, [this, &value] {
            value = QColor();
            previewTheme();
        });
        row->addWidget(reset);
        // Either switch on turns the other off; both off is the chosen colour.
        system = new QCheckBox(tr("System Accent"), appearance);
        rainbow = new QCheckBox(tr("Rainbow"), appearance);
        for (QCheckBox* own : {system, rainbow}) {
            QCheckBox* other = own == system ? rainbow : system;
            connect(own, &QCheckBox::toggled, this, [this, other](bool on) {
                if (on) {
                    const QSignalBlocker quiet(other);
                    other->setChecked(false);
                }
                previewTheme();
            });
            row->addSpacing(12);
            row->addWidget(own);
        }
        return row;
    };
    appearanceRows->addRow(tr("Background tone"), colour_row(themeToneButton_, themeTone_, tr("Background tone"),
                                                             themeToneSystem_, themeToneRainbow_));
    appearanceRows->addRow(tr("Accent"), colour_row(themeAccentButton_, themeAccent_, tr("Accent"),
                                                    themeAccentSystem_, themeAccentRainbow_));
    auto* backgroundRow = new QHBoxLayout();
    themeBackgroundCombo_ = new QComboBox(appearance);
    themeBackgroundCombo_->addItem(tr("Grid"), QStringLiteral("grid"));
    themeBackgroundCombo_->addItem(tr("Studs"), QStringLiteral("studs"));
    themeBackgroundCombo_->addItem(tr("None"), QStringLiteral("none"));
    themeBackgroundCombo_->addItem(tr("Picture"), QStringLiteral("picture"));
    connect(themeBackgroundCombo_, &QComboBox::activated, this, [this] {
        if (themeBackgroundCombo_->currentData().toString() == QLatin1String("picture")) return chooseBackground();
        themeBackground_.clear();
        previewTheme();
    });
    backgroundRow->addWidget(themeBackgroundCombo_);
    auto* backgroundChoose = new QPushButton(mono_icon("document-open", QStyle::SP_DialogOpenButton), QString(), appearance);
    backgroundChoose->setToolTip(tr("Choose picture"));
    backgroundChoose->setAccessibleName(backgroundChoose->toolTip());
    connect(backgroundChoose, &QPushButton::clicked, this, &SettingsWindow::chooseBackground);
    backgroundRow->addWidget(backgroundChoose);
    themeBackgroundFitCombo_ = new QComboBox(appearance);
    themeBackgroundFitCombo_->addItem(tr("Fit"), QStringLiteral("fit"));
    themeBackgroundFitCombo_->addItem(tr("Stretch"), QStringLiteral("stretch"));
    themeBackgroundFitCombo_->addItem(tr("Cubemap"), QStringLiteral("cubemap"));
    themeBackgroundFitCombo_->setItemData(2, tr("Looks round inside a cross, a strip, a 360° picture or six pictures numbered 0 to 5"), Qt::ToolTipRole);
    connect(themeBackgroundFitCombo_, &QComboBox::activated, this, &SettingsWindow::previewTheme);
    backgroundRow->addWidget(themeBackgroundFitCombo_);
    themeBackgroundState_ = new QLabel(appearance);
    themeBackgroundState_->setObjectName(QStringLiteral("gridRowSubtitle"));
    themeBackgroundState_->setTextFormat(Qt::PlainText);
    // Under the row, not beside it: a long file name would widen the card.
    themeBackgroundState_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* backgroundStack = new QVBoxLayout();
    backgroundStack->setSpacing(4);
    backgroundStack->addLayout(backgroundRow);
    backgroundStack->addWidget(themeBackgroundState_);
    appearanceRows->addRow(tr("Background"), backgroundStack);
    themeOverlaySpin_ = new QSpinBox(appearance);
    themeOverlaySpin_->setRange(0, 100);
    themeOverlaySpin_->setSuffix(tr(" %"));
    themeOverlaySpin_->setToolTip(tr("The page colour over the background"));
    connect(themeOverlaySpin_, &QSpinBox::valueChanged, this, &SettingsWindow::previewTheme);
    const auto amount = [this, appearance](QSpinBox*& spin, int top, const QString& suffix, const QString& tip) {
        spin = new QSpinBox(appearance);
        spin->setRange(0, top);
        spin->setSuffix(suffix);
        spin->setToolTip(tip);
        connect(spin, &QSpinBox::valueChanged, this, &SettingsWindow::previewTheme);
        return spin;
    };
    appearanceRows->addRow(tr("Background blur"), amount(themeBackgroundBlurSpin_, std::numeric_limits<int>::max(), tr(" px"),
                                                         tr("Blurs the background picture")));
    themeParallax_ = new ParallaxEditor([this] { return choosePicture(tr("Parallax layer")); }, [this] { previewTheme(); }, appearance);
    themeParallax_->setToolTip(tr("Pictures that scroll over the background, the farthest first"));
    appearanceRows->addRow(tr("Parallax"), themeParallax_);
    appearanceRows->addRow(tr("Parallax speed"), amount(themeParallaxSpeedSpin_, std::numeric_limits<int>::max(), tr(" %"),
                                                        tr("Relative to each layer's speed")));
    {
        const QSignalBlocker quiet(themeParallaxSpeedSpin_);  // what a preview reads is not all there yet
        themeParallaxSpeedSpin_->setValue(100);
    }
    appearanceRows->addRow(tr("Background overlay"), themeOverlaySpin_);
    auto* overlayTextureRow = new QHBoxLayout();
    overlayTextureRow->addWidget(amount(themeOverlayTextureSpin_, 100, tr(" %"), tr("How strongly the texture shows")));
    auto* overlayTexture = new QPushButton(mono_icon("document-open", QStyle::SP_DialogOpenButton), tr("Choose picture"), appearance);
    connect(overlayTexture, &QPushButton::clicked, this, [this] {
        if (const QString file = choosePicture(tr("Overlay texture")); !file.isEmpty()) themeOverlayTexture_ = file;
        previewTheme();
    });
    overlayTextureRow->addWidget(overlayTexture);
    auto* overlayTextureReset = new QToolButton(appearance);
    overlayTextureReset->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
    overlayTextureReset->setToolTip(tr("No texture"));
    connect(overlayTextureReset, &QToolButton::clicked, this, [this] {
        themeOverlayTexture_.clear();
        previewTheme();
    });
    overlayTextureRow->addWidget(overlayTextureReset);
    overlayTextureRow->addStretch();
    appearanceRows->addRow(tr("Overlay texture"), overlayTextureRow);
    themeSnowCheck_ = new QCheckBox(appearance);
    themeSnowCheck_->setToolTip(tr("Snow falling over the background"));
    connect(themeSnowCheck_, &QCheckBox::toggled, this, [this](bool on) {
        themeSnow_ = on ? "on" : "off";
        previewTheme();
    });
    appearanceRows->addRow(tr("Snow"), themeSnowCheck_);
    // Every family on the system, and the monospaced ones for the mono face; Stud's own first.
    // Each list keeps to the width of its card, however long a family's name.
    const auto font_list = [appearance](const QString& own, bool mono) {
        auto* combo = new QComboBox(appearance);
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(12);
        combo->addItem(own, QString());
        for (const QString& family : QFontDatabase::families()) {
            if (QFontDatabase::isPrivateFamily(family) || (mono && !QFontDatabase::isFixedPitch(family))) continue;
            combo->addItem(family, family);
            combo->setItemData(combo->count() - 1, family, Qt::ToolTipRole);
        }
        return combo;
    };
    themeFontCombo_ = font_list(tr("Default (Inter)"), false);
    themeFontCombo_->setToolTip(tr("The font of Stud's windows"));
    connect(themeFontCombo_, &QComboBox::activated, this, &SettingsWindow::previewTheme);
    appearanceRows->addRow(tr("Font"), themeFontCombo_);
    themeMonoFontCombo_ = font_list(tr("Default (mononoki)"), true);
    themeMonoFontCombo_->setToolTip(tr("The monospaced font of title bars"));
    connect(themeMonoFontCombo_, &QComboBox::activated, this, &SettingsWindow::previewTheme);
    appearanceRows->addRow(tr("Monospaced font"), themeMonoFontCombo_);
    themeRadiusSpin_ = new QSpinBox(appearance);
    themeRadiusSpin_->setRange(0, std::numeric_limits<int>::max());
    themeRadiusSpin_->setSuffix(tr(" px"));
    connect(themeRadiusSpin_, &QSpinBox::valueChanged, this, &SettingsWindow::previewTheme);
    appearanceRows->addRow(tr("Corner radius"), themeRadiusSpin_);
    auto* transparencyRow = new QHBoxLayout();
    themeTransparencySpin_ = new QSpinBox(appearance);
    themeTransparencySpin_->setRange(0, 100);
    themeTransparencySpin_->setSuffix(tr(" %"));
    transparencyRow->addWidget(themeTransparencySpin_);
    transparencyRow->addSpacing(12);
    themeBlurCheck_ = new QCheckBox(tr("Blur"), appearance);
    transparencyRow->addWidget(themeBlurCheck_);
    transparencyRow->addStretch();
    appearanceRows->addRow(tr("Background transparency"), transparencyRow);
    themeElementOpacitySpin_ = new QSpinBox(appearance);
    themeElementOpacitySpin_->setRange(0, 100);
    themeElementOpacitySpin_->setSuffix(tr(" %"));
    themeElementOpacitySpin_->setValue(100);
    appearanceRows->addRow(tr("Element opacity"), themeElementOpacitySpin_);
    connect(themeTransparencySpin_, &QSpinBox::valueChanged, this, &SettingsWindow::previewTheme);
    connect(themeBlurCheck_, &QCheckBox::toggled, this, &SettingsWindow::previewTheme);
    connect(themeElementOpacitySpin_, &QSpinBox::valueChanged, this, &SettingsWindow::previewTheme);
    glowSpin_ = new QSpinBox(appearance);
    glowSpin_->setRange(0, 200);
    glowSpin_->setSuffix(tr(" %"));
    glowSpin_->setSpecialValueText(tr("Off"));
    glowSpin_->setValue(100);
    connect(glowSpin_, &QSpinBox::valueChanged, this, [this](int percent) {
        set_glow_strength(percent / 100.0);
        previewLogo();
    });
    appearanceRows->addRow(tr("Logo glow"), glowSpin_);
    welcomeLayoutCombo_ = new QComboBox(appearance);
    welcomeLayoutCombo_->addItem(tr("Compact"), QStringLiteral("compact"));
    for (const auto& [name, layout] : {std::pair{tr("Large: Sidebar"), "large-sidebar"},
                                       {tr("Large: Banner"), "large-banner"},
                                       {tr("Large: Tiles"), "large-tiles"},
                                       {tr("Medium: Split"), "medium-split"},
                                       {tr("Medium: Banner"), "medium-banner"},
                                       {tr("Medium: Tiles"), "medium-tiles"},
                                       {tr("Medium: List"), "medium-list"},
                                       {tr("Small: Tower"), "small-tower"},
                                       {tr("Small: Card"), "small-card"},
                                       {tr("Small: Strip"), "small-strip"},
                                       {tr("Small: Tiles"), "small-tiles"},
                                       {tr("Small: Side by side"), "small-side"}}) {
        welcomeLayoutCombo_->addItem(name, QString::fromLatin1(layout));
    }
    welcomeLayoutCombo_->setToolTip(tr("The design of Stud's welcome screen"));
    appearanceRows->addRow(tr("Welcome screen"), welcomeLayoutCombo_);
    slideshowBlurSpin_ = new QSpinBox(appearance);
    slideshowBlurSpin_->setRange(0, std::numeric_limits<int>::max());
    slideshowBlurSpin_->setSuffix(tr(" px"));
    slideshowBlurSpin_->setSpecialValueText(tr("Off"));
    slideshowBlurSpin_->setToolTip(tr("Blurs the screenshots on the welcome and loading screens"));
    connect(slideshowBlurSpin_, &QSpinBox::valueChanged, this, &SettingsWindow::previewTheme);
    slideshowGradientCombo_ = new QComboBox(appearance);
    for (const auto& [name, from] : {std::pair{tr("None"), "none"},
                                     {tr("From the top"), "top"},
                                     {tr("From the bottom"), "bottom"},
                                     {tr("From the left"), "left"},
                                     {tr("From the right"), "right"},
                                     {tr("From the top left"), "top-left"},
                                     {tr("From the top right"), "top-right"},
                                     {tr("From the bottom left"), "bottom-left"},
                                     {tr("From the bottom right"), "bottom-right"},
                                     {tr("From every edge"), "edges"}}) {
        slideshowGradientCombo_->addItem(name, QString::fromLatin1(from));
    }
    slideshowGradientCombo_->setToolTip(tr("The page colour over the screenshots"));
    connect(slideshowGradientCombo_, &QComboBox::activated, this, &SettingsWindow::previewTheme);
    slideshowGradientSpin_ = new QSpinBox(appearance);
    slideshowGradientSpin_->setRange(0, 100);
    slideshowGradientSpin_->setSuffix(tr(" %"));
    slideshowGradientSpin_->setValue(80);
    slideshowGradientSpin_->setToolTip(tr("How strong the gradient is"));
    connect(slideshowGradientSpin_, &QSpinBox::valueChanged, this, &SettingsWindow::previewTheme);
    auto* gradientRow = new QHBoxLayout();
    gradientRow->addWidget(slideshowGradientCombo_);
    gradientRow->addWidget(slideshowGradientSpin_);
    gradientRow->addStretch();
    auto* screenshotsRow = new QHBoxLayout();
    screenshotsButton_ = new QPushButton(mono_icon("folder-open", QStyle::SP_DirOpenIcon), QString(), appearance);
    connect(screenshotsButton_, &QPushButton::clicked, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Screenshots folder"), screenshots::folder(screenshotsFolder_.toStdString()));
        if (!folder.isEmpty()) setScreenshotsFolder(folder);
    });
    screenshotsRow->addWidget(screenshotsButton_);
    auto* screenshotsReset = new QToolButton(appearance);
    screenshotsReset->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
    screenshotsReset->setToolTip(tr("Pictures/Roblox"));
    connect(screenshotsReset, &QToolButton::clicked, this, [this] { setScreenshotsFolder(QString()); });
    screenshotsRow->addWidget(screenshotsReset);
    screenshotsRow->addStretch();
    appearanceRows->addRow(tr("Screenshots folder"), screenshotsRow);
    appearanceRows->addRow(tr("Screenshot blur"), slideshowBlurSpin_);
    appearanceRows->addRow(tr("Screenshot gradient"), gradientRow);
    loadingLayoutCombo_ = new QComboBox(appearance);
    loadingLayoutCombo_->addItem(tr("Square"), QStringLiteral("square"));
    for (const auto& [name, layout] : {std::pair{tr("Wide"), "wide"},
                                       {tr("Stud by stud"), "studs"},
                                       {tr("Ring"), "ring"},
                                       {tr("Tall card"), "tall"},
                                       {tr("Baseplate"), "baseplate"},
                                       {tr("Splash"), "splash"},
                                       {tr("Screenshot"), "picture"},
                                       {tr("Steps"), "steps"},
                                       {tr("Strip"), "strip"},
                                       {tr("Corner note"), "corner"}}) {
        loadingLayoutCombo_->addItem(name, QString::fromLatin1(layout));
    }
    auto* loadingRow = new QHBoxLayout();
    loadingRow->addWidget(loadingLayoutCombo_);
    auto* loadingPreview = new QPushButton(tr("Preview"), appearance);
    connect(loadingPreview, &QPushButton::clicked, this, [this] { preview_loading_screen(selected_data(loadingLayoutCombo_), selected_data(loadingPositionCombo_)); });
    loadingRow->addWidget(loadingPreview);
    loadingRow->addStretch();
    appearanceRows->addRow(tr("Loading screen"), loadingRow);
    loadingPositionCombo_ = new QComboBox(appearance);
    for (const auto& [name, position] : {std::pair{tr("Centre"), "center"}, {tr("Top"), "top"}, {tr("Bottom"), "bottom"}, {tr("Top left"), "top-left"},
                                         {tr("Top right"), "top-right"}, {tr("Bottom left"), "bottom-left"}, {tr("Bottom right"), "bottom-right"}}) {
        loadingPositionCombo_->addItem(name, QString::fromLatin1(position));
    }
    loadingPositionCombo_->setToolTip(tr("Where on the display the loading screen shows"));
    appearanceRows->addRow(tr("Loading screen position"), loadingPositionCombo_);
    // Wayland has no place for a window to choose, unless the desktop offers layers (GNOME does not).
    appearanceRows->setRowVisible(loadingPositionCombo_, can_place_loading_screen());
    settingsLayoutCombo_ = new QComboBox(appearance);
    for (const auto& [name, layout] : {std::pair{tr("Grouped sidebar"), "grouped"},
                                       {tr("Classic"), "classic"},
                                       {tr("Tabs and two columns"), "tabs"},
                                       {tr("Tiles"), "tiles"},
                                       {tr("One long page"), "page"},
                                       {tr("Folding sections"), "folds"}}) {
        settingsLayoutCombo_->addItem(name, QString::fromLatin1(layout));
    }
    settingsLayoutCombo_->setToolTip(tr("The layout of this window"));
    appearanceRows->addRow(tr("Settings window"), settingsLayoutCombo_);
    themeScrollbarCombo_ = new QComboBox(appearance);
    for (const auto& [name, look] : {std::pair{tr("Bar"), "bar"},
                                     {tr("Thin"), "thin"},
                                     {tr("Track"), "track"},
                                     {tr("Accent"), "accent"},
                                     {tr("Raised"), "raised"}}) {
        themeScrollbarCombo_->addItem(name, QString::fromLatin1(look));
    }
    connect(themeScrollbarCombo_, &QComboBox::activated, this, &SettingsWindow::previewTheme);
    appearanceRows->addRow(tr("Scrollbars"), themeScrollbarCombo_);
    same_width({themeModeCombo_, themeParallaxSpeedSpin_, themeOverlaySpin_, themeBackgroundBlurSpin_, themeOverlayTextureSpin_, themeBackgroundCombo_, themeRadiusSpin_, themeTransparencySpin_,
                themeElementOpacitySpin_, glowSpin_, loadingLayoutCombo_, loadingPositionCombo_, themeScrollbarCombo_, welcomeLayoutCombo_, settingsLayoutCombo_, slideshowBlurSpin_, slideshowGradientCombo_});
    buildSharedThemesCard(parts[0]);
    buildSoundsCard(parts[5]);
    parts[0]->addWidget(appearance);
    buildColoursCard(parts[1]);
    buildGradientsCard(parts[1]);

    // ---- What moves in Stud's windows ------------------------------------
    auto* motion = new QGroupBox(tr("Animations"), this);
    auto* motionRows = new QFormLayout(motion);
    motionRows->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    const auto choice = [this, motion](QComboBox*& combo, const QList<std::pair<QString, QString>>& options) {
        combo = new QComboBox(motion);
        for (const auto& [name, value] : options) combo->addItem(name, value);
        connect(combo, &QComboBox::activated, this, &SettingsWindow::previewTheme);
        return combo;
    };
    motionRows->addRow(tr("Grid and studs"), choice(themeMotionCombo_, {{tr("None"), QStringLiteral("none")},
                                                                        {tr("Drift"), QStringLiteral("drift")},
                                                                        {tr("Lights"), QStringLiteral("lights")},
                                                                        {tr("Twinkle"), QStringLiteral("twinkle")}}));
    motionRows->addRow(tr("Window border"), choice(themeBorderCombo_, {{tr("None"), QStringLiteral("none")},
                                                                       {tr("Rainbow"), QStringLiteral("rainbow")},
                                                                       {tr("Chase"), QStringLiteral("chase")},
                                                                       {tr("Pulse"), QStringLiteral("pulse")}}));
    motionRows->addRow(tr("Button hover"), choice(themeHoverCombo_, {{tr("Fade"), QStringLiteral("fade")},
                                                                     {tr("Sweep"), QStringLiteral("sweep")},
                                                                     {tr("Sink"), QStringLiteral("sink")},
                                                                     {tr("Outline"), QStringLiteral("outline")},
                                                                     {tr("Still outline"), QStringLiteral("outline-still")},
                                                                     {tr("None"), QStringLiteral("none")}}));
    motionRows->addRow(tr("Progress bar"), choice(themeProgressCombo_, {{tr("Sweep"), QStringLiteral("sweep")},
                                                                        {tr("Stripes"), QStringLiteral("stripes")},
                                                                        {tr("Blocks"), QStringLiteral("blocks")},
                                                                        {tr("Pulse"), QStringLiteral("pulse")}}));
    auto* example = new QProgressBar(motion);
    example->setRange(0, 0);
    example->setTextVisible(false);
    example->setFixedHeight(theme::layout_unit() / 2);
    motionRows->addRow(QString(), example);
    motionRows->addRow(tr("Settings pages"), choice(themeTransitionCombo_, {{tr("Fade"), QStringLiteral("fade")},
                                                                            {tr("Slide"), QStringLiteral("slide")},
                                                                            {tr("None"), QStringLiteral("none")}}));
    same_width({themeMotionCombo_, themeBorderCombo_, themeHoverCombo_, themeProgressCombo_, themeTransitionCombo_, example});
    parts[2]->addWidget(motion);

    // ---- Stud's own windows: corners, title bar, shadows, outlines ------
    auto* windows = new QGroupBox(tr("Windows"), this);
    auto* windowRows = new QFormLayout(windows);
    windowRows->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    const auto number = [this, windows](QSpinBox*& spin, int top, const QString& suffix) {
        spin = new QSpinBox(windows);
        spin->setRange(0, top);
        spin->setSuffix(suffix);
        connect(spin, &QSpinBox::valueChanged, this, &SettingsWindow::previewTheme);
        return spin;
    };
    windowRows->addRow(tr("Corner radius"), number(themeWindowRadiusSpin_, std::numeric_limits<int>::max(), tr(" px")));
    themeTitleBarCombo_ = new QComboBox(windows);
    themeTitleBarCombo_->addItem(tr("Standard"), QStringLiteral("standard"));
    themeTitleBarCombo_->addItem(tr("Compact"), QStringLiteral("compact"));
    connect(themeTitleBarCombo_, &QComboBox::activated, this, &SettingsWindow::previewTheme);
    windowRows->addRow(tr("Title bar"), themeTitleBarCombo_);
    // The compact bar's three buttons: one small swatch each, then one reset for all three.
    auto* buttonsRow = new QHBoxLayout();
    const QString buttonNames[3] = {tr("Close"), tr("Minimise"), tr("Maximise")};
    for (int i = 0; i < 3; ++i) {
        auto* button = themeTitleButtons_[i] = new QToolButton(windows);
        button->setToolTip(buttonNames[i]);
        connect(button, &QToolButton::clicked, this, [this, i, name = buttonNames[i]] {
            const QColor picked = QColorDialog::getColor(themeTitleColours_[i].isValid() ? themeTitleColours_[i] : theme::kAccent, this, name);
            if (!picked.isValid()) return;
            themeTitleColours_[i] = picked;
            previewTheme();
        });
        buttonsRow->addWidget(button);
    }
    auto* buttonsReset = themeTitleReset_ = new QToolButton(windows);
    buttonsReset->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
    buttonsReset->setToolTip(tr("Back to the default"));
    connect(buttonsReset, &QToolButton::clicked, this, [this] {
        for (QColor& colour : themeTitleColours_) colour = QColor();
        previewTheme();
    });
    buttonsRow->addWidget(buttonsReset);
    buttonsRow->addStretch();
    windowRows->addRow(tr("Title bar buttons"), buttonsRow);
    windowRows->addRow(tr("Title bar opacity"), number(themeTitleOpacitySpin_, 100, tr(" %")));
    {
        // Not a change: previewTheme would read controls not made yet.
        const QSignalBlocker quiet(themeTitleOpacitySpin_);
        themeTitleOpacitySpin_->setValue(100);
    }
    windowRows->addRow(tr("Shadow blur"), number(themeShadowBlurSpin_, std::numeric_limits<int>::max(), tr(" px")));
    windowRows->addRow(tr("Shadow opacity"), number(themeShadowOpacitySpin_, 100, tr(" %")));
    {
        // Not a change: previewTheme would read controls not made yet.
        const QSignalBlocker quiet(themeShadowOpacitySpin_);
        themeShadowOpacitySpin_->setValue(100);
    }
    themeOutlinesCheck_ = new QCheckBox(windows);
    themeOutlinesCheck_->setChecked(true);
    connect(themeOutlinesCheck_, &QCheckBox::toggled, this, &SettingsWindow::previewTheme);
    windowRows->addRow(tr("Outlines"), themeOutlinesCheck_);
    same_width({themeWindowRadiusSpin_, themeTitleBarCombo_, themeTitleOpacitySpin_, themeShadowBlurSpin_, themeShadowOpacitySpin_});
    parts[3]->addWidget(windows);
    themeControls_.append({themeModeCombo_, themeToneButton_, themeToneSystem_, themeToneRainbow_, themeAccentButton_,
                      themeAccentSystem_, themeAccentRainbow_, themeBackgroundCombo_, backgroundChoose,
                      themeBackgroundFitCombo_, themeRadiusSpin_, themeTransparencySpin_, themeBlurCheck_,
                      themeElementOpacitySpin_, themeOverlaySpin_, themeScrollbarCombo_, slideshowBlurSpin_, slideshowGradientCombo_, slideshowGradientSpin_, settingsLayoutCombo_, themeParallax_, themeParallaxSpeedSpin_, themeOverlayTextureSpin_, overlayTexture, overlayTextureReset, themeSnowCheck_, themeFontCombo_, themeMonoFontCombo_, motion, windows});

    // ---- The spinning stud (cube.h) -------------------------------------
    auto* stud = new QGroupBox(tr("Stud"), this);
    auto* studRow = new QHBoxLayout(stud);
    auto* preview = new CubeView(stud);
    preview->setFixedSize(104, 104);
    studRow->addWidget(preview, 0, Qt::AlignTop);
    auto* studRows = new QFormLayout();
    studRows->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    studRow->addLayout(studRows, 1);

    auto* textureRow = new QHBoxLayout();
    studTextureCombo_ = new QComboBox(stud);
    studTextureCombo_->addItem(tr("Default"), QStringLiteral("default"));
    studTextureCombo_->addItem(tr("Theme"), QStringLiteral("theme"));
    studTextureCombo_->addItem(tr("Custom"), QStringLiteral("custom"));
    studTextureCombo_->addItem(tr("Random"), QStringLiteral("random"));
    textureRow->addWidget(studTextureCombo_);
    auto* choose = new QPushButton(tr("Choose picture"), stud);
    textureRow->addWidget(choose);
    auto* folder = new QPushButton(tr("Open folder"), stud);
    folder->setToolTip(stud_textures_dir());
    textureRow->addWidget(folder);
    textureRow->addStretch();
    studRows->addRow(tr("Texture"), textureRow);
    studTextureState_ = new QLabel(stud);
    studTextureState_->setWordWrap(true);
    studTextureState_->setObjectName(QStringLiteral("gridRowSubtitle"));
    studTextureState_->setTextFormat(Qt::PlainText);
    studRows->addRow(QString(), studTextureState_);

    auto* corners = new QHBoxLayout();
    corners->setSpacing(2);
    for (size_t i = 0; i < studCornerButtons_.size(); ++i) {
        auto* button = new QToolButton(stud);
        button->setToolTip(tr("Corner %1").arg(i + 1));
        connect(button, &QToolButton::clicked, this, [this, i] {
            const QColor now = studCorners_[i].isValid() ? studCorners_[i] : default_cube_colours()[i];
            const QColor picked = QColorDialog::getColor(now, this, tr("Corner %1").arg(i + 1));
            if (!picked.isValid()) return;
            studCorners_[i] = picked;
            previewStud();
        });
        studCornerButtons_[i] = button;
        corners->addWidget(button);
    }
    auto* ownColours = new QToolButton(stud);
    ownColours->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
    ownColours->setToolTip(tr("Default colours"));
    connect(ownColours, &QToolButton::clicked, this, [this] {
        studCorners_ = {};
        previewStud();
    });
    corners->addWidget(ownColours);
    corners->addStretch();
    studGradientCheck_ = new QCheckBox(stud);
    connect(studGradientCheck_, &QCheckBox::toggled, this, [this](bool on) {
        themeGradients_["stud"] = on;
        previewStud();
    });
    studRows->addRow(tr("Gradient"), studGradientCheck_);
    studRows->addRow(tr("Colours"), corners);

    studAnimationCombo_ = new QComboBox(stud);
    studAnimationCombo_->addItem(tr("Spin"), QStringLiteral("spin"));
    studAnimationCombo_->addItem(tr("Side spin"), QStringLiteral("side-spin"));
    studAnimationCombo_->addItem(tr("Inverted spin"), QStringLiteral("inverted-spin"));
    studAnimationCombo_->addItem(tr("Up spin"), QStringLiteral("up-spin"));
    studAnimationCombo_->addItem(tr("Down spin"), QStringLiteral("down-spin"));
    studAnimationCombo_->addItem(tr("Diagonal spin"), QStringLiteral("diagonal-spin"));
    studAnimationCombo_->addItem(tr("Rubik's cube"), QStringLiteral("rubiks-cube"));
    studAnimationCombo_->addItem(tr("Swing"), QStringLiteral("swing"));
    studRows->addRow(tr("Animation"), studAnimationCombo_);

    // No maximum: a spin box needs one, a validator doesn't.
        // Times the usual speed: below 1 is slow motion, and there is no upper limit.
    studSpeedEdit_ = new QDoubleSpinBox(stud);
    studSpeedEdit_->setRange(0, std::numeric_limits<float>::max());
    studSpeedEdit_->setDecimals(2);
    studSpeedEdit_->setSingleStep(0.1);
    studSpeedEdit_->setValue(1);
    studSpeedEdit_->setMaximumWidth(fontMetrics().horizontalAdvance(QStringLiteral("0000000000")) + 30);
    auto* speedRow = new QHBoxLayout();
    speedRow->addWidget(studSpeedEdit_);
    speedRow->addStretch();
    studRows->addRow(tr("Speed"), speedRow);
    studBlendCombo_ = new QComboBox(stud);
    studBlendCombo_->addItem(tr("Overlay"), QStringLiteral("overlay"));
    studBlendCombo_->addItem(tr("Normal"), QStringLiteral("normal"));
    studBlendCombo_->addItem(tr("Multiply"), QStringLiteral("multiply"));
    studBlendCombo_->addItem(tr("Screen"), QStringLiteral("screen"));
    studBlendCombo_->addItem(tr("Soft light"), QStringLiteral("soft-light"));
    connect(studBlendCombo_, &QComboBox::activated, this, &SettingsWindow::previewStud);
    studRows->addRow(tr("Picture blending"), studBlendCombo_);
    studDepthCheck_ = new QCheckBox(tr("Depth"), stud);
    studRows->addRow(QString(), studDepthCheck_);
    studRadiusSpin_ = new QSpinBox(stud);
    studRadiusSpin_->setRange(0, 100);
    studRadiusSpin_->setSuffix(tr(" %"));
    studRows->addRow(tr("Corner radius"), studRadiusSpin_);
    same_width({studTextureCombo_, studAnimationCombo_, studSpeedEdit_, studBlendCombo_, studRadiusSpin_});
    // QFormLayout puts a label at the top of a field that is a layout; as tall as its field and
    // centred in it, each label sits level with its controls.
    for (int row = 0; row < studRows->rowCount(); ++row) {
        auto* label = qobject_cast<QLabel*>(
            studRows->itemAt(row, QFormLayout::LabelRole) ? studRows->itemAt(row, QFormLayout::LabelRole)->widget()
                                                          : nullptr);
        QLayoutItem* field = studRows->itemAt(row, QFormLayout::FieldRole);
        if (label == nullptr || field == nullptr) continue;
        label->setMinimumHeight(field->sizeHint().height());
        label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }
    parts[4]->addWidget(stud);

    // ---- The title (logo.h) ----------------------------------------------
    auto* titleBox = new QGroupBox(tr("Title"), this);
    auto* titleRow = new QHBoxLayout(titleBox);
    titleRow->addWidget(new LogoView(220, false, titleBox), 0, Qt::AlignVCenter);
    auto* titleRows = new QFormLayout();
    titleRows->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    titleRow->addLayout(titleRows, 1);
    const auto reset_button = [this, titleBox](const QString& tip, std::function<void()> reset) {
        auto* button = new QToolButton(titleBox);
        button->setIcon(mono_icon("edit-undo", QStyle::SP_DialogResetButton));
        button->setToolTip(tip);
        connect(button, &QToolButton::clicked, this, [this, reset] {
            reset();
            previewLogo();
        });
        return button;
    };

    auto* textRow = new QHBoxLayout();
    logoTextButton_ = new QToolButton(titleBox);
    logoTextButton_->setToolTip(tr("Pick a colour"));
    connect(logoTextButton_, &QToolButton::clicked, this, [this] {
        const QColor picked = QColorDialog::getColor(logoText_.isValid() ? logoText_ : default_logo_look().text,
                                                     this, tr("Text colour"));
        if (!picked.isValid()) return;
        logoText_ = picked;
        previewLogo();
    });
    textRow->addWidget(logoTextButton_);
    textRow->addWidget(reset_button(tr("Back to the default"), [this] { logoText_ = QColor(); }));
    textRow->addStretch();
    titleRows->addRow(tr("Text colour"), textRow);

    auto* outlineRow = new QHBoxLayout();
    outlineRow->setSpacing(2);
    const LogoLook ownLogo = default_logo_look();
    logoStops_.assign(ownLogo.outline.size(), QColor());
    for (size_t i = 0; i < ownLogo.outline.size(); ++i) {
        auto* button = new QToolButton(titleBox);
        button->setToolTip(tr("Colour %1").arg(i + 1));
        connect(button, &QToolButton::clicked, this, [this, i] {
            const QColor now = logoStops_[i].isValid() ? logoStops_[i] : default_logo_look().outline[i];
            const QColor picked = QColorDialog::getColor(now, this, tr("Outline colour %1").arg(i + 1));
            if (!picked.isValid()) return;
            logoStops_[i] = picked;
            previewLogo();
        });
        logoStopButtons_.push_back(button);
        outlineRow->addWidget(button);
    }
    outlineRow->addWidget(reset_button(tr("Back to the default"),
                                       [this] { std::fill(logoStops_.begin(), logoStops_.end(), QColor()); }));
    outlineRow->addStretch();
    logoGradientCheck_ = new QCheckBox(titleBox);
    connect(logoGradientCheck_, &QCheckBox::toggled, this, [this](bool on) {
        themeGradients_["title"] = on;
        previewLogo();
    });
    titleRows->addRow(tr("Outline gradient"), logoGradientCheck_);
    titleRows->addRow(tr("Outline colours"), outlineRow);
    logoWaveCheck_ = new QCheckBox(tr("Animate"), titleBox);
    connect(logoWaveCheck_, &QCheckBox::toggled, this, &SettingsWindow::previewLogo);
    titleRows->addRow(QString(), logoWaveCheck_);
    for (int row = 0; row < titleRows->rowCount(); ++row) {
        QLayoutItem* label = titleRows->itemAt(row, QFormLayout::LabelRole);
        QLayoutItem* field = titleRows->itemAt(row, QFormLayout::FieldRole);
        if (label == nullptr || field == nullptr || qobject_cast<QLabel*>(label->widget()) == nullptr) continue;
        label->widget()->setMinimumHeight(field->sizeHint().height());
        static_cast<QLabel*>(label->widget())->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }
    parts[4]->addWidget(titleBox);

    // ---- Quotes ----------------------------------------------------------
    auto* quotes = new QGroupBox(tr("Quotes"), this);
    auto* quoteRows = new QFormLayout(quotes);
    quoteRows->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    const auto own_quotes = [quotes](QPlainTextEdit*& edit) {
        edit = new QPlainTextEdit(quotes);
        edit->setPlaceholderText(tr("One a line"));
        edit->setTabChangesFocus(true);
        edit->setFixedHeight(edit->fontMetrics().lineSpacing() * 5);
        return edit;
    };
    quoteRows->addRow(tr("Welcome screen"), own_quotes(welcomeQuotesEdit_));
    quoteRows->addRow(tr("Loading screen"), own_quotes(loadingQuotesEdit_));
    onlyOwnQuotesCheck_ = new QCheckBox(quotes);
    onlyOwnQuotesCheck_->setToolTip(tr("Leave out the default quotes"));
    quoteRows->addRow(tr("Only custom quotes"), onlyOwnQuotesCheck_);
    parts[4]->addWidget(quotes);
    for (QVBoxLayout* part : parts) part->addStretch();

    connect(studTextureCombo_, &QComboBox::currentIndexChanged, this, &SettingsWindow::previewStud);
    connect(studAnimationCombo_, &QComboBox::currentIndexChanged, this, &SettingsWindow::previewStud);
    connect(studSpeedEdit_, &QDoubleSpinBox::valueChanged, this, &SettingsWindow::previewStud);
    connect(studDepthCheck_, &QCheckBox::toggled, this, &SettingsWindow::previewStud);
    connect(studRadiusSpin_, &QSpinBox::valueChanged, this, &SettingsWindow::previewStud);
    connect(folder, &QPushButton::clicked, this, [] {
        QDir().mkpath(stud_textures_dir());
        open_location(QUrl::fromLocalFile(stud_textures_dir()));
    });
    connect(choose, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, tr("Stud texture"), QString(),
                                                          tr("Pictures (*.png *.jpg *.jpeg *.webp *.bmp)"));
        if (file.isEmpty()) return;
        // Into the textures folder, so the stud keeps it if the original moves.
        const QDir dir(stud_textures_dir());
        QDir().mkpath(dir.path());
        const QFileInfo source(file);
        QString name = source.fileName();
        for (int n = 2; QFileInfo::exists(dir.filePath(name)) && source.absoluteFilePath() != dir.filePath(name); ++n) {
            name = QStringLiteral("%1-%2.%3").arg(source.completeBaseName()).arg(n).arg(source.suffix());
        }
        if (source.absoluteFilePath() != dir.filePath(name) && !QFile::copy(file, dir.filePath(name))) {
            studTextureState_->setText(tr("Could not copy %1 into %2.").arg(source.fileName(), dir.path()));
            return;
        }
        studTextureFile_ = name;
        select_data(studTextureCombo_, "custom");
        previewStud();
    });
}

// The chosen colours on the About page's title and on the buttons that pick them.
void SettingsWindow::previewLogo() {
    LogoLook look;
    look.text = logoText_;
    look.outline = logoStops_;
    look.wave = logoWaveCheck_->isChecked();
    look.gradient = logoGradientCheck_->isChecked();
    set_logo_look(look);

    const LogoLook own = default_logo_look();
    const int side = theme::layout_unit();
    QPixmap colour(side, side);
    colour.fill(logoText_.isValid() ? logoText_ : own.text);
    logoTextButton_->setIcon(QIcon(colour));
    for (size_t i = 0; i < logoStopButtons_.size(); ++i) {
        colour.fill(logoStops_[i].isValid() ? logoStops_[i] : own.outline[i]);
        logoStopButtons_[i]->setIcon(QIcon(colour));
    }
}

void SettingsWindow::previewStud() {
    CubeLook look;
    look.texture = studTextureCombo_->currentData().toString();
    if (!studTextureFile_.isEmpty()) look.file = stud_textures_dir() + QLatin1Char('/') + studTextureFile_;
    look.corners = studCorners_;
    look.gradient = studGradientCheck_->isChecked();
    look.animation = studAnimationCombo_->currentData().toString();
    look.speed = studSpeedEdit_->value();
    look.blend = studBlendCombo_->currentData().toString();
    look.depth = studDepthCheck_->isChecked();
    look.radius = studRadiusSpin_->value() / 100.0;
    set_cube_look(look);

    const auto own = default_cube_colours();
    const int side = theme::layout_unit();
    for (size_t i = 0; i < studCornerButtons_.size(); ++i) {
        QPixmap colour(side, side);
        colour.fill(studCorners_[i].isValid() ? studCorners_[i] : own[i]);
        studCornerButtons_[i]->setIcon(QIcon(colour));
    }
    if (look.texture == QLatin1String("custom")) {
        studTextureState_->setText(studTextureFile_.isEmpty() ? tr("Choose a picture.") : studTextureFile_);
    } else if (look.texture == QLatin1String("random")) {
        const int pngs = int(QDir(stud_textures_dir())
                                 .entryList({QStringLiteral("*.png"), QStringLiteral("*.PNG")}, QDir::Files)
                                 .size());
        studTextureState_->setText(pngs == 0 ? tr("No PNG in the textures folder yet.")
                                             : tr("%n PNG(s) in the textures folder.", nullptr, pngs));
    } else if (look.texture == QLatin1String("theme")) {
        studTextureState_->setText(tr("No theme includes a stud yet."));
    } else {
        studTextureState_->clear();
    }
}

}  // namespace stud::ui
