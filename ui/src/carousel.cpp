#include "carousel.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QSaveFile>
#include <QThreadPool>
#include <QUrl>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

#include "stud/stud_paths.h"
#include "theme.h"

namespace stud::ui {

namespace {
constexpr int kShownMs = 6000, kFadeMs = 400, kFrameMs = 33;
constexpr int kArrow = 36;  // how wide each side's part is

// The file last shown, kept beside Stud's logs: by name, as new screenshots move the others along.
QString place_file() { return QString::fromStdString(stud::paths::state_dir()) + QStringLiteral("/slideshow"); }
}

// The page's colour from the side chosen in Settings, gone at the other.
void paint_slideshow_gradient(QPainter* p, const QRectF& r) {
    const QString& from = theme::current().slideshow_gradient;
    QColor solid = theme::kWindow, clear = solid;
    solid.setAlphaF(float(theme::current().slideshow_gradient_opacity / 100.0));
    clear.setAlpha(0);
    if (from == QLatin1String("edges")) {
        // A circle out to the corners, stretched as the picture is.
        QRadialGradient round(0, 0, std::sqrt(2.0));
        round.setColorAt(0.4, clear);
        round.setColorAt(1, solid);
        p->save();
        p->translate(r.center());
        p->scale(r.width() / 2.0, r.height() / 2.0);
        p->fillRect(QRectF(-1, -1, 2, 2), round);
        p->restore();
        return;
    }
    const int x = from.endsWith(QLatin1String("left")) ? -1 : from.endsWith(QLatin1String("right")) ? 1 : 0;
    const int y = from.startsWith(QLatin1String("top")) ? -1 : from.startsWith(QLatin1String("bottom")) ? 1 : 0;
    if (x == 0 && y == 0) return;
    const QPointF centre = r.center(), side(x * r.width() / 2.0, y * r.height() / 2.0);
    QLinearGradient along(centre + side, centre - side);
    along.setColorAt(0, solid);
    along.setColorAt(1, clear);
    p->fillRect(r, along);
}

Carousel::Carousel(const QStringList& files, bool framed, QWidget* parent) : QWidget(parent), files_(files), framed_(framed) {
    if (QFile place(place_file()); place.open(QIODevice::ReadOnly)) {
        shown_ = std::max(0, int(files_.indexOf(QString::fromUtf8(place.readAll()))));
    }
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setAccessibleName(QCoreApplication::translate("stud::ui::Carousel", "Screenshots"));
    next_.setInterval(kShownMs);
    connect(&next_, &QTimer::timeout, this, [this] { go(1); });
    fading_.setInterval(kFrameMs);
    connect(&fading_, &QTimer::timeout, this, [this] {
        fade_ = std::min(1.0, fade_ + double(kFrameMs) / kFadeMs);
        if (fade_ >= 1) {
            fading_.stop();
            before_ = QPixmap();
        }
        update();
    });
}

void Carousel::go(int by) {
    if (files_.size() < 2) return;
    shown_ = int((shown_ + by + files_.size()) % files_.size());
    if (QSaveFile place(place_file()); place.open(QIODevice::WriteOnly)) {
        place.write(files_.at(shown_).toUtf8());
        place.commit();
    }
    if (next_.isActive()) next_.start();
    load();
}

// Read and scaled on another thread: a screenshot of a large display takes a while.
void Carousel::on_shown(std::function<void(int, int)> shown) {
    told_ = std::move(shown);
    told_(shown_ + 1, int(files_.size()));
}

void Carousel::load() {
    if (told_) told_(shown_ + 1, int(files_.size()));
    if (files_.isEmpty() || size().isEmpty()) return;
    const int request = ++request_;
    blur_ = theme::current().slideshow_blur;
    const QSize room = (QSizeF(size()) * devicePixelRatioF()).toSize();
    QThreadPool::globalInstance()->start([self = QPointer<Carousel>(this), request, room, blur = blur_ * devicePixelRatioF(), file = files_.at(shown_)] {
        QImageReader reader(file);
        const QSize own = reader.size();
        if (own.isValid()) reader.setScaledSize(own.scaled(room, Qt::KeepAspectRatioByExpanding));
        const QImage image = theme::blurred(reader.read(), blur);
        QMetaObject::invokeMethod(qApp, [self, request, image, file] {
            if (self == nullptr || request != self->request_) return;
            if (image.isNull()) {
                // Deleted since, or not a picture after all.
                self->files_.removeAll(file);
                if (self->files_.isEmpty()) return self->hide();
                self->shown_ = int(self->shown_ % self->files_.size());
                return self->load();
            }
            self->before_ = self->now_;
            self->now_ = QPixmap::fromImage(image);
            self->fade_ = self->before_.isNull() ? 1 : 0;
            if (self->fade_ < 1) self->fading_.start();
            self->update();
        });
    });
}

int Carousel::side_at(const QPointF& at) const {
    if (files_.size() < 2) return 0;
    return at.x() < kArrow ? -1 : at.x() >= width() - kArrow ? 1 : 0;
}

void Carousel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const double radius = framed_ ? std::min<double>(theme::element_radius(), std::min(width(), height()) / 2.0) : 0;
    QPainterPath shape;
    const double in = framed_ ? 0.5 : 0;
    shape.addRoundedRect(QRectF(rect()).adjusted(in, in, -in, -in), radius, radius);
    p.fillPath(shape, theme::kPanel);
    p.setClipPath(shape);
    const auto draw = [&](const QPixmap& picture, double opacity) {
        if (picture.isNull()) return;
        const QSizeF size = QSizeF(picture.size()).scaled(rect().size(), Qt::KeepAspectRatioByExpanding);
        p.setOpacity(opacity);
        p.drawPixmap(QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size), picture, picture.rect());
    };
    draw(before_, 1);
    draw(now_, fade_);
    p.setOpacity(1);
    // Past every edge: ending on it, a fractional scale leaves a line of the picture uncovered.
    paint_slideshow_gradient(&p, QRectF(rect()).adjusted(-1, -1, 1, 1));
    if (blur_ != theme::current().slideshow_blur) QTimer::singleShot(0, this, &Carousel::load);  // changed in Settings
    if (over_ != 0) {
        const QRectF side(over_ < 0 ? 0 : width() - kArrow, 0, kArrow, height());
        p.fillRect(side, QColor(0, 0, 0, 90));
        p.setPen(QPen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF tip = side.center() + QPointF(over_ * 4, 0);
        p.drawPolyline(QPolygonF({tip + QPointF(-over_ * 8, -8), tip, tip + QPointF(-over_ * 8, 8)}));
    }
    if (!framed_) return;
    p.setClipping(false);
    p.setPen(theme::kOutline);
    p.drawPath(shape);
}

void Carousel::resizeEvent(QResizeEvent*) { load(); }

void Carousel::showEvent(QShowEvent*) {
    if (files_.size() > 1) next_.start();
}

void Carousel::hideEvent(QHideEvent*) {
    next_.stop();
    fading_.stop();
    before_ = QPixmap();
    fade_ = 1;
}

void Carousel::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || files_.isEmpty()) return;
    if (const int side = side_at(event->position())) return go(side);
    QDesktopServices::openUrl(QUrl::fromLocalFile(files_.at(shown_)));
}

void Carousel::mouseMoveEvent(QMouseEvent* event) {
    const int side = side_at(event->position());
    if (std::exchange(over_, side) != side) update();
}

void Carousel::leaveEvent(QEvent*) {
    over_ = 0;
    update();
}

void Carousel::wheelEvent(QWheelEvent* event) {
    if (const int turned = event->angleDelta().y(); turned != 0) go(turned > 0 ? -1 : 1);
    event->accept();
}

}
