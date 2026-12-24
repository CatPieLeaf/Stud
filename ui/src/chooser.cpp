#include "quotes.h"
#include "backdrop.h"
#include "carousel.h"
#include "history.h"
#include "screenshots.h"
#include "sounds.h"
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
#include <QGridLayout>
#include <QScreen>
#include <QDate>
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
#include <QRegularExpression>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QTransform>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <tuple>

namespace stud::ui {

namespace {

QIcon icon_of(client::Product product) {
    return QIcon(product == client::Product::Studio ? QStringLiteral(":/studblu.png")
                                                    : QStringLiteral(":/studred.png"));
}

// The title swaying with the spinning stud fixed in front of it, or on top when `stacked`, and an
// occasional shine.
class Emblem : public QWidget {
public:
    Emblem(int cube, int title, int overlap, QWidget* parent, bool stacked = false) : QWidget(parent), cube_size_(cube) {
        // One scale, fixed at creation, so later DPI changes don't resize the images.
        const qreal ratio = devicePixelRatioF();
        logo_ = logo_image(title, ratio);
        logo_generation_ = logo_generation();
        title_width_ = title;
        ratio_ = ratio;
        const QSizeF size = logo_.deviceIndependentSize();

        anchor_ = stacked ? QPointF(0.0, -(size.height() / 2.0 + cube / 2.0 - overlap))
                          : QPointF(-(size.width() / 2.0 + cube / 2.0 - overlap), 0.0);
        const double tilt = kSwayDegrees * std::numbers::pi / 180.0;
        const double title_w = size.width() * std::cos(tilt) + size.height() * std::sin(tilt);
        const double title_h = size.width() * std::sin(tilt) + size.height() * std::cos(tilt);
        // All the sway reaches: the title's corners, and the cube going up and down or sideways.
        const QRectF title_area(-title_w / 2.0, -title_h / 2.0, title_w, title_h);
        const double sideways = std::abs(anchor_.y()) * std::sin(tilt), upwards = std::abs(anchor_.x()) * std::sin(tilt);
        const QRectF cube_area = QRectF(anchor_.x() - cube / 2.0, anchor_.y() - cube / 2.0, cube, cube)
                                     .adjusted(-sideways, -upwards, sideways, upwards);
        const QRectF all = title_area.united(cube_area);
        setFixedSize(int(all.width()) + 2 + 2 * kGlowReach, int(all.height()) + 2 + 2 * kGlowReach);
        pivot_ = QPointF(kGlowReach + 1, kGlowReach + 1) - all.topLeft();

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

// Calls `ready` with this version's notes from GitHub, "" for none, unless `owner` is gone by then.
void with_release_notes(QObject* owner, std::function<void(const QString&)> ready) {
    // Kept, as the welcome screen is made again when its settings change.
    static QString kept;
    if (!kept.isEmpty()) return ready(kept);
    auto* net = new QNetworkAccessManager(owner);
    QNetworkRequest request(QUrl(QStringLiteral("https://api.github.com/repos/CatPieLeaf/Stud/releases/tags/%1")
                                     .arg(QStringLiteral(STUD_VERSION))));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Stud/" STUD_VERSION));
    request.setRawHeader("Accept", "application/vnd.github.html+json");
    request.setTransferTimeout(10000);
    QNetworkReply* reply = net->get(request);
    QObject::connect(reply, &QNetworkReply::finished, owner, [reply, ready = std::move(ready)] {
        reply->deleteLater();
        const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
        const QString body = release.value(QStringLiteral("body_html")).toString();
        if (reply->error() != QNetworkReply::NoError || body.isEmpty()) return ready(QString());
        const QString name = release.value(QStringLiteral("name")).toString();
        kept = (name.isEmpty() ? QString() : QStringLiteral("<h1>%1</h1>").arg(name.toHtmlEscaped())) + body;
        ready(kept);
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
    notes->setText(QCoreApplication::translate("stud::ui::Chooser", "Loading the release notes..."));
    with_release_notes(notes, [notes](const QString& html) {
        if (!html.isEmpty()) return notes->show_html(html);
        notes->setText(QCoreApplication::translate("stud::ui::Chooser", "There are no release notes for Stud %1 on GitHub.")
                           .arg(QString::fromLatin1(STUD_VERSION)));
    });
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

// The version and who makes Stud, with `between` them: a red link once a newer Stud exists.
QLabel* version_label(QWidget* parent, const QString& between) {
    auto* label = new QLabel(parent);
    const auto write = [label, between] {
        const bool old = UpdateCheck::updateAvailable();
        const QString version = QCoreApplication::translate("stud::ui::Chooser", "Version %1").arg(QString::fromLatin1(STUD_VERSION));
        label->setText((old ? QStringLiteral("<a href=\"%1\" style=\"color:#d62f2f; text-decoration:underline;\">%2</a>")
                                  .arg(UpdateCheck::releasesUrl(), version)
                            : version) +
                       between + QCoreApplication::translate("stud::ui::Chooser", "By %1").arg(QStringLiteral("CatPieLeaf")));
        if (old) {
            label->setToolTip(
                QCoreApplication::translate("stud::ui::Chooser", "Stud %1 is available").arg(UpdateCheck::latestVersion()));
        }
    };
    label->setTextFormat(Qt::RichText);
    QObject::connect(label, &QLabel::linkActivated, label, [](const QString&) { UpdateCheck::open(); });
    QObject::connect(UpdateCheck::instance(), &UpdateCheck::updateFound, label, [write](const QString&) { write(); });
    write();
    return label;
}

QPushButton* notes_button(QWidget* parent) {
    auto* notes = new QPushButton(parent);
    notes->setIcon(mono_icon("help-about", QStyle::SP_MessageBoxInformation));
    notes->setToolTip(QCoreApplication::translate("stud::ui::Chooser", "Release notes"));
    QObject::connect(notes, &QPushButton::clicked, parent, [parent] { show_release_notes(parent->window()); });
    return notes;
}

// Stud's quotes and the user's own, and one extra fact with an NVIDIA GPU, like the About cube.
QStringList welcome_quotes(const stud::config::StudSettings& settings) {
    QStringList quotes;
    for (const char* quote : kQuotes) quotes.append(QCoreApplication::translate("stud::ui::Chooser", quote));
    static const auto gpus = enumerate_gpus();
    const auto gpu_index = chosen_gpu_index(settings.gpu);
    for (const auto& gpu : gpus) {
        if (gpu.device_index == gpu_index && gpu.vendor_id == kVendorNvidia) quotes.append(QString::fromLatin1(kNvidiaNote));
    }
    return with_own_lines(quotes, settings.welcome_quotes, settings.only_own_quotes);
}

// The compact welcome screen.
QWidget* compact_page(QDialog& dialog, const stud::config::StudSettings& settings, std::optional<client::Product>& chosen) {
    auto* page = new QWidget(&dialog);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    constexpr int kCube = 96;
    constexpr int kTitle = 138;
    constexpr int kOverlap = 8;
    constexpr int kGap = 40 - kGlowReach;
    auto* header = new Emblem(kCube, kTitle, kOverlap, page);

    auto* about = new QVBoxLayout();
    about->addStretch();
    auto* version = version_label(page, QStringLiteral("<br>"));
    version->setAlignment(Qt::AlignRight);
    about->addWidget(version, 0, Qt::AlignRight);
    auto* notes = notes_button(page);
    auto* discord = discord_button(page, /*labelled=*/false);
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

    const QStringList quotes = welcome_quotes(settings);
    if (!quotes.isEmpty()) {
        auto* quote = new QLabel(page);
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
        QFrame* warning = command_warning(page, missing->text, missing->command);
        // As wide as the header, so only the page's height grows.
        warning->setFixedWidth(top->sizeHint().width());
        layout->addWidget(warning, 0, Qt::AlignHCenter);
    }
    layout->addSpacing(theme::layout_unit());

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(theme::layout_unit() * 2);
    buttons->addStretch();
    const int icon = theme::layout_unit() * 2;
    for (const client::Product product : {client::Product::Studio, client::Product::Player}) {
        auto* button = new QToolButton(page);
        button->setText(client::display_name(product));
        button->setIcon(icon_of(product));
        button->setIconSize(QSize(icon, icon));
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        QObject::connect(button, &QToolButton::clicked, page, [&chosen, &dialog, product] {
            chosen = product;
            dialog.accept();
        });
        buttons->addWidget(button);
    }
    buttons->addStretch();
    layout->addLayout(buttons);

    auto* open_settings = new QPushButton(QCoreApplication::translate("stud::ui::Chooser", "Settings"), page);
    open_settings->setIcon(mono_icon("configure", QStyle::SP_FileDialogDetailedView));
    QObject::connect(open_settings, &QPushButton::clicked, page, [] { SettingsWindow::showSingleton(); });
    layout->addWidget(open_settings, 0, Qt::AlignHCenter);
    return page;
}

}

namespace {

// tr() in the context everything here is translated in.
struct Chooser {
    Q_DECLARE_TR_FUNCTIONS(stud::ui::Chooser)
};

QFont scaled(QFont font, double by, bool bold) {
    font.setPointSizeF(font.pointSizeF() * by);
    font.setBold(bold);
    return font;
}

// A button with an icon, a name and, if any, a line about it.
class LaunchButton : public QToolButton {
public:
    enum Shape { Centred, Left, Tile, Row };

    LaunchButton(const QIcon& icon, int icon_size, const QString& name, const QString& about, Shape shape, theme::Prominence prominence,
                 QWidget* parent)
        : QToolButton(parent), about_(about), shape_(shape) {
        setIcon(icon);
        setIconSize({icon_size, icon_size});
        setText(name);
        setToolButtonStyle(shape == Tile ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonTextBesideIcon);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setProperty(theme::kProminent, int(prominence));
        setAttribute(Qt::WA_Hover);
    }

    QSize sizeHint() const override {
        const QFontMetrics name(name_font()), about(font());
        const int text = std::max(name.horizontalAdvance(this->text()), about.horizontalAdvance(about_));
        const int lines = name.height() + (about_.isEmpty() ? 0 : about.height());
        const int gap = theme::layout_unit() / 2;
        if (shape_ == Tile) return {std::max(iconSize().width(), text) + 4 * gap, iconSize().height() + lines + 4 * gap};
        return {iconSize().width() + gap + text + 4 * gap + (shape_ == Row ? kArrow : 0), std::max(iconSize().height(), lines) + 2 * gap};
    }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent*) override {
        QStylePainter p(this);
        QStyleOptionToolButton option;
        initStyleOption(&option);
        const int prominent = property(theme::kProminent).toInt();
        QRect face = theme::button_face(this);
        if (shape_ == Row) {
            // Part of a card: only its colour, and a line to the next one.
            face = rect();
            const bool hot = underMouse() || hasFocus();
            if (hot || prominent != theme::Plain) theme::fill(&p, face, hot ? theme::kRaised : theme::kCard, false);
            if (y() + height() < parentWidget()->contentsRect().bottom()) theme::line(&p, 0, height() - 1, width(), theme::kLine);
        } else {
            p.drawPrimitive(QStyle::PE_PanelButtonTool, option);
        }
        const bool on_accent = prominent == theme::Filled && !theme::legacy();
        const QColor colour = on_accent ? theme::on_accent() : palette().color(QPalette::ButtonText);
        const QFontMetrics name(name_font()), about(font());
        const int gap = theme::layout_unit() / 2;
        const int lines = name.height() + (about_.isEmpty() ? 0 : about.height());
        const QSize icon = iconSize();
        QRect picture(QPoint(), icon), text;
        Qt::Alignment align = Qt::AlignLeft;
        if (shape_ == Tile) {
            const int top = face.top() + (face.height() - icon.height() - gap - lines) / 2;
            picture.moveTopLeft({face.center().x() - icon.width() / 2, top});
            text = QRect(face.left(), top + icon.height() + gap, face.width(), lines);
            align = Qt::AlignHCenter;
        } else {
            const int width = name.horizontalAdvance(this->text()) + 1;
            const int left = shape_ == Centred ? face.left() + (face.width() - icon.width() - gap - width) / 2 : face.left() + 2 * gap;
            picture.moveTopLeft({left, face.top() + (face.height() - icon.height()) / 2});
            text = QRect(left + icon.width() + gap, face.top() + (face.height() - lines) / 2, 0, lines);
            text.setRight(face.right() - (shape_ == Row ? kArrow : 0));
        }
        // In a list, icons smaller than the products' are centred under them.
        if (shape_ == Row) text.setLeft(face.left() + 2 * gap + kRowIcon + gap), picture.moveLeft(face.left() + 2 * gap + (kRowIcon - icon.width()) / 2);
        this->icon().paint(&p, picture);
        p.setPen(colour);
        p.setFont(name_font());
        p.drawText(text, int(align | Qt::AlignTop), this->text());
        p.setFont(font());
        p.setPen(on_accent ? colour : palette().color(QPalette::PlaceholderText));
        if (!about_.isEmpty()) p.drawText(text, int(align | Qt::AlignBottom), about.elidedText(about_, Qt::ElideRight, text.width()));
        if (shape_ != Row) return;
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(colour, 2));
        const QPointF tip(face.right() - kArrow / 2.0, face.center().y() + 0.5);
        p.drawPolyline(QPolygonF({tip + QPointF(-6, -6), tip, tip + QPointF(-6, 6)}));
    }

private:
    static constexpr int kArrow = 36;
    static constexpr int kRowIcon = 38;
    QFont name_font() const {
        const bool strong = shape_ == Tile || shape_ == Row || property(theme::kProminent).toInt() != theme::Plain;
        return scaled(font(), 1.1, strong);
    }

    QString about_;
    Shape shape_;
};

// A part of the page: a card with its outline and shadow, a panel with a line at the edges it
// shares, or only the line.
class Surface : public QWidget {
public:
    static constexpr int kShadow = 5;
    enum Kind { Card, Panel, Part };

    Surface(QWidget* parent, Kind kind, Qt::Edges lines = {}) : QWidget(parent), kind_(kind), lines_(lines) {
        if (kind == Card) setContentsMargins(0, 0, kShadow, kShadow);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        QPainter p(this);
        const QRect face = contentsRect();
        const bool card = kind_ == Card;
        if (kind_ != Part) {
            const QColor& colour = card ? theme::kPanel : theme::kBar;
            theme::mark_shadow_surface(this);
            if (card && !theme::cast_shadow(this, face, kShadow)) theme::shadow(&p, face, kShadow);
            theme::fill(&p, face, colour, card);
            backdrop::mark_solid(this, theme::brush_of(colour, face).isOpaque() ? face : QRect(), card ? theme::element_radius() : 0);
            theme::paint_shadows(&p, this, event->rect());
        }
        if (card) return theme::outline(&p, face, theme::kOutline);
        if (lines_ & Qt::TopEdge) theme::line(&p, 0, 0, width(), theme::kLine);
        if (lines_ & Qt::LeftEdge) p.fillRect(QRect(0, 0, 1, height()), theme::kLine);
        if (lines_ & Qt::RightEdge) p.fillRect(QRect(width() - 1, 0, 1, height()), theme::kLine);
    }

private:
    Kind kind_;
    Qt::Edges lines_;
};

// A number in the accent, also after that changes, with what it counts under it or beside it.
class StatLabel : public QLabel {
public:
    StatLabel(const QString& value, const QString& what, bool beside, QWidget* parent)
        : QLabel(parent), value_(value), what_(what), beside_(beside) {
        setTextFormat(Qt::RichText);
        setWordWrap(!beside);
        write();
    }

protected:
    void changeEvent(QEvent* event) override {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::StyleChange && accent_ != theme::kAccent) write();
    }

private:
    void write() {
        accent_ = theme::kAccent;
        setText(QStringLiteral("<span style=\"color:%1; font-weight:bold; font-size:%2pt\">%3</span>%4%5")
                    .arg(accent_.name())
                    .arg(font().pointSizeF() * (beside_ ? 1.0 : 1.9))
                    .arg(value_.toHtmlEscaped(), beside_ ? QStringLiteral(" ") : QStringLiteral("<br>"), what_.toHtmlEscaped()));
    }

    QString value_, what_;
    bool beside_;
    QColor accent_;
};

// One of the lines Stud shows, in quotation marks, never the same one twice in a row.
class QuoteLabel : public QLabel {
public:
    QuoteLabel(const QStringList& quotes, bool bar, QWidget* parent) : QLabel(parent), quotes_(quotes), bar_(bar) {
        setObjectName(QStringLiteral("gridNote"));
        setTextFormat(Qt::RichText);
        setWordWrap(true);
        if (bar) setContentsMargins(kBar, 0, 0, 0);
        next();
    }

    void next() {
        if (quotes_.isEmpty()) return;
        qsizetype at = QRandomGenerator::global()->bounded(quotes_.size() - (shown_ < 0 ? 0 : 1));
        if (shown_ >= 0 && at >= shown_) ++at;
        shown_ = quotes_.size() > 1 ? at : -1;
        // Italic in the markup, so styles can't override it.
        setText(QStringLiteral("<i>\u201c%1\u201d</i>").arg(quotes_.at(at).toHtmlEscaped()));
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        QLabel::paintEvent(event);
        if (bar_ && !quotes_.isEmpty()) QPainter(this).fillRect(QRect(0, 0, 2, height()), theme::kOutline);
    }

private:
    static constexpr int kBar = 14;
    QStringList quotes_;
    qsizetype shown_ = -1;
    bool bar_;
};

// The first `count` points of the release notes, one a line. A click opens all of them.
class News : public QWidget {
public:
    News(int count, QWidget* parent) : QWidget(parent), count_(count) {
        setCursor(Qt::PointingHandCursor);
        setToolTip(Chooser::tr("Release notes"));
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        lines_ = {Chooser::tr("Loading the release notes...")};
        with_release_notes(this, [this](const QString& html) {
            static const QRegularExpression point(QStringLiteral("<li>(.*?)</li>"), QRegularExpression::DotMatchesEverythingOption);
            lines_.clear();
            for (auto it = point.globalMatch(html); it.hasNext() && lines_.size() < count_;) {
                lines_.append(QTextDocumentFragment::fromHtml(it.next().captured(1)).toPlainText().simplified());
            }
            points_ = !lines_.isEmpty();
            if (!points_) lines_ = {html.isEmpty() ? Chooser::tr("There are no release notes for Stud %1 on GitHub.").arg(QString::fromLatin1(STUD_VERSION)) : Chooser::tr("Release notes")};
            update();
        });
    }

    QSize sizeHint() const override { return {200, count_ * line_height()}; }
    QSize minimumSizeHint() const override { return {0, count_ * line_height()}; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int high = line_height();
        const int in = points_ ? 18 : 0;
        for (int i = 0; i < lines_.size(); ++i) {
            const QRect line(0, i * high, width(), high);
            if (points_) p.fillRect(QRect(0, line.center().y() - 3, 8, 8), theme::kAccent);
            p.setPen(palette().color(QPalette::WindowText));
            p.drawText(line.adjusted(in, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter,
                       fontMetrics().elidedText(lines_.at(i), Qt::ElideRight, width() - in));
        }
    }
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) show_release_notes(window());
    }

private:
    int line_height() const { return fontMetrics().height() * 3 / 2; }

    int count_;
    bool points_ = false;
    QStringList lines_;
};

// The welcome screen's designs, and what they are put together from.
class Welcome {
public:
    Welcome(QDialog& dialog, const stud::config::StudSettings& settings, std::optional<client::Product>& chosen, QWidget* page,
            const QStringList& quotes)
        : dialog_(dialog), chosen_(chosen), page_(page), quotes_(quotes), history_(settings.record_game_history) {
        if (history_) stats_ = history::stats(history::load_days(), history::load(), QDate::currentDate());
    }

    struct Design {
        const char* name;
        QSize size;
        QLayout* (Welcome::*make)();
    };
    static const Design* design(const std::string& name) {
        static constexpr Design kDesigns[] = {
            {"large-sidebar", {960, 596}, &Welcome::sidebar},      {"large-banner", {960, 596}, &Welcome::large_banner},
            {"large-tiles", {960, 596}, &Welcome::large_tiles},    {"large-picture", {960, 596}, &Welcome::large_picture},
            {"medium-split", {640, 396}, &Welcome::split},         {"medium-banner", {640, 376}, &Welcome::medium_banner},
            {"medium-tiles", {640, 376}, &Welcome::medium_tiles},  {"medium-picture", {640, 396}, &Welcome::medium_picture},
            {"medium-list", {640, 428}, &Welcome::list},           {"small-tower", {300, 440}, &Welcome::tower},
            {"small-card", {440, 240}, &Welcome::card_design},     {"small-strip", {620, 104}, &Welcome::strip},
            {"small-tiles", {360, 276}, &Welcome::small_tiles},    {"small-side", {420, 196}, &Welcome::side_by_side},
        };
        const auto it = std::ranges::find_if(kDesigns, [&name](const Design& d) { return name == d.name; });
        return it == std::end(kDesigns) ? nullptr : it;
    }

    QLayout* make(const Design& design) {
        QLayout* made = (this->*design.make)();
        // Clicking the logo shows another quote.
        if (emblem_ != nullptr && quote_ != nullptr && !quotes_.isEmpty()) emblem_->on_click([quote = quote_] { quote->next(); });
        return made;
    }

private:
    using Shape = LaunchButton::Shape;

    static QHBoxLayout* row(int spacing = 16) {
        auto* line = new QHBoxLayout();
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(spacing);
        return line;
    }
    static QVBoxLayout* column(QWidget* of, QMargins margins, int spacing) {
        auto* rows = of == nullptr ? new QVBoxLayout() : new QVBoxLayout(of);
        rows->setContentsMargins(margins);
        rows->setSpacing(spacing);
        return rows;
    }

    QWidget* emblem(int cube, int title, bool stacked = false) { return emblem_ = new Emblem(cube, title, 8, page_, stacked); }
    QLabel* quote(bool bar = false) { return quote_ = new QuoteLabel(quotes_, bar, page_); }

    LaunchButton* launch(client::Product product, int height, int icon, Shape shape, theme::Prominence prominence, const QString& name = {},
                         const QString& about = {}) {
        auto* button = new LaunchButton(icon_of(product), icon, name.isEmpty() ? client::display_name(product) : name, about, shape,
                                        prominence, page_);
        button->setMinimumHeight(height);
        QObject::connect(button, &QToolButton::clicked, page_, [this_chosen = &chosen_, dialog = &dialog_, product] {
            *this_chosen = product;
            dialog->accept();
        });
        return button;
    }
    LaunchButton* player(int height, int icon, Shape shape = Shape::Centred) {
        return launch(client::Product::Player, height, icon, shape, theme::Filled);
    }
    LaunchButton* studio(int height, int icon, Shape shape = Shape::Centred) {
        return launch(client::Product::Studio, height, icon, shape, theme::Plain);
    }

    LaunchButton* settings(int height, Shape shape = Shape::Centred) {
        auto* button = new LaunchButton(mono_icon("configure", QStyle::SP_FileDialogDetailedView), 18, Chooser::tr("Settings"), {}, shape, theme::Plain, page_);
        button->setMinimumHeight(height);
        if (shape == Shape::Centred) button->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        QObject::connect(button, &QToolButton::clicked, page_, [] { SettingsWindow::showSingleton(); });
        return button;
    }
    QPushButton* square(QPushButton* button, int side) {
        button->setFixedSize(side, side);
        return button;
    }
    QPushButton* settings_icon(int side) {
        auto* button = new QPushButton(page_);
        button->setIcon(mono_icon("configure", QStyle::SP_FileDialogDetailedView));
        button->setToolTip(Chooser::tr("Settings"));
        QObject::connect(button, &QPushButton::clicked, page_, [] { SettingsWindow::showSingleton(); });
        return square(button, side);
    }
    QPushButton* discord(int side = 36) { return square(discord_button(page_, /*labelled=*/false), side); }
    QPushButton* notes(int side = 36) { return square(notes_button(page_), side); }
    QWidget* tools() {
        auto* both = new QWidget(page_);
        auto* line = new QHBoxLayout(both);
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(10);
        line->addWidget(discord());
        line->addWidget(notes());
        both->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        return both;
    }

    QLabel* version(bool two_lines = false) {
        auto* label = version_label(page_, two_lines ? QStringLiteral("<br>") : QStringLiteral(" · "));
        label->setObjectName(QStringLiteral("gridNote"));
        return label;
    }
    QLabel* heading(const QString& text) {
        auto* label = new QLabel(text, page_);
        label->setFont(scaled(label->font(), 1.15, true));
        return label;
    }
    QLayout* news(int count) {
        auto* rows = column(nullptr, {}, 6);
        rows->addWidget(heading(Chooser::tr("What's new in %1").arg(QString::fromLatin1(STUD_VERSION))));
        rows->addWidget(new News(count, page_));
        rows->addStretch();
        return rows;
    }

    QLabel* week(bool beside = false) {
        if (history_) return new StatLabel(history::duration(stats_.week_seconds), Chooser::tr("played this week"), beside, page_);
        auto* off = new QLabel(Chooser::tr("Turn on game history in Settings to see your play time here."), page_);
        off->setWordWrap(true);
        return off;
    }
    // Empty while the history is off, as week() says so.
    QLabel* month() {
        if (!history_) return new QLabel(page_);
        const QString games = (stats_.month_games == 1 ? Chooser::tr("%1 game") : Chooser::tr("%1 games")).arg(stats_.month_games);
        return new StatLabel(games, stats_.most_played.isEmpty() ? Chooser::tr("this month") : Chooser::tr("this month, mostly %1").arg(stats_.most_played), false, page_);
    }

    // The screenshots, or where they will be.
    QWidget* picture(bool framed, Qt::Alignment none = Qt::AlignCenter) {
        const QStringList files = screenshots::all();
        QWidget* shown = nullptr;
        if (files.isEmpty()) {
            auto* label = new QLabel(Chooser::tr("Screenshots you take in Roblox show here."), page_);
            label->setWordWrap(true);
            label->setAlignment(none);
            label->setMargin(theme::layout_unit());
            shown = label;
        } else {
            shown = carousel_ = new Carousel(files, framed, page_);
        }
        shown->setMinimumSize(1, 1);
        shown->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        return shown;
    }
    QLabel* picture_number() {
        auto* label = new QLabel(page_);
        if (carousel_ != nullptr) {
            carousel_->on_shown([label](int shown, int of) { label->setText(Chooser::tr("Your screenshots, %1 of %2").arg(shown).arg(of)); });
        } else {
            label->setText(Chooser::tr("Your screenshots"));
        }
        return label;
    }
    // On a small panel, to read over a picture.
    QWidget* chip(QLabel* label) {
        auto* panel = new Surface(page_, Surface::Panel);
        column(panel, {10, 5, 10, 5}, 0)->addWidget(label);
        panel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        return panel;
    }
    // Over a picture in the same cell of `grid`, so far from its edges.
    void over(QGridLayout* grid, QWidget* widget, Qt::Alignment at, QMargins away, int rows = 1) {
        auto* room = new QWidget(page_);
        column(room, away, 0)->addWidget(widget);
        room->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        grid->addWidget(room, 0, 0, rows, 1, at);
        room->raise();
    }

    QLayout* sidebar() {
        auto* page = row(0);
        auto* side = new Surface(page_, Surface::Panel, Qt::RightEdge);
        side->setFixedWidth(268);
        auto* left = column(side, {24, 12, 24, 20}, 12);
        left->addWidget(emblem(112, 168, true), 0, Qt::AlignHCenter);
        left->addWidget(player(56, 34, Shape::Left));
        left->addWidget(studio(56, 34, Shape::Left));
        left->addWidget(settings(44, Shape::Left));
        left->addStretch();
        left->addWidget(quote(true));
        auto* foot = row();
        foot->addWidget(version(true), 1);
        foot->addWidget(tools());
        left->addLayout(foot);
        page->addWidget(side);

        auto* right = column(nullptr, {24, 24, 23, 19}, 15);
        auto* shots = new Surface(page_, Surface::Card);
        auto* shot_rows = column(shots, {}, 0);
        shot_rows->addWidget(picture(true), 1);
        auto* caption = row(10);
        caption->setContentsMargins(16, 10, 12, 10);
        caption->addWidget(picture_number(), 1);
        if (carousel_ != nullptr) {
            for (const auto& [by, icon, fallback, tip] : {std::tuple{-1, "go-previous", QStyle::SP_ArrowBack, Chooser::tr("Previous screenshot")},
                                                          std::tuple{1, "go-next", QStyle::SP_ArrowForward, Chooser::tr("Next screenshot")}}) {
                auto* go = new QPushButton(page_);
                go->setIcon(mono_icon(icon, fallback));
                go->setToolTip(tip);
                QObject::connect(go, &QPushButton::clicked, carousel_, [carousel = carousel_, by] { carousel->go(by); });
                caption->addWidget(square(go, 34));
            }
        }
        shot_rows->addLayout(caption);
        right->addWidget(shots, 1);
        auto* cards = row(15);
        auto* told = new Surface(page_, Surface::Card);
        auto* told_rows = column(told, {20, 16, 20, 14}, 0);
        told_rows->addLayout(news(4));
        cards->addWidget(told, 27);
        auto* played = new Surface(page_, Surface::Card);
        auto* played_rows = column(played, {20, 14, 20, 14}, 8);
        played_rows->addWidget(week());
        played_rows->addStretch();
        played_rows->addWidget(month());
        cards->addWidget(played, 20);
        right->addLayout(cards);
        page->addLayout(right, 1);
        return page;
    }

    // The picture along the top, the logo standing on its lower edge.
    QGridLayout* banner(int cube, int title, int below, int side) {
        auto* grid = new QGridLayout();
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(0);
        grid->addWidget(picture(false, Qt::AlignRight | Qt::AlignBottom), 0, 0);
        grid->setRowStretch(0, 1);
        grid->setRowMinimumHeight(1, below);
        over(grid, emblem(cube, title), Qt::AlignLeft | Qt::AlignBottom, {side - kGlowReach, 0, 0, 0}, 2);
        over(grid, tools(), Qt::AlignRight | Qt::AlignTop, {0, 16, 20, 0});
        return grid;
    }
    QHBoxLayout* launchers(int height, int icon, bool wide) {
        auto* line = row();
        line->addWidget(player(height, icon), 1);
        line->addWidget(studio(height, icon), 1);
        wide ? line->addWidget(settings(height)) : line->addWidget(settings_icon(height));
        return line;
    }
    QHBoxLayout* foot() {
        auto* line = row();
        line->addWidget(quote(), 1);
        line->addWidget(version());
        return line;
    }

    QLayout* large_banner() {
        auto* page = column(nullptr, {}, 0);
        auto* top = banner(132, 220, 40, 32);
        if (carousel_ != nullptr) over(top, chip(picture_number()), Qt::AlignRight | Qt::AlignBottom, {0, 0, 24, 16});
        page->addLayout(top, 1);
        auto* rows = column(nullptr, {32, 8, 32, 22}, 18);
        rows->addLayout(launchers(64, 38, true));
        auto* told = row(28);
        told->addLayout(news(3), 3);
        told->addWidget(week(), 2, Qt::AlignTop);
        told->addWidget(month(), 2, Qt::AlignTop);
        rows->addLayout(told);
        rows->addLayout(foot());
        page->addLayout(rows);
        return page;
    }
    QLayout* medium_banner() {
        auto* page = column(nullptr, {}, 0);
        page->addLayout(banner(92, 154, 26, 24), 1);
        auto* rows = column(nullptr, {24, 6, 24, 18}, 14);
        rows->addLayout(launchers(54, 32, false));
        rows->addWidget(quote());
        auto* last = row();
        last->addWidget(week(true), 1);
        last->addWidget(version());
        rows->addLayout(last);
        page->addLayout(rows);
        return page;
    }

    QHBoxLayout* header(int cube, int title, std::initializer_list<QWidget*> right) {
        auto* line = row(10);
        line->addWidget(emblem(cube, title));
        line->addStretch();
        for (QWidget* widget : right) line->addWidget(widget);
        return line;
    }
    QHBoxLayout* tiles(int height, int icon, int gap, bool about, bool short_names) {
        auto* line = row(gap);
        QString last = Chooser::tr("Find and play games");
        if (about && history_) {
            if (const auto entries = history::load(); !entries.empty()) last = Chooser::tr("Last played: %1").arg(entries.front().name);
        }
        line->addWidget(launch(client::Product::Player, height, icon, Shape::Tile, theme::Tinted, short_names ? QStringLiteral("Player") : QString(),
                               about ? last : QString()), 1);
        line->addWidget(launch(client::Product::Studio, height, icon, Shape::Tile, theme::Plain, short_names ? QStringLiteral("Studio") : QString(),
                               about ? Chooser::tr("Build and publish your games") : QString()), 1);
        return line;
    }
    QLayout* large_tiles() {
        auto* page = column(nullptr, {36, 10, 36, 20}, 14);
        page->addLayout(header(76, 168, {tools()}));
        page->addLayout(tiles(214, 104, 24, true, false));
        auto* told = new Surface(page_, Surface::Card);
        auto* parts = new QHBoxLayout(told);
        parts->setContentsMargins(0, 0, 0, 0);
        parts->setSpacing(0);
        auto* new_things = column(nullptr, {20, 14, 20, 12}, 0);
        new_things->addLayout(news(3));
        parts->addLayout(new_things, 13);
        auto* played = new Surface(page_, Surface::Part, Qt::LeftEdge);
        auto* played_rows = column(played, {20, 10, 20, 10}, 4);
        played_rows->addWidget(week());
        played_rows->addWidget(month());
        parts->addWidget(played, 10);
        parts->addWidget(picture(true), 9);
        page->addWidget(told, 1);
        auto* last = row();
        last->addWidget(version());
        last->addWidget(quote(), 1);
        quote_->setAlignment(Qt::AlignCenter);
        last->addWidget(settings(40));
        page->addLayout(last);
        return page;
    }
    QLayout* medium_tiles() {
        auto* page = column(nullptr, {28, 8, 28, 20}, 10);
        page->addLayout(header(60, 132, {tools()}));
        page->addLayout(tiles(168, 78, 20, false, false));
        page->addStretch();
        auto* last = row();
        last->addWidget(quote(), 1);
        last->addWidget(settings(40));
        page->addLayout(last);
        return page;
    }
    QLayout* small_tiles() {
        auto* page = column(nullptr, {22, 4, 22, 14}, 8);
        page->addLayout(header(46, 100, {discord(), settings_icon(36)}));
        page->addLayout(tiles(124, 60, 14, false, true));
        page->addWidget(quote());
        quote_->setAlignment(Qt::AlignCenter);
        return page;
    }

    // The picture over the whole window, down to a bar with the buttons.
    QLayout* full_picture(int cube, int title, bool large) {
        auto* page = column(nullptr, {}, 0);
        auto* grid = new QGridLayout();
        grid->setContentsMargins(0, 0, 0, 0);
        grid->addWidget(picture(false, Qt::AlignHCenter | Qt::AlignBottom), 0, 0);
        over(grid, emblem(cube, title, large), Qt::AlignHCenter | Qt::AlignTop, {0, large ? 36 : 20, 0, 0});
        if (large) {
            over(grid, tools(), Qt::AlignRight | Qt::AlignTop, {0, 20, 24, 0});
            over(grid, chip(week(true)), Qt::AlignLeft | Qt::AlignTop, {24, 20, 0, 0});
        }
        page->addLayout(grid, 1);
        auto* bar = new Surface(page_, Surface::Panel, Qt::TopEdge);
        auto* rows = column(bar, large ? QMargins(28, 20, 28, 18) : QMargins(24, 18, 24, 16), 14);
        rows->addLayout(launchers(large ? 60 : 54, large ? 36 : 32, large));
        rows->addLayout(foot());
        page->addWidget(bar);
        return page;
    }
    QLayout* large_picture() { return full_picture(168, 290, true); }
    QLayout* medium_picture() { return full_picture(124, 214, false); }

    // The logo at the left, the buttons on a panel at the right.
    QHBoxLayout* halves(int cube, int title, int panel, int margin, int height, int icon) {
        auto* line = row(0);
        line->addWidget(emblem(cube, title, true), 1, Qt::AlignCenter);
        auto* right = new Surface(page_, Surface::Panel, Qt::LeftEdge);
        right->setFixedWidth(panel);
        buttons_ = column(right, {margin, 0, margin, 0}, 12);
        buttons_->addStretch();
        buttons_->addWidget(player(height, icon, Shape::Left));
        buttons_->addWidget(studio(height, icon, Shape::Left));
        buttons_->addWidget(settings(height * 3 / 4, Shape::Left));
        line->addWidget(right);
        return line;
    }
    QLayout* split() {
        auto* page = column(nullptr, {}, 0);
        auto* top = halves(138, 208, 320, 28, 60, 36);
        auto* last = row();
        last->setContentsMargins(0, 8, 0, 0);
        last->addWidget(version(true), 1);
        last->addWidget(tools());
        buttons_->addLayout(last);
        buttons_->addStretch();
        page->addLayout(top, 1);
        auto* bar = new Surface(page_, Surface::Panel, Qt::TopEdge);
        column(bar, {28, 10, 28, 10}, 0)->addWidget(quote());
        page->addWidget(bar);
        return page;
    }
    QLayout* side_by_side() {
        auto* page = halves(92, 122, 236, 20, 46, 30);
        buttons_->addStretch();
        return page;
    }

    QLayout* list() {
        auto* page = column(nullptr, {28, 6, 28, 16}, 8);
        page->addLayout(header(56, 122, {version()}));
        auto* card = new Surface(page_, Surface::Card);
        auto* rows = column(card, {1, 1, 1, 1}, 0);
        const QString played = history_ ? Chooser::tr("%1 played this week").arg(history::duration(stats_.week_seconds)) : Chooser::tr("Find and play games");
        rows->addWidget(launch(client::Product::Player, 64, 38, Shape::Row, theme::Tinted, {}, played));
        rows->addWidget(launch(client::Product::Studio, 64, 38, Shape::Row, theme::Plain, {}, Chooser::tr("Build and publish your games")));
        const auto other = [&](const char* icon, QStyle::StandardPixmap fallback, const QString& name, const QString& about, auto clicked) {
            auto* button = new LaunchButton(mono_icon(icon, fallback), 24, name, about, Shape::Row, theme::Plain, page_);
            button->setMinimumHeight(64);
            QObject::connect(button, &QToolButton::clicked, page_, clicked);
            rows->addWidget(button);
        };
        other("configure", QStyle::SP_FileDialogDetailedView, Chooser::tr("Settings"), Chooser::tr("Themes, graphics, sounds and keys"), [] { SettingsWindow::showSingleton(); });
        other("help-about", QStyle::SP_MessageBoxInformation, Chooser::tr("What's new in %1").arg(QString::fromLatin1(STUD_VERSION)), Chooser::tr("Release notes"),
              [dialog = &dialog_] { show_release_notes(dialog); });
        page->addWidget(card);
        page->addStretch();
        page->addWidget(quote());
        return page;
    }

    QLayout* tower() {
        auto* page = column(nullptr, {28, 8, 28, 18}, 12);
        page->addWidget(emblem(96, 150, true), 0, Qt::AlignHCenter);
        page->addStretch();
        page->addWidget(player(48, 30, Shape::Left));
        page->addWidget(studio(48, 30, Shape::Left));
        auto* line = row(10);
        line->addWidget(settings(40), 1);
        line->addWidget(discord(40));
        line->addWidget(notes(40));
        page->addLayout(line);
        page->addStretch();
        page->addWidget(quote(true));
        return page;
    }
    QLayout* card_design() {
        auto* page = column(nullptr, {24, 6, 24, 16}, 8);
        page->addWidget(emblem(84, 176), 0, Qt::AlignLeft);
        auto* line = row(14);
        line->addWidget(launch(client::Product::Player, 48, 30, Shape::Centred, theme::Filled, QStringLiteral("Player")), 1);
        line->addWidget(launch(client::Product::Studio, 48, 30, Shape::Centred, theme::Plain, QStringLiteral("Studio")), 1);
        page->addLayout(line);
        auto* last = row(10);
        last->addWidget(quote(), 1);
        last->addWidget(discord());
        last->addWidget(notes());
        last->addWidget(settings_icon(36));
        page->addLayout(last);
        return page;
    }
    QLayout* strip() {
        auto* page = row(12);
        page->setContentsMargins(12, 0, 20, 0);
        page->addWidget(emblem(66, 118));
        page->addStretch();
        page->addWidget(launch(client::Product::Player, 48, 30, Shape::Centred, theme::Filled, QStringLiteral("Player")));
        page->addWidget(launch(client::Product::Studio, 48, 30, Shape::Centred, theme::Plain, QStringLiteral("Studio")));
        page->addWidget(settings_icon(48));
        return page;
    }

    QDialog& dialog_;
    std::optional<client::Product>& chosen_;
    QWidget* page_;
    QStringList quotes_;
    bool history_;
    history::Stats stats_;
    Emblem* emblem_ = nullptr;
    QuoteLabel* quote_ = nullptr;
    Carousel* carousel_ = nullptr;
    QVBoxLayout* buttons_ = nullptr;
};

// The page `settings` asks for.
QWidget* welcome_page(QDialog& dialog, const stud::config::StudSettings& settings, std::optional<client::Product>& chosen) {
    const Welcome::Design* design = Welcome::design(settings.welcome_layout);
    if (design == nullptr) return compact_page(dialog, settings, chosen);
    auto* page = new QWidget(&dialog);
    page->setMinimumSize(design->size);
    auto* rows = new QVBoxLayout(page);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(0);
    rows->addLayout(Welcome(dialog, settings, chosen, page, welcome_quotes(settings)).make(*design), 1);
    if (const auto missing = missing_wpe()) rows->addWidget(command_warning(page, missing->text, missing->command));
    return page;
}

}

std::optional<client::Product> choose_product() {
    QDialog dialog;
    dialog.setProperty(title_bar::kMinimisableProperty, true);
    dialog.setWindowTitle(QStringLiteral("Stud"));
    auto* layout = new QVBoxLayout(&dialog);
    const QMargins margins = layout->contentsMargins();
    UpdateCheck::start();
    static bool themes_checked = false;
    if (!std::exchange(themes_checked, true)) {
        try {
            if (stud::config::load_settings(stud::config::default_config_path()).update_themes) {
                themes::update_installed([](const QStringList& updated) {
                    if (updated.isEmpty()) return;
                    try {
                        const auto settings = stud::config::load_settings(stud::config::default_config_path());
                        theme::apply(theme::look_of(settings));
                        emit SettingsEvents::instance()->shown(settings);
                    } catch (const stud::config::SettingsError&) {
                    }
                });
            }
        } catch (const stud::config::SettingsError&) {
        }
    }

    std::optional<client::Product> chosen;
    QWidget* page = nullptr;
    stud::config::StudSettings now;
    const auto show = [&](const stud::config::StudSettings& settings) {
        const auto parts = [](const stud::config::StudSettings& s) {
            return std::tie(s.welcome_layout, s.welcome_quotes, s.only_own_quotes, s.record_game_history, s.gpu.device_index, s.theme_icons);
        };
        if (page != nullptr && parts(settings) == parts(now)) return;
        const bool resize = page == nullptr || settings.welcome_layout != now.welcome_layout;
        now = settings;
        if (page != nullptr) {
            layout->removeWidget(page);
            page->hide();
            page->deleteLater();
        }
        page = welcome_page(dialog, settings, chosen);
        layout->addWidget(page);
        if (!resize) return;
        // Those named large can be made any size; the others are as large as what they hold.
        const bool large = settings.welcome_layout.starts_with("large");
        const Welcome::Design* design = Welcome::design(settings.welcome_layout);
        layout->setContentsMargins(design != nullptr ? QMargins() : margins);
        layout->setSizeConstraint(large ? QLayout::SetDefaultConstraint : QLayout::SetFixedSize);
        if (large) {
            dialog.setMinimumSize(0, 0);
            dialog.setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
            page->show();
            layout->activate();
            dialog.resize(dialog.sizeHint().boundedTo(dialog.screen()->availableSize()));
        }
    };
    try {
        show(stud::config::load_settings(stud::config::default_config_path()));
    } catch (const stud::config::SettingsError&) {
        show({});
    }
    QObject::connect(SettingsEvents::instance(), &SettingsEvents::shown, &dialog,
                     [&show](const stud::config::StudSettings& settings) {
                         show(settings);
                         sounds::start_music(settings);
                     });

    // Non-modal, so Settings opened from here takes input too.
    dialog.setWindowModality(Qt::NonModal);
    QEventLoop loop;
    QObject::connect(&dialog, &QDialog::finished, &loop, &QEventLoop::quit);
    dialog.show();
    loop.exec();
    return chosen;
}

}  // namespace stud::ui
