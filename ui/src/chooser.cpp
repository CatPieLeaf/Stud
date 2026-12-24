#include "quotes.h"
#include "carousel.h"
#include "history.h"
#include "screenshots.h"
#include "theme.h"
#include "theme_store.h"
#include "title_bar.h"
#include "project_links.h"
#include "mono_icon.h"
#include "chooser.h"
#include "command_warning.h"

#include "cube.h"
#include "glow.h"
#include "logo.h"
#include "cube_view.h"
#include "gpu_enum.h"
#include "settings_window.h"
#include "update_check.h"
#include "stud/settings.h"

#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QCoreApplication>
#include <QEventLoop>
#include <QFrame>
#include <QScreen>
#include <QDate>
#include <QGroupBox>
#include <QProcess>
#include <QRandomGenerator>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPushButton>
#include <QHash>
#include <QScrollBar>
#include <QSet>
#include <QTextBrowser>
#include <QStyle>
#include <QTimer>
#include <QTransform>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>

namespace stud::ui {

namespace {

QIcon icon_of(client::Product product) {
    return QIcon(product == client::Product::Studio ? QStringLiteral(":/studblu.png")
                                                    : QStringLiteral(":/studred.png"));
}

// The title swaying with the spinning stud fixed in front and an occasional shine.
class Emblem : public QWidget {
public:
    Emblem(int cube, int title, int overlap, QWidget* parent) : QWidget(parent), cube_size_(cube) {
        // One scale, fixed at creation, so later DPI changes don't resize the images.
        const qreal ratio = devicePixelRatioF();
        logo_ = logo_image(title, ratio);
        logo_generation_ = logo_generation();
        title_width_ = title;
        ratio_ = ratio;
        const QSizeF size = logo_.deviceIndependentSize();

        anchor_ = QPointF(-(size.width() / 2.0 + cube / 2.0 - overlap), 0.0);
        const double tilt = kSwayDegrees * std::numbers::pi / 180.0;
        const double title_w = size.width() * std::cos(tilt) + size.height() * std::sin(tilt);
        const double title_h = size.width() * std::sin(tilt) + size.height() * std::cos(tilt);
        const double travel = std::abs(anchor_.x()) * std::sin(tilt);
        const int width = int(cube - overlap + title_w) + 2 + 2 * kGlowReach;
        const int height = int(std::max(cube + 2 * travel, title_h)) + 2 + 2 * kGlowReach;
        setFixedSize(width, height);
        pivot_ = QPointF(width - kGlowReach - title_w / 2.0 - 1, height / 2.0);

        clock_.start();
        next_shine_ = next_shine_after(0);
        frames_.setInterval(16);
        connect(&frames_, &QTimer::timeout, this, [this] { step(); });
        step();
    }

    void on_click(std::function<void()> clicked) {
        clicked_ = std::move(clicked);
        setMouseTracking(true);
    }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && clicked_ && over_drawing(event->position())) clicked_();
        QWidget::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (clicked_) setCursor(over_drawing(event->position()) ? Qt::PointingHandCursor : Qt::ArrowCursor);
        QWidget::mouseMoveEvent(event);
    }

    // Frames only while it can be seen.
    void showEvent(QShowEvent* event) override {
        frames_.start();
        QWidget::showEvent(event);
    }
    void hideEvent(QHideEvent* event) override {
        frames_.stop();
        QWidget::hideEvent(event);
    }

    void paintEvent(QPaintEvent*) override {
        // Same size, new colours, when Settings saves another look for the title.
        if (logo_generation_ != logo_generation()) {
            logo_generation_ = logo_generation();
            logo_ = logo_image(title_width_, ratio_);
        }
        QImage frame = logo_;
        const double t = seconds() - shine_start_;
        if (shining_ && t >= 0.0 && t <= kShineSeconds) {
            // A soft white band, screened over the title's pixels, sweeping top right to bottom left.
            const QSizeF size = logo_.deviceIndependentSize();
            QImage band(frame.size(), QImage::Format_ARGB32_Premultiplied);
            band.setDevicePixelRatio(frame.devicePixelRatio());
            band.fill(Qt::transparent);
            {
                QPainter shine(&band);
                shine.setRenderHint(QPainter::Antialiasing);
                const double travel = size.width() + size.height();
                const double along = t / kShineSeconds * (travel + 2 * size.height()) - size.height();
                const QPointF centre(size.width() - along * size.width() / travel,
                                     along * size.height() / travel);
                const QPointF dir(size.height(), size.height());
                for (const auto& [width, alpha] : {std::pair{kShineWidth, 70}, std::pair{kShineWidth * 0.6, 140},
                                                   std::pair{kShineWidth * 0.3, 230}}) {
                    shine.setPen(QPen(QColor(255, 255, 255, alpha), width, Qt::SolidLine, Qt::FlatCap));
                    shine.drawLine(centre - dir, centre + dir);
                }
                shine.setCompositionMode(QPainter::CompositionMode_DestinationIn);
                shine.drawImage(QPointF(0, 0), logo_);
            }
            QPainter blend(&frame);
            blend.setCompositionMode(QPainter::CompositionMode_Screen);
            blend.drawImage(QPointF(0, 0), band);
        }
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.translate(pivot_);
        painter.rotate(angle_);
        const QSizeF size = logo_.deviceIndependentSize();
        const QRectF title(QPointF(-size.width() / 2.0, -size.height() / 2.0), size);
        const QRectF cube(anchor_.x() - cube_size_ / 2.0, anchor_.y() - cube_size_ / 2.0, cube_size_, cube_size_);
        const double now = seconds();
        draw_glow(painter, title.united(cube), kGlowReach, [&](QPainter& p) {
            p.drawImage(title, frame);
            draw_cube(p, cube, now);
        });
        painter.drawImage(title.topLeft(), frame);
        draw_cube(painter, cube, now);
    }

private:
    static constexpr double kSwayDegrees = 3.0;
    static constexpr double kPeriodSeconds = 4.0;
    static constexpr double kShineSeconds = 0.8;
    static constexpr double kShineWidth = 10.0;
    // Randomised interval.
    static constexpr int kShineEveryMinMs = 4000;
    static constexpr int kShineEveryMaxMs = 10000;

    double seconds() const { return double(clock_.elapsed()) / 1000.0; }

    // Whether `at` lands on the cube or on a visible pixel of the title, as the
    // last frame painted them, sway included.
    bool over_drawing(QPointF at) const {
        const QPointF local = QTransform().translate(pivot_.x(), pivot_.y()).rotate(angle_).inverted().map(at);
        if (QRectF(anchor_.x() - cube_size_ / 2.0, anchor_.y() - cube_size_ / 2.0, cube_size_, cube_size_)
                .contains(local)) {
            return true;
        }
        const QSizeF size = logo_.deviceIndependentSize();
        const QPointF in_logo = (local + QPointF(size.width() / 2.0, size.height() / 2.0)) * logo_.devicePixelRatio();
        const QPoint pixel(int(in_logo.x()), int(in_logo.y()));
        return logo_.valid(pixel) && qAlpha(logo_.pixel(pixel)) > 0;
    }

    double next_shine_after(double now) const {
        return now + QRandomGenerator::global()->bounded(kShineEveryMinMs, kShineEveryMaxMs) / 1000.0;
    }

    void step() {
        const double now = seconds();
        angle_ = kSwayDegrees * std::sin(2.0 * std::numbers::pi * now / kPeriodSeconds);
        if (!shining_ && now >= next_shine_) {
            shining_ = true;
            shine_start_ = now;
        } else if (shining_ && now - shine_start_ > kShineSeconds) {
            shining_ = false;
            next_shine_ = next_shine_after(now);
        }
        update();
    }

    QTimer frames_;
    std::function<void()> clicked_;
    QImage logo_;
    unsigned logo_generation_ = 0;
    int title_width_ = 0;
    qreal ratio_ = 1;
    int cube_size_;
    QPointF anchor_;
    QPointF pivot_;
    QElapsedTimer clock_;
    double angle_ = 0.0;
    bool shining_ = false;
    double shine_start_ = 0.0;
    double next_shine_ = 0.0;
};

// QTextBrowser can't show remote images, so each one is downloaded and the notes relaid out.
class NotesView : public QTextBrowser {
public:
    using QTextBrowser::QTextBrowser;

    void show_html(const QString& html) {
        html_ = html;
        const int scroll = verticalScrollBar()->value();
        setHtml(html_);
        verticalScrollBar()->setValue(scroll);
    }

protected:
    QVariant loadResource(int type, const QUrl& url) override {
        if (type != QTextDocument::ImageResource || !url.scheme().startsWith(QStringLiteral("http")))
            return QTextBrowser::loadResource(type, url);
        if (images_.contains(url)) return images_.value(url);
        if (!requested_.contains(url)) {
            requested_.insert(url);
            QNetworkRequest request(url);
            request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Stud/" STUD_VERSION));
            QNetworkReply* reply = net_.get(request);
            QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
                reply->deleteLater();
                QImage image;
                if (reply->error() != QNetworkReply::NoError || !image.loadFromData(reply->readAll())) return;
                const int room = viewport()->width() - 2 * int(document()->documentMargin());
                if (room > 0 && image.width() > room) image = image.scaledToWidth(room, Qt::SmoothTransformation);
                images_.insert(url, image);
                show_html(html_);
            });
        }
        return {};
    }

private:
    QNetworkAccessManager net_;
    QString html_;
    QHash<QUrl, QImage> images_;
    QSet<QUrl> requested_;
};

}  // namespace

namespace {

// This version's notes from GitHub, into `notes` when they arrive.
void load_release_notes(NotesView* notes) {
    notes->setText(QCoreApplication::translate("stud::ui::Chooser", "Loading the release notes..."));
    auto* net = new QNetworkAccessManager(notes);
    QNetworkRequest request(QUrl(QStringLiteral("https://api.github.com/repos/CatPieLeaf/Stud/releases/tags/%1")
                                     .arg(QStringLiteral(STUD_VERSION))));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Stud/" STUD_VERSION));
    request.setRawHeader("Accept", "application/vnd.github.html+json");
    request.setTransferTimeout(10000);
    QNetworkReply* reply = net->get(request);
    QObject::connect(reply, &QNetworkReply::finished, notes, [reply, notes] {
        reply->deleteLater();
        const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
        const QString body = release.value(QStringLiteral("body_html")).toString();
        if (reply->error() != QNetworkReply::NoError || body.isEmpty()) {
            notes->setText(QCoreApplication::translate("stud::ui::Chooser",
                                                      "There are no release notes for Stud %1 on GitHub.")
                               .arg(QString::fromLatin1(STUD_VERSION)));
            return;
        }
        const QString name = release.value(QStringLiteral("name")).toString();
        notes->show_html((name.isEmpty() ? QString() : QStringLiteral("<h1>%1</h1>").arg(name.toHtmlEscaped())) +
                         body);
    });
}

}

void show_release_notes(QWidget* parent) {
    auto* dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(
        QCoreApplication::translate("stud::ui::Chooser", "Stud %1").arg(QString::fromLatin1(STUD_VERSION)));
    auto* layout = new QVBoxLayout(dialog);
    auto* notes = new NotesView(dialog);
    notes->setOpenExternalLinks(true);
    layout->addWidget(notes);
    auto* close = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    QObject::connect(close, &QDialogButtonBox::rejected, dialog, &QDialog::close);
    layout->addWidget(close);
    dialog->resize(dialog->sizeHint().width() * 2, dialog->sizeHint().height() * 2);
    dialog->show();
    load_release_notes(notes);
}

namespace {

// How to get WPE WebKit where Stud's package came without it, as the distribution has none of
// its own: what to say, and the command. Empty when it is there or Stud's package includes it.
struct MissingWpe {
    QString text, command;
};

std::optional<MissingWpe> missing_wpe() {
    const QString stud = QCoreApplication::applicationFilePath();
    const auto succeeds = [](const QString& program, const QStringList& arguments) {
        QProcess process;
        process.start(program, arguments);
        return process.waitForFinished() && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    };
    // Nix: wired to Rosemary when it is built, so the package is the answer.
    if (stud.startsWith(QStringLiteral("/nix/store/"))) {
        const QDir bin(QFileInfo(QFileInfo(stud).absolutePath() + QStringLiteral("/../libexec/stud/rosemary"))
                           .canonicalPath());
        for (const QString& name : {QStringLiteral(".rosemary-wrapped"), QStringLiteral("rosemary")}) {
            QFile binary(bin.filePath(name));
            if (!binary.open(QIODevice::ReadOnly)) continue;
            // Its library path names every package it was given.
            const uchar* bytes = binary.map(0, binary.size());
            if (bytes != nullptr && QByteArray::fromRawData(reinterpret_cast<const char*>(bytes), binary.size())
                                        .contains("-wpewebkit-")) {
                return std::nullopt;
            }
        }
        return MissingWpe{QCoreApplication::translate("stud::ui::Chooser",
                                                      "Roblox's sign-in and web pages need WPE WebKit, which nixpkgs "
                                                      "doesn't have yet. Install stud-wpe in place of stud, "
                                                      "then start Stud again:"),
                          QStringLiteral("nix profile remove stud && nix profile add github:CatPieLeaf/Stud#stud-wpe")};
    }
    // The AppImage and the Flatpak bring their own.
    if (!stud.startsWith(QStringLiteral("/usr/")) ||
        QFileInfo::exists(QStringLiteral("/usr/lib64/libWPEWebKit-2.0.so.1"))) {
        return std::nullopt;
    }
    if (QFileInfo::exists(QStringLiteral("/etc/gentoo-release"))) {
        return MissingWpe{QCoreApplication::translate("stud::ui::Chooser",
                                                      "Roblox's sign-in and web pages need WPE WebKit, from Gentoo's "
                                                      "GURU repository. It compiles for an hour or more. Install it, "
                                                      "then restart Stud:"),
                          QStringLiteral("sudo eselect repository enable guru && sudo emaint sync -r guru && "
                                         "echo 'net-libs/wpewebkit::guru ~amd64' | "
                                         "sudo tee -a /etc/portage/package.accept_keywords/stud && "
                                         "sudo emerge --ask net-libs/wpewebkit")};
    }
    // The rpm only recommends it, since it comes from Terra, which plain Fedora lacks.
    if (succeeds(QStringLiteral("rpm"), {QStringLiteral("-qf"), stud})) {
        return MissingWpe{QCoreApplication::translate("stud::ui::Chooser",
                                                      "Roblox's sign-in and web pages need WPE WebKit, which Fedora doesn't "
                                                      "package. Add the Terra repository and install it, then restart Stud:"),
                          QStringLiteral("sudo dnf install --nogpgcheck --repofrompath "
                                         "'terra,https://repos.fyralabs.com/terra$releasever' terra-release && "
                                         "sudo dnf install wpewebkit")};
    }
    return std::nullopt;
}

// Shown in rotation on the welcome page, translated like any other string.
const char* const kQuotes[] = {
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Also known as \"Roblox opener\"!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Not a virus, I swear!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Press Alt+F4 for free Robux! (Just kidding!)"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Oof!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Powered by Studs. Obviously ;)"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "It works on my machine!"),
    //: A censored swear; keep the hashes.
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "## ##### ## ## #######!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "This message has been rephrased."),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Hello World!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Built stud by stud!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Now with 50% more studs!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Error 404: Roblox not found."),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Wayland compatible!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Linux is better than Windows ;)"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "\"I use Arch btw!\""),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Did you know Xenia?"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "No telemetry included!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Tux approved!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "I'm root, I know what I'm doing!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "No Penguins were Harmed!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "IT'S FREE!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Mmm, cheeseburger!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Do not step on the red bricks!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Yum!"),
    //: A Roblox chat emote; leave it as it is.
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "/e dance2"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "You have been kicked from this experience!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Click here for free Tix!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Pizza!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Can I have free Robux?"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "1x1x1x1 is watching!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Nom nom nom!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "It's raining tacos!"),
    QT_TRANSLATE_NOOP("stud::ui::Chooser", "Do not play at 3 AM!"),
    //: A Roblox chat command; leave it as it is.
    QT_TRANSLATE_NOOP("stud::ui::Chooser", ":btools me"),
};
}  // namespace

namespace {

// The middle of the large welcome screen: the release notes, with play time and screenshots beside.
QLayout* large_page(QWidget* parent, bool history_on) {
    const auto card = [parent](const QString& title, QWidget* inside) {
        auto* box = new QGroupBox(title, parent);
        auto* rows = new QVBoxLayout(box);
        rows->addWidget(inside);
        return box;
    };
    auto* page = new QHBoxLayout();
    page->setSpacing(theme::layout_unit());

    auto* notes = new NotesView(parent);
    notes->setOpenExternalLinks(true);
    notes->setFrameShape(QFrame::NoFrame);
    load_release_notes(notes);
    page->addWidget(card(QCoreApplication::translate("stud::ui::Chooser", "What's new"), notes), 3);

    auto* side = new QVBoxLayout();
    side->setSpacing(theme::layout_unit());
    page->addLayout(side, 2);
    auto* stats = new QLabel(parent);
    stats->setWordWrap(true);
    stats->setTextFormat(Qt::RichText);
    if (!history_on) {
        stats->setText(QCoreApplication::translate("stud::ui::Chooser", "Turn on game history in Settings to see your play time here.")
                           .toHtmlEscaped());
    } else {
        const auto told = history::stats(history::load_days(), history::load(), QDate::currentDate());
        const auto line = [](const QString& sentence, const QString& value) {
            return QStringLiteral("<p>%1</p>").arg(sentence.toHtmlEscaped().arg(
                QStringLiteral("<b style=\"color:%1\">%2</b>").arg(theme::kAccent.name(), value.toHtmlEscaped())));
        };
        QString text = line(QCoreApplication::translate("stud::ui::Chooser", "You played Roblox for %1 this week."),
                            history::duration(told.week_seconds));
        text += told.month_games == 1
                    ? line(QCoreApplication::translate("stud::ui::Chooser", "You played %1 game this month."), QStringLiteral("1"))
                    : line(QCoreApplication::translate("stud::ui::Chooser", "You played %1 games this month."),
                           QString::number(told.month_games));
        if (!told.most_played.isEmpty()) {
            text += line(QCoreApplication::translate("stud::ui::Chooser", "Your most played game is %1."), told.most_played);
        }
        stats->setText(text);
    }
    side->addWidget(card(QCoreApplication::translate("stud::ui::Chooser", "Your play time"), stats));

    const QStringList pictures = screenshots::all();
    QWidget* shots = nullptr;
    if (pictures.isEmpty()) {
        auto* none = new QLabel(QCoreApplication::translate("stud::ui::Chooser", "Screenshots you take in Roblox show here."), parent);
        none->setWordWrap(true);
        none->setAlignment(Qt::AlignCenter);
        shots = none;
    } else {
        shots = new Carousel(pictures, parent);
    }
    shots->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    side->addWidget(card(QCoreApplication::translate("stud::ui::Chooser", "Screenshots"), shots), 1);
    return page;
}

}

std::optional<client::Product> choose_product() {
    QDialog dialog;
    dialog.setProperty(title_bar::kMinimisableProperty, true);
    dialog.setWindowTitle(QStringLiteral("Stud"));
    auto* layout = new QVBoxLayout(&dialog);
    bool large = false, history_on = false;
    try {
        const auto settings = stud::config::load_settings(stud::config::default_config_path());
        large = settings.welcome_layout == "large";
        history_on = settings.record_game_history;
    } catch (const stud::config::SettingsError&) {
    }
    if (!large) layout->setSizeConstraint(QLayout::SetFixedSize);

    constexpr int kCube = 96;
    constexpr int kTitle = 138;
    constexpr int kOverlap = 8;
    constexpr int kGap = 40 - kGlowReach;
    auto* header = new Emblem(kCube, kTitle, kOverlap, &dialog);

    auto* about = new QVBoxLayout();
    about->addStretch();
    auto* by = new QLabel(QCoreApplication::translate("stud::ui::Chooser", "By %1").arg(QStringLiteral("CatPieLeaf")),
                          &dialog);
    auto* version = new QLabel(
        QCoreApplication::translate("stud::ui::Chooser", "Version %1").arg(QString::fromLatin1(STUD_VERSION)), &dialog);
    by->setAlignment(Qt::AlignRight);
    version->setAlignment(Qt::AlignRight);
    // A newer Stud exists: the version turns into a red link to it.
    const auto mark_outdated = [version] {
        version->setTextFormat(Qt::RichText);
        version->setOpenExternalLinks(false);
        QObject::connect(version, &QLabel::linkActivated, version, [](const QString&) { UpdateCheck::open(); });
        version->setText(
            QCoreApplication::translate("stud::ui::Chooser",
                                        "<a href=\"%1\" style=\"color:#d62f2f; text-decoration:underline;\">"
                                        "Version %2</a>")
                .arg(UpdateCheck::releasesUrl(), QString::fromLatin1(STUD_VERSION)));
        version->setToolTip(
            QCoreApplication::translate("stud::ui::Chooser", "Stud %1 is available").arg(UpdateCheck::latestVersion()));
    };
    QObject::connect(UpdateCheck::instance(), &UpdateCheck::updateFound, version,
                     [mark_outdated](const QString&) { mark_outdated(); });
    if (UpdateCheck::updateAvailable()) mark_outdated();
    UpdateCheck::start();
    static bool themes_checked = false;
    if (!std::exchange(themes_checked, true)) {
        try {
            if (stud::config::load_settings(stud::config::default_config_path()).update_themes) {
                themes::update_installed([](const QStringList& updated) {
                    if (updated.isEmpty()) return;
                    try {
                        theme::apply(theme::look_of(stud::config::load_settings(stud::config::default_config_path())));
                    } catch (const stud::config::SettingsError&) {
                    }
                });
            }
        } catch (const stud::config::SettingsError&) {
        }
    }
    about->addWidget(by, 0, Qt::AlignRight);
    about->addWidget(version, 0, Qt::AlignRight);
    auto* notes = new QPushButton(&dialog);
    notes->setIcon(mono_icon("help-about", QStyle::SP_MessageBoxInformation));
    notes->setToolTip(QCoreApplication::translate("stud::ui::Chooser", "Release notes"));
    QObject::connect(notes, &QPushButton::clicked, &dialog, [&dialog] { show_release_notes(&dialog); });
    auto* discord = discord_button(&dialog, /*labelled=*/false);
    const int side = notes->sizeHint().height();
    notes->setFixedSize(side, side);
    discord->setFixedSize(side, side);
    auto* links = new QHBoxLayout();
    links->addStretch();
    links->addWidget(discord);
    links->addWidget(notes);
    about->addLayout(links);
    about->addStretch();

    auto* top = new QHBoxLayout();
    top->addWidget(header, 0, Qt::AlignLeft | Qt::AlignVCenter);
    top->addSpacing(kGap);
    top->addLayout(about);
    layout->addLayout(top);

    QStringList quotes;
    for (const char* quote : kQuotes) {
        quotes.append(QCoreApplication::translate("stud::ui::Chooser", quote));
    }
    // The user's own too, and one extra fact with an NVIDIA GPU, like the About cube.
    {
        stud::config::StudSettings settings;
        try {
            settings = stud::config::load_settings(stud::config::default_config_path());
        } catch (const stud::config::SettingsError&) {
        }
        const auto chosen = chosen_gpu_index(settings.gpu);
        for (const auto& gpu : enumerate_gpus()) {
            if (gpu.device_index == chosen && gpu.vendor_id == kVendorNvidia) {
                quotes.append(QString::fromLatin1(kNvidiaNote));
            }
        }
        quotes = with_own_lines(quotes, settings.welcome_quotes, settings.only_own_quotes);
    }
    if (!quotes.isEmpty()) {
        auto* quote = new QLabel(&dialog);
        quote->setTextFormat(Qt::RichText);
        quote->setWordWrap(true);
        quote->setAlignment(Qt::AlignCenter);
        // Fixed to the header's width so long lines wrap.
        quote->setFixedWidth(top->sizeHint().width());
        layout->addWidget(quote, 0, Qt::AlignHCenter);
        // Clicking the logo shows another quote, never the same one twice in a row.
        auto show_quote = [quote, quotes, shown = qsizetype(-1)]() mutable {
            qsizetype next = QRandomGenerator::global()->bounded(quotes.size() - (shown < 0 ? 0 : 1));
            if (shown >= 0 && next >= shown) ++next;
            shown = quotes.size() > 1 ? next : -1;
            // Italic in the markup, so styles can't override it.
            quote->setText(QStringLiteral("<i>%1</i>").arg(quotes.at(next).toHtmlEscaped()));
        };
        show_quote();
        header->on_click(show_quote);
    }
    if (const auto missing = missing_wpe()) {
        QFrame* warning = command_warning(&dialog, missing->text, missing->command);
        // As wide as the header, so only the page's height grows.
        warning->setFixedWidth(top->sizeHint().width());
        layout->addWidget(warning, 0, Qt::AlignHCenter);
    }
    if (large) {
        layout->addLayout(large_page(&dialog, history_on), 1);
    } else {
        layout->addSpacing(theme::layout_unit());
    }

    std::optional<client::Product> chosen;
    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(theme::layout_unit() * 2);
    buttons->addStretch();
    const int icon = theme::layout_unit() * 2;
    for (const client::Product product : {client::Product::Studio, client::Product::Player}) {
        auto* button = new QToolButton(&dialog);
        button->setText(client::display_name(product));
        button->setIcon(icon_of(product));
        button->setIconSize(QSize(icon, icon));
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        QObject::connect(button, &QToolButton::clicked, &dialog, [&chosen, &dialog, product] {
            chosen = product;
            dialog.accept();
        });
        buttons->addWidget(button);
    }
    buttons->addStretch();
    layout->addLayout(buttons);

    auto* settings = new QPushButton(QCoreApplication::translate("stud::ui::Chooser", "Settings"), &dialog);
    settings->setIcon(mono_icon("configure", QStyle::SP_FileDialogDetailedView));
    QObject::connect(settings, &QPushButton::clicked, &dialog, [] { SettingsWindow::showSingleton(); });
    if (large) {
        // One bar along the bottom, as the page is wide.
        settings->setFixedHeight(buttons->sizeHint().height());
        buttons->insertWidget(1, settings);
        dialog.resize(dialog.sizeHint().expandedTo(QSize(960, 640)).boundedTo(dialog.screen()->availableSize()));
    } else {
        layout->addWidget(settings, 0, Qt::AlignHCenter);
    }

    // Non-modal, so Settings opened from here takes input too.
    dialog.setWindowModality(Qt::NonModal);
    QEventLoop loop;
    QObject::connect(&dialog, &QDialog::finished, &loop, &QEventLoop::quit);
    dialog.show();
    loop.exec();
    return chosen;
}

}  // namespace stud::ui
